#!/usr/bin/env python3
"""Validate a local MI-01 corpus manifest without uploading or decoding audio."""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import sys
from pathlib import Path
from typing import Any

SHA256_RE = re.compile(r"^[0-9a-f]{64}$")
SPLITS = {"development", "validation", "held_out"}
RIGHTS_VALUES = {"yes", "no", "unknown"}
CLASSIFICATIONS = {"redistributable", "research_only", "local_only", "excluded"}


class ManifestError(Exception):
    pass


def _require(condition: bool, message: str, errors: list[str]) -> None:
    if not condition:
        errors.append(message)


def _safe_audio_path(root: Path, relative: str) -> Path:
    candidate = (root / relative).resolve()
    base = root.resolve()
    if candidate == base or base not in candidate.parents:
        raise ManifestError(f"audio path escapes audio root: {relative}")
    return candidate


def _sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def validate_manifest(manifest: dict[str, Any], audio_root: Path) -> dict[str, Any]:
    errors: list[str] = []
    warnings: list[str] = []
    _require(manifest.get("schema_version") == 1, "schema_version must be 1", errors)
    _require(isinstance(manifest.get("corpus_id"), str) and bool(manifest.get("corpus_id", "").strip()),
             "corpus_id is required", errors)
    _require(isinstance(manifest.get("corpus_version"), str) and bool(manifest.get("corpus_version", "").strip()),
             "corpus_version is required", errors)
    _require(manifest.get("purpose") == "noncommercial_research",
             "purpose must be noncommercial_research for this research corpus validator", errors)

    assets = manifest.get("assets")
    _require(isinstance(assets, list) and bool(assets), "assets must be a non-empty array", errors)
    if not isinstance(assets, list):
        assets = []

    ids: set[str] = set()
    paths: set[str] = set()
    hashes: dict[str, str] = {}
    artists: dict[str, str] = {}
    compositions: dict[str, str] = {}
    verified_files = 0

    for index, asset in enumerate(assets):
        prefix = f"assets[{index}]"
        if not isinstance(asset, dict):
            errors.append(f"{prefix} must be an object")
            continue

        asset_id = asset.get("asset_id")
        _require(isinstance(asset_id, str) and bool(asset_id.strip()), f"{prefix}.asset_id is required", errors)
        if isinstance(asset_id, str):
            _require(asset_id not in ids, f"duplicate asset_id: {asset_id}", errors)
            ids.add(asset_id)

        source = asset.get("source")
        if not isinstance(source, dict):
            errors.append(f"{prefix}.source must be an object")
            source = {}
        for field in ("dataset", "dataset_version", "source_id", "source_url"):
            _require(isinstance(source.get(field), str) and bool(source.get(field, "").strip()),
                     f"{prefix}.source.{field} is required", errors)

        file_info = asset.get("file")
        if not isinstance(file_info, dict):
            errors.append(f"{prefix}.file must be an object")
            file_info = {}
        relative = file_info.get("path")
        digest = file_info.get("sha256")
        _require(isinstance(relative, str) and bool(relative.strip()), f"{prefix}.file.path is required", errors)
        _require(isinstance(digest, str) and bool(SHA256_RE.fullmatch(digest)),
                 f"{prefix}.file.sha256 must be 64 lowercase hex characters", errors)
        _require(isinstance(file_info.get("duration_seconds"), (int, float)) and
                 not isinstance(file_info.get("duration_seconds"), bool) and file_info.get("duration_seconds", 0) > 0,
                 f"{prefix}.file.duration_seconds must be positive", errors)
        _require(isinstance(file_info.get("sample_rate_hz"), int) and file_info.get("sample_rate_hz", 0) > 0,
                 f"{prefix}.file.sample_rate_hz must be a positive integer", errors)
        _require(isinstance(file_info.get("channels"), int) and file_info.get("channels", 0) > 0,
                 f"{prefix}.file.channels must be a positive integer", errors)

        if isinstance(relative, str) and relative.strip():
            _require(relative not in paths, f"duplicate file path: {relative}", errors)
            paths.add(relative)
            try:
                audio_path = _safe_audio_path(audio_root, relative)
                _require(audio_path.is_file(), f"{prefix}: audio file not found: {relative}", errors)
                if audio_path.is_file() and isinstance(digest, str) and SHA256_RE.fullmatch(digest):
                    actual = _sha256(audio_path)
                    _require(actual == digest, f"{prefix}: SHA-256 mismatch for {relative}", errors)
                    if actual == digest:
                        verified_files += 1
                        previous = hashes.get(actual)
                        _require(previous is None, f"duplicate audio content hash shared by {previous} and {asset_id}", errors)
                        hashes[actual] = str(asset_id)
            except (OSError, ManifestError) as exc:
                errors.append(f"{prefix}: {exc}")

        rights = asset.get("rights")
        if not isinstance(rights, dict):
            errors.append(f"{prefix}.rights must be an object")
            rights = {}
        for field in ("license_id", "license_url", "attribution"):
            _require(isinstance(rights.get(field), str) and bool(rights.get(field, "").strip()),
                     f"{prefix}.rights.{field} is required", errors)
        for field in ("commercial_use", "modification", "redistribution"):
            _require(isinstance(rights.get(field), str) and rights.get(field) in RIGHTS_VALUES and rights.get(field) != "unknown",
                     f"{prefix}.rights.{field} must be explicitly yes or no (unknown is excluded)", errors)
        _require(isinstance(rights.get("classification"), str) and rights.get("classification") in CLASSIFICATIONS and
                 rights.get("classification") != "excluded",
                 f"{prefix}.rights.classification must be redistributable, research_only or local_only", errors)
        if rights.get("commercial_use") == "no":
            _require(rights.get("classification") in {"research_only", "local_only"},
                     f"{prefix}: non-commercial material must be research_only or local_only", errors)
        if rights.get("license_id") == "CC-BY-NC-4.0":
            _require(rights.get("commercial_use") == "no",
                     f"{prefix}: CC-BY-NC-4.0 must declare commercial_use=no", errors)
        if rights.get("license_id") == "CC-BY-NC-ND-4.0":
            _require(rights.get("commercial_use") == "no" and rights.get("modification") == "no",
                     f"{prefix}: CC-BY-NC-ND-4.0 must declare commercial_use=no and modification=no", errors)
            warnings.append(f"{asset_id}: no-derivatives licence; treat source audio as read-only and review derived-output publication separately")

        split = asset.get("split")
        _require(isinstance(split, str) and split in SPLITS, f"{prefix}.split must be one of {sorted(SPLITS)}", errors)
        artist = asset.get("artist_id")
        composition = asset.get("composition_id")
        _require(isinstance(artist, str) and bool(artist.strip()), f"{prefix}.artist_id is required", errors)
        _require(isinstance(composition, str) and bool(composition.strip()), f"{prefix}.composition_id is required", errors)
        if isinstance(artist, str) and artist and isinstance(split, str) and split in SPLITS:
            prior = artists.get(artist)
            _require(prior is None or prior == split, f"artist leakage: {artist} appears in {prior} and {split}", errors)
            artists[artist] = str(split)
        if isinstance(composition, str) and composition and isinstance(split, str) and split in SPLITS:
            prior = compositions.get(composition)
            _require(prior is None or prior == split,
                     f"composition leakage: {composition} appears in {prior} and {split}", errors)
            compositions[composition] = str(split)

        annotations = asset.get("annotations", [])
        _require(isinstance(annotations, list), f"{prefix}.annotations must be an array", errors)
        if isinstance(annotations, list):
            for annotation_index, annotation in enumerate(annotations):
                ap = f"{prefix}.annotations[{annotation_index}]"
                if not isinstance(annotation, dict):
                    errors.append(f"{ap} must be an object")
                    continue
                for field in ("scheme", "version", "source_id", "audio_sha256", "mapping_status"):
                    _require(isinstance(annotation.get(field), str) and bool(annotation.get(field, "").strip()),
                             f"{ap}.{field} is required", errors)
                _require(annotation.get("mapping_status") == "verified",
                         f"{ap}.mapping_status must be verified before evaluation", errors)
                _require(annotation.get("audio_sha256") == digest,
                         f"{ap}.audio_sha256 must match the asset audio hash", errors)
                annotation_rights = annotation.get("rights")
                if not isinstance(annotation_rights, dict):
                    errors.append(f"{ap}.rights must be an object with its own annotation licence")
                    annotation_rights = {}
                for field in ("license_id", "license_url", "attribution"):
                    _require(isinstance(annotation_rights.get(field), str) and
                             bool(annotation_rights.get(field, "").strip()),
                             f"{ap}.rights.{field} is required", errors)
                for field in ("commercial_use", "modification", "redistribution"):
                    value = annotation_rights.get(field)
                    _require(isinstance(value, str) and value in RIGHTS_VALUES and value != "unknown",
                             f"{ap}.rights.{field} must be explicitly yes or no", errors)
                classification = annotation_rights.get("classification")
                _require(isinstance(classification, str) and classification in CLASSIFICATIONS and
                         classification != "excluded",
                         f"{ap}.rights.classification must be redistributable, research_only or local_only", errors)
                if annotation_rights.get("license_id") == "CC-BY-NC-4.0":
                    _require(annotation_rights.get("commercial_use") == "no",
                             f"{ap}: CC-BY-NC-4.0 must declare commercial_use=no", errors)
                if annotation_rights.get("license_id") == "CC-BY-NC-ND-4.0":
                    _require(annotation_rights.get("commercial_use") == "no" and
                             annotation_rights.get("modification") == "no",
                             f"{ap}: CC-BY-NC-ND-4.0 must declare commercial_use=no and modification=no", errors)

    return {
        "schema_version": 1,
        "corpus_id": manifest.get("corpus_id"),
        "corpus_version": manifest.get("corpus_version"),
        "asset_count": len(assets),
        "verified_file_count": verified_files,
        "split_counts": {
            split: sum(1 for item in assets if isinstance(item, dict) and item.get("split") == split)
            for split in sorted(SPLITS)
        },
        "errors": errors,
        "warnings": warnings,
        "valid": not errors,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", required=True, type=Path)
    parser.add_argument("--audio-root", required=True, type=Path)
    parser.add_argument("--json-report", type=Path)
    args = parser.parse_args()
    try:
        manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
        if not isinstance(manifest, dict):
            raise ManifestError("manifest root must be a JSON object")
        report = validate_manifest(manifest, args.audio_root)
    except (OSError, json.JSONDecodeError, ManifestError) as exc:
        report = {"valid": False, "errors": [str(exc)], "warnings": []}
    rendered = json.dumps(report, indent=2, sort_keys=True)
    print(rendered)
    if args.json_report:
        args.json_report.parent.mkdir(parents=True, exist_ok=True)
        args.json_report.write_text(rendered + "\n", encoding="utf-8")
    return 0 if report.get("valid") else 2


if __name__ == "__main__":
    sys.exit(main())
