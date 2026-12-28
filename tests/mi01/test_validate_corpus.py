from __future__ import annotations

import hashlib
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "mi01"))
from validate_corpus import validate_manifest  # noqa: E402


class CorpusManifestValidationTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.audio_root = Path(self.temp.name) / "audio"
        self.audio_root.mkdir()
        self.payload_a = b"fixture audio bytes A"
        self.payload_b = b"fixture audio bytes B"
        (self.audio_root / "a.bin").write_bytes(self.payload_a)
        (self.audio_root / "b.bin").write_bytes(self.payload_b)

    def asset(self, asset_id: str, filename: str, payload: bytes, artist: str,
              composition: str, split: str) -> dict:
        digest = hashlib.sha256(payload).hexdigest()
        return {
            "asset_id": asset_id,
            "source": {
                "dataset": "MI01-validator-fixture",
                "dataset_version": "test-1",
                "source_id": asset_id,
                "source_url": "https://example.invalid/fixture"
            },
            "file": {
                "path": filename,
                "sha256": digest,
                "duration_seconds": 42.0,
                "sample_rate_hz": 44100,
                "channels": 2
            },
            "rights": {
                "license_id": "CC-BY-4.0",
                "license_url": "https://creativecommons.org/licenses/by/4.0/",
                "attribution": "Fixture attribution",
                "commercial_use": "yes",
                "modification": "yes",
                "redistribution": "yes",
                "classification": "redistributable"
            },
            "artist_id": artist,
            "composition_id": composition,
            "split": split,
            "annotations": [{
                "scheme": "fixture-beat-grid",
                "version": "1",
                "source_id": "annotation-" + asset_id,
                "audio_sha256": digest,
                "mapping_status": "verified",
                "rights": {
                    "license_id": "CC-BY-NC-4.0",
                    "license_url": "https://creativecommons.org/licenses/by-nc/4.0/",
                    "attribution": "Curated annotation attribution",
                    "commercial_use": "no",
                    "modification": "yes",
                    "redistribution": "yes",
                    "classification": "research_only"
                }
            }]
        }

    def manifest(self) -> dict:
        return {
            "schema_version": 1,
            "corpus_id": "validator-fixture",
            "corpus_version": "1.0.0",
            "purpose": "noncommercial_research",
            "assets": [
                self.asset("asset-a", "a.bin", self.payload_a, "artist-a", "composition-a", "development"),
                self.asset("asset-b", "b.bin", self.payload_b, "artist-b", "composition-b", "held_out")
            ]
        }

    def test_valid_manifest_verifies_hashes_and_splits(self) -> None:
        report = validate_manifest(self.manifest(), self.audio_root)
        self.assertTrue(report["valid"], report["errors"])
        self.assertEqual(report["asset_count"], 2)
        self.assertEqual(report["verified_file_count"], 2)
        self.assertEqual(report["split_counts"]["development"], 1)
        self.assertEqual(report["split_counts"]["held_out"], 1)

    def test_audio_hash_mismatch_is_rejected(self) -> None:
        manifest = self.manifest()
        manifest["assets"][0]["file"]["sha256"] = "0" * 64
        report = validate_manifest(manifest, self.audio_root)
        self.assertFalse(report["valid"])
        self.assertTrue(any("SHA-256 mismatch" in error for error in report["errors"]))

    def test_artist_leakage_across_splits_is_rejected(self) -> None:
        manifest = self.manifest()
        manifest["assets"][1]["artist_id"] = "artist-a"
        report = validate_manifest(manifest, self.audio_root)
        self.assertFalse(report["valid"])
        self.assertTrue(any("artist leakage" in error for error in report["errors"]))

    def test_unknown_rights_are_rejected(self) -> None:
        manifest = self.manifest()
        manifest["assets"][0]["rights"]["redistribution"] = "unknown"
        report = validate_manifest(manifest, self.audio_root)
        self.assertFalse(report["valid"])
        self.assertTrue(any("redistribution" in error for error in report["errors"]))

    def test_path_traversal_is_rejected(self) -> None:
        manifest = self.manifest()
        manifest["assets"][0]["file"]["path"] = "../outside.bin"
        report = validate_manifest(manifest, self.audio_root)
        self.assertFalse(report["valid"])
        self.assertTrue(any("escapes audio root" in error for error in report["errors"]))

    def test_annotation_must_match_exact_audio_hash(self) -> None:
        manifest = self.manifest()
        manifest["assets"][0]["annotations"][0]["audio_sha256"] = "f" * 64
        report = validate_manifest(manifest, self.audio_root)
        self.assertFalse(report["valid"])
        self.assertTrue(any("audio_sha256 must match" in error for error in report["errors"]))

    def test_annotation_rights_are_required_separately(self) -> None:
        manifest = self.manifest()
        del manifest["assets"][0]["annotations"][0]["rights"]
        report = validate_manifest(manifest, self.audio_root)
        self.assertFalse(report["valid"])
        self.assertTrue(any("annotation licence" in error for error in report["errors"]))

    def test_malformed_enum_types_are_reported_not_crashed(self) -> None:
        manifest = self.manifest()
        manifest["assets"][0]["split"] = ["development"]
        manifest["assets"][0]["rights"]["redistribution"] = ["yes"]
        manifest["assets"][0]["rights"]["classification"] = ["research_only"]
        report = validate_manifest(manifest, self.audio_root)
        self.assertFalse(report["valid"])
        self.assertTrue(any(".split must be one of" in error for error in report["errors"]))
        self.assertTrue(any("redistribution" in error for error in report["errors"]))
        self.assertTrue(any("classification" in error for error in report["errors"]))

    def test_noncommercial_no_derivatives_requires_explicit_restrictions(self) -> None:
        manifest = self.manifest()
        rights = manifest["assets"][0]["rights"]
        rights.update({
            "license_id": "CC-BY-NC-ND-4.0",
            "commercial_use": "no",
            "modification": "no",
            "redistribution": "no",
            "classification": "research_only"
        })
        report = validate_manifest(manifest, self.audio_root)
        self.assertTrue(report["valid"], report["errors"])
        self.assertTrue(any("no-derivatives licence" in warning for warning in report["warnings"]))


if __name__ == "__main__":
    unittest.main()
