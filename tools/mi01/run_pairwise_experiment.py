"""Run reproducible offline MI-01 pairwise transition experiments from JSONL.

Audio is read locally from an explicit root. No network, upload, or production
playback integration is performed. Scores are uncalibrated research rankings.
"""
from __future__ import annotations

import argparse
from dataclasses import asdict
import json
import math
from pathlib import Path
import sys
from typing import Any

from tools.mi01.baseline_compare import compare_strategies
from tools.mi01.pairwise import TransitionCandidate, rank
from tools.mi01.window_features import TrackWindow, build_pairwise_evidence


MAX_RECORD_BYTES = 64 * 1024
FEATURE_FAMILIES = ("mechanical", "phrase", "low_frequency", "vocal", "energy", "texture")


def _number(value: Any, field: str) -> float:
    if isinstance(value, bool) or not isinstance(value, (int, float)) or not math.isfinite(value):
        raise ValueError(f"{field} must be a finite number")
    return float(value)


def _identifier(value: Any, field: str) -> str:
    if not isinstance(value, str) or not value.strip():
        raise ValueError(f"{field} must be a non-empty string")
    return value.strip()


def _window(value: Any, field: str, audio_root: Path) -> TrackWindow:
    if not isinstance(value, dict):
        raise ValueError(f"{field} must be an object")
    required = {"path", "start_seconds", "duration_seconds", "bpm", "grid_offset_seconds"}
    allowed = required | {"phrase_bars"}
    if set(value) - allowed or not required.issubset(value):
        raise ValueError(f"{field} fields must be exactly {sorted(required)} with optional phrase_bars")
    relative = value["path"]
    if not isinstance(relative, str) or not relative.strip():
        raise ValueError(f"{field}.path must be a non-empty relative path")
    relative_path = Path(relative)
    if relative_path.is_absolute() or ".." in relative_path.parts:
        raise ValueError(f"{field}.path must remain inside the audio root")
    root = audio_root.resolve(strict=True)
    path = (root / relative_path).resolve(strict=True)
    if not path.is_relative_to(root) or not path.is_file():
        raise ValueError(f"{field}.path must resolve to a file inside the audio root")
    phrase_bars = value.get("phrase_bars", 8)
    if isinstance(phrase_bars, bool) or not isinstance(phrase_bars, int) or phrase_bars <= 0:
        raise ValueError(f"{field}.phrase_bars must be a positive integer")
    return TrackWindow(
        path=str(path),
        start_seconds=_number(value["start_seconds"], f"{field}.start_seconds"),
        duration_seconds=_number(value["duration_seconds"], f"{field}.duration_seconds"),
        bpm=_number(value["bpm"], f"{field}.bpm"),
        grid_offset_seconds=_number(value["grid_offset_seconds"], f"{field}.grid_offset_seconds"),
        phrase_bars=phrase_bars,
    )


def _string_list(value: Any, field: str) -> tuple[str, ...]:
    if value is None:
        return ()
    if not isinstance(value, list) or any(not isinstance(item, str) or not item.strip() for item in value):
        raise ValueError(f"{field} must be an array of non-empty strings")
    return tuple(item.strip() for item in value)


def build_candidate(record: Any, audio_root: Path) -> TransitionCandidate:
    if not isinstance(record, dict):
        raise ValueError("each JSONL record must be an object")
    required = {
        "schema_version", "candidate_id", "outgoing_track_id", "incoming_track_id",
        "overlap_seconds", "usable_audio_seconds", "outgoing", "incoming",
    }
    allowed = required | {"hard_failures", "risks"}
    if set(record) - allowed or not required.issubset(record):
        raise ValueError(f"record fields must include {sorted(required)} and no unknown fields")
    if type(record["schema_version"]) is not int or record["schema_version"] != 1:
        raise ValueError("schema_version must be integer 1")

    outgoing = _window(record["outgoing"], "outgoing", audio_root)
    incoming = _window(record["incoming"], "incoming", audio_root)
    evidence = build_pairwise_evidence(outgoing, incoming)
    return TransitionCandidate(
        candidate_id=_identifier(record["candidate_id"], "candidate_id"),
        outgoing_track_id=_identifier(record["outgoing_track_id"], "outgoing_track_id"),
        incoming_track_id=_identifier(record["incoming_track_id"], "incoming_track_id"),
        overlap_seconds=_number(record["overlap_seconds"], "overlap_seconds"),
        usable_audio_seconds=_number(record["usable_audio_seconds"], "usable_audio_seconds"),
        evidence=evidence,
        hard_failures=_string_list(record.get("hard_failures"), "hard_failures"),
        risks=_string_list(record.get("risks"), "risks"),
    )


def run_experiment(input_path: Path, audio_root: Path, output_path: Path,
                   ablations: tuple[str, ...] = (), *, compare_baselines: bool = False) -> int:
    if compare_baselines and ablations:
        raise ValueError("--compare-baselines cannot be combined with --ablate")
    candidates = []
    seen_ids: set[str] = set()
    with input_path.open("rb") as source:
        for line_number, raw in enumerate(source, 1):
            if not raw.strip():
                continue
            if len(raw) > MAX_RECORD_BYTES:
                raise ValueError(f"line {line_number} exceeds {MAX_RECORD_BYTES} bytes")
            try:
                record = json.loads(raw)
                candidate = build_candidate(record, audio_root)
            except (UnicodeDecodeError, json.JSONDecodeError, ValueError) as exc:
                raise ValueError(f"line {line_number}: {exc}") from exc
            if candidate.candidate_id in seen_ids:
                raise ValueError(f"line {line_number}: duplicate candidate_id {candidate.candidate_id!r}")
            seen_ids.add(candidate.candidate_id)
            candidates.append(candidate)
    if not candidates:
        raise ValueError("input contains no candidate records")

    output_path.parent.mkdir(parents=True, exist_ok=True)
    with output_path.open("w", encoding="utf-8", newline="\n") as target:
        if compare_baselines:
            for result in compare_strategies(candidates):
                target.write(json.dumps(asdict(result), sort_keys=True, separators=(",", ":")) + "\n")
        else:
            ranked = rank(candidates, ablate=ablations)
            for position, result in enumerate(ranked, 1):
                row = asdict(result)
                row["rank"] = position if result.score is not None else None
                row["ablation"] = list(ablations)
                target.write(json.dumps(row, sort_keys=True, separators=(",", ":")) + "\n")
    return len(candidates)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", required=True, type=Path, help="JSONL candidate-window manifest")
    parser.add_argument("--audio-root", required=True, type=Path, help="root directory containing local WAV files")
    parser.add_argument("--output", required=True, type=Path, help="ranked JSONL output path")
    parser.add_argument("--ablate", action="append", choices=FEATURE_FAMILIES, default=[],
                        help="remove one feature family; may be repeated")
    parser.add_argument("--compare-baselines", action="store_true",
                        help="compare B1 mechanical+phrase, B2 phrase+energy and B3 full on the same candidates")
    args = parser.parse_args(argv)
    try:
        count = run_experiment(args.input, args.audio_root, args.output, tuple(args.ablate),
                                compare_baselines=args.compare_baselines)
    except (OSError, ValueError) as exc:
        print(f"MI-01 pairwise experiment failed: {exc}", file=sys.stderr)
        return 2
    print(f"Evaluated {count} candidates; results written to {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
