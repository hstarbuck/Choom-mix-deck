#!/usr/bin/env python3
"""Build a local, rights-labelled manifest for an RWC 2.0 subset."""
from __future__ import annotations

import argparse
import csv
import hashlib
import json
import sys
import wave
from pathlib import Path
from typing import Any

AUDIO_SOURCE = "https://zenodo.org/records/17177919"
ANNOTATION_REPO = "https://github.com/rwc-music/rwc-annotations"
AUDIO_LICENSE = {
    "license_id": "CC-BY-NC-4.0",
    "license_url": "https://creativecommons.org/licenses/by-nc/4.0/",
    "attribution": "RWC Music Database (RWC-MDB), Goto et al. (2002, 2003), Zenodo record 17177919.",
    "commercial_use": "no",
    "modification": "yes",
    "redistribution": "yes",
    "classification": "research_only",
}
BEAT_LICENSE = {
    "license_id": "CC-BY-NC-4.0",
    "license_url": "https://creativecommons.org/licenses/by-nc/4.0/",
    "attribution": "RWC 2.0 curated preprocessed beat annotations, rwc-music/rwc-annotations; cite Balke et al. (2026) and the original RWC publications.",
    "commercial_use": "no",
    "modification": "yes",
    "redistribution": "yes",
    "classification": "research_only",
}


class BuildError(Exception):
    pass


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def deterministic_split(artist: str, seed: str) -> str:
    normalized = " ".join(artist.split()).casefold()
    bucket = int(hashlib.sha256(f"{seed}\0{normalized}".encode("utf-8")).hexdigest()[:8], 16) % 100
    if bucket < 70:
        return "development"
    if bucket < 85:
        return "validation"
    return "held_out"


def locate_unique(root: Path, filename: str, kind: str) -> Path:
    matches = list(root.rglob(filename))
    if not matches:
        raise BuildError(f"missing {kind}: {filename} under {root}")
    if len(matches) != 1:
        raise BuildError(f"ambiguous {kind}: found {len(matches)} copies of {filename}")
    return matches[0]


def read_wav_info(path: Path) -> tuple[float, int, int]:
    try:
        with wave.open(str(path), "rb") as wav:
            channels = wav.getnchannels()
            sample_rate = wav.getframerate()
            frames = wav.getnframes()
            if channels <= 0 or sample_rate <= 0 or frames <= 0:
                raise BuildError(f"invalid WAV header values: {path}")
            return frames / sample_rate, sample_rate, channels
    except (wave.Error, EOFError) as exc:
        raise BuildError(f"cannot read PCM WAV header for {path}: {exc}") from exc


def build_manifest(metadata_csv: Path, audio_root: Path, beats_root: Path,
                   subset: str, seed: str) -> dict[str, Any]:
    if not metadata_csv.is_file():
        raise BuildError(f"metadata CSV not found: {metadata_csv}")
    if not audio_root.is_dir():
        raise BuildError(f"audio root not found: {audio_root}")
    if not beats_root.is_dir():
        raise BuildError(f"beat annotation root not found: {beats_root}")

    assets: list[dict[str, Any]] = []
    seen_ids: set[str] = set()
    with metadata_csv.open("r", encoding="utf-8-sig", newline="") as stream:
        reader = csv.DictReader(stream, delimiter=";")
        required = {"RWCID", "CollID", "Title", "Artist", "Tempo", "GenreMain", "GenreSub",
                    "audio_start", "audio_end", "duration"}
        missing = required.difference(reader.fieldnames or [])
        if missing:
            raise BuildError(f"metadata CSV missing columns: {sorted(missing)}")
        for row in reader:
            if row.get("CollID") != subset[-1]:
                continue
            rwcid = (row.get("RWCID") or "").strip()
            artist = (row.get("Artist") or "").strip()
            if not rwcid or not artist:
                raise BuildError("selected metadata row has missing RWCID or Artist")
            if rwcid in seen_ids:
                raise BuildError(f"duplicate RWCID in metadata: {rwcid}")
            seen_ids.add(rwcid)

            audio = locate_unique(audio_root, rwcid + ".wav", "audio")
            beat = locate_unique(beats_root / subset, rwcid + ".csv", "curated beat annotation")
            duration, sample_rate, channels = read_wav_info(audio)
            try:
                metadata_duration = float(row["duration"])
            except (TypeError, ValueError) as exc:
                raise BuildError(f"invalid metadata duration for {rwcid}") from exc
            if abs(duration - metadata_duration) > 1.0:
                raise BuildError(
                    f"audio/metadata duration mismatch for {rwcid}: WAV={duration:.3f}s metadata={metadata_duration:.3f}s"
                )

            digest = sha256_file(audio)
            annotation_rel = f"01_annotations_preprocessed/beats/{subset}/{rwcid}.csv"
            assets.append({
                "asset_id": rwcid,
                "source": {
                    "dataset": "RWC Music Database 2.0",
                    "dataset_version": "v1",
                    "source_id": rwcid,
                    "source_url": AUDIO_SOURCE
                },
                "file": {
                    "path": audio.relative_to(audio_root).as_posix(),
                    "sha256": digest,
                    "duration_seconds": duration,
                    "sample_rate_hz": sample_rate,
                    "channels": channels
                },
                "rights": dict(AUDIO_LICENSE),
                "artist_id": "rwc-artist:" + " ".join(artist.split()).casefold(),
                "composition_id": rwcid,
                "split": deterministic_split(artist, seed),
                "track_metadata": {
                    "title": row.get("Title", ""),
                    "artist_display": artist,
                    "tempo_bpm": row.get("Tempo", ""),
                    "genre_main": row.get("GenreMain", ""),
                    "genre_sub": row.get("GenreSub", ""),
                    "audio_start_seconds": row.get("audio_start", ""),
                    "audio_end_seconds": row.get("audio_end", ""),
                    "metadata_duration_seconds": metadata_duration
                },
                "annotations": [{
                    "scheme": "RWC 2.0 curated beat and downbeat annotations",
                    "version": "repository-main",
                    "source_id": annotation_rel,
                    "audio_sha256": digest,
                    "mapping_status": "verified",
                    "source_url": f"{ANNOTATION_REPO}/blob/main/{annotation_rel}",
                    "rights": dict(BEAT_LICENSE)
                }]
            })

    if not assets:
        raise BuildError(f"no metadata rows found for subset {subset}")
    return {
        "schema_version": 1,
        "corpus_id": f"rwc2-{subset.lower()}",
        "corpus_version": "v1",
        "purpose": "noncommercial_research",
        "split_seed": seed,
        "rights_notice": "NONCOMMERCIAL_ONLY — do not use in commercial CHOOM builds or redistribute audio without separate permission.",
        "assets": assets
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--metadata-csv", required=True, type=Path)
    parser.add_argument("--audio-root", required=True, type=Path)
    parser.add_argument("--beats-root", required=True, type=Path,
                        help="Path to 01_annotations_preprocessed/beats")
    parser.add_argument("--subset", choices=["RWC-P"], default="RWC-P", help="RWC-P is the currently verified one-to-one audio/beat mapping")
    parser.add_argument("--split-seed", default="mi01-rwc-p-v1")
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    try:
        manifest = build_manifest(args.metadata_csv, args.audio_root, args.beats_root,
                                  args.subset, args.split_seed)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n",
                               encoding="utf-8")
        counts = {name: sum(1 for item in manifest["assets"] if item["split"] == name)
                  for name in ("development", "validation", "held_out")}
        print(json.dumps({"output": str(args.output), "assets": len(manifest["assets"]),
                          "split_counts": counts}, indent=2))
        return 0
    except (OSError, BuildError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
