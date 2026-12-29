"""Create blinded human-preference ballots for rendered transition candidates.

This tool never renders audio. It accepts already-rendered, metadata-scrubbed WAV clips.
"""
from __future__ import annotations

import argparse
import hashlib
import itertools
import json
import random
import sys
import wave
from collections import defaultdict
from pathlib import Path
from typing import Any


def _load_jsonl(path: Path) -> list[dict[str, Any]]:
    rows = []
    with path.open("r", encoding="utf-8") as source:
        for line_number, line in enumerate(source, 1):
            if not line.strip():
                continue
            try:
                value = json.loads(line)
            except json.JSONDecodeError as exc:
                raise ValueError(f"line {line_number}: invalid JSON: {exc}") from exc
            if not isinstance(value, dict):
                raise ValueError(f"line {line_number}: each record must be an object")
            rows.append(value)
    return rows


def _safe_clip(root: Path, relative: Any) -> tuple[str, str]:
    if not isinstance(relative, str) or not relative.strip():
        raise ValueError("audio_path must be a non-empty relative path")
    candidate = Path(relative)
    if candidate.is_absolute():
        raise ValueError("audio_path must be relative to audio_root")
    resolved_root = root.resolve(strict=True)
    resolved = (resolved_root / candidate).resolve(strict=True)
    if not resolved.is_relative_to(resolved_root):
        raise ValueError("audio_path resolves outside audio_root")
    if not resolved.is_file() or resolved.suffix.lower() != ".wav":
        raise ValueError("audio_path must resolve to an existing WAV file")
    try:
        with wave.open(str(resolved), "rb") as wav:
            if wav.getnframes() <= 0 or wav.getnchannels() <= 0:
                raise ValueError("audio clip must contain frames and channels")
    except (wave.Error, EOFError) as exc:
        raise ValueError(f"audio_path is not a readable WAV: {relative}") from exc
    digest = hashlib.sha256()
    with resolved.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return candidate.as_posix(), digest.hexdigest()


def create_blinded_ballots(input_path: Path, audio_root: Path, ballot_path: Path,
                           key_path: Path, *, seed: int) -> int:
    rows = _load_jsonl(input_path)
    grouped: dict[str, list[tuple[str, str, str]]] = defaultdict(list)
    seen_candidates: set[str] = set()
    for index, row in enumerate(rows, 1):
        if set(row) != {"candidate_id", "comparison_group", "audio_path"}:
            raise ValueError(f"line {index}: fields must be candidate_id, comparison_group, audio_path")
        candidate_id = row["candidate_id"]
        group = row["comparison_group"]
        if not isinstance(candidate_id, str) or not candidate_id.strip():
            raise ValueError(f"line {index}: candidate_id must be a non-empty string")
        if candidate_id in seen_candidates:
            raise ValueError(f"line {index}: duplicate candidate_id {candidate_id!r}")
        seen_candidates.add(candidate_id)
        if not isinstance(group, str) or not group.strip():
            raise ValueError(f"line {index}: comparison_group must be a non-empty string")
        clip, digest = _safe_clip(audio_root, row["audio_path"])
        grouped[group].append((candidate_id, clip, digest))

    if not grouped or any(len(items) < 2 for items in grouped.values()):
        raise ValueError("each comparison group must contain at least two candidates")

    rng = random.Random(seed)
    ballots: list[dict[str, str]] = []
    key: list[dict[str, str]] = []
    for group in sorted(grouped):
        for first, second in itertools.combinations(sorted(grouped[group]), 2):
            left, right = (first, second) if rng.getrandbits(1) else (second, first)
            identity = hashlib.sha256(
                f"{seed}\0{group}\0{left[0]}\0{right[0]}".encode("utf-8")
            ).hexdigest()[:24]
            ballot_id = f"b-{identity}"
            ballots.append({
                "ballot_id": ballot_id,
                "left_audio": left[1],
                "right_audio": right[1],
                "left_sha256": left[2],
                "right_sha256": right[2],
            })
            key.append({
                "ballot_id": ballot_id,
                "comparison_group": group,
                "left_candidate_id": left[0],
                "right_candidate_id": right[0],
            })

    ballot_path.parent.mkdir(parents=True, exist_ok=True)
    key_path.parent.mkdir(parents=True, exist_ok=True)
    resolved_ballot = ballot_path.resolve()
    resolved_key = key_path.resolve()
    resolved_input = input_path.resolve(strict=True)
    resolved_audio_root = audio_root.resolve(strict=True)
    if resolved_ballot.is_relative_to(resolved_audio_root) or resolved_key.is_relative_to(resolved_audio_root):
        raise ValueError("outputs must be outside the audio root")
    if resolved_ballot == resolved_key:
        raise ValueError("ballot and identity-key outputs must be different files")
    if resolved_ballot == resolved_input or resolved_key == resolved_input:
        raise ValueError("outputs must not overwrite the candidate input manifest")
    ballot_path.write_text(
        "".join(json.dumps(row, sort_keys=True) + "\n" for row in ballots), encoding="utf-8"
    )
    key_path.write_text(
        "".join(json.dumps(row, sort_keys=True) + "\n" for row in key), encoding="utf-8"
    )
    return len(ballots)


def summarize_votes(ballot_path: Path, response_path: Path) -> dict[str, Any]:
    ballots = {row["ballot_id"]: row for row in _load_jsonl(ballot_path)}
    if len(ballots) == 0:
        raise ValueError("ballot file is empty")
    seen: set[tuple[str, str]] = set()
    counts = {ballot_id: {"left": 0, "right": 0, "tie": 0} for ballot_id in ballots}
    for index, response in enumerate(_load_jsonl(response_path), 1):
        if set(response) != {"ballot_id", "listener_id", "choice"}:
            raise ValueError(f"response line {index}: fields must be ballot_id, listener_id, choice")
        ballot_id, listener, choice = (
            response["ballot_id"], response["listener_id"], response["choice"]
        )
        if ballot_id not in ballots:
            raise ValueError(f"response line {index}: unknown ballot_id")
        if not isinstance(listener, str) or not listener.strip():
            raise ValueError(f"response line {index}: listener_id must be non-empty")
        if not isinstance(choice, str) or choice not in {"left", "right", "tie"}:
            raise ValueError(f"response line {index}: choice must be left, right or tie")
        identity = (listener, ballot_id)
        if identity in seen:
            raise ValueError(f"response line {index}: duplicate listener response for ballot")
        seen.add(identity)
        counts[ballot_id][choice] += 1
    return {
        "ballot_count": len(ballots),
        "response_count": len(seen),
        "ballots": [
            {"ballot_id": ballot_id, **counts[ballot_id]}
            for ballot_id in sorted(counts)
        ],
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    create = sub.add_parser("create")
    create.add_argument("--input", required=True, type=Path)
    create.add_argument("--audio-root", required=True, type=Path)
    create.add_argument("--ballots", required=True, type=Path)
    create.add_argument("--key", required=True, type=Path)
    create.add_argument("--seed", required=True, type=int)
    summarize = sub.add_parser("summarize")
    summarize.add_argument("--ballots", required=True, type=Path)
    summarize.add_argument("--responses", required=True, type=Path)
    args = parser.parse_args(argv)
    try:
        if args.command == "create":
            count = create_blinded_ballots(args.input, args.audio_root, args.ballots,
                                           args.key, seed=args.seed)
            print(f"Created {count} blinded pairwise ballots.")
        else:
            print(json.dumps(summarize_votes(args.ballots, args.responses), indent=2, sort_keys=True))
    except (OSError, ValueError) as exc:
        print(f"MI-01 human evaluation failed: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
