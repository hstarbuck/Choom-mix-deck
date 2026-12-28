from __future__ import annotations

import csv
import sys
import tempfile
import unittest
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "mi01"))
from build_rwc_manifest import BuildError, build_manifest, deterministic_split  # noqa: E402
from validate_corpus import validate_manifest  # noqa: E402


class RwcManifestBuilderTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.audio = self.root / "audio"
        self.beats = self.root / "beats"
        self.audio.mkdir()
        (self.beats / "RWC-P").mkdir(parents=True)
        self.metadata = self.root / "metadata.csv"
        self._write_wav(self.audio / "RWC_P001.wav", 0)
        self._write_wav(self.audio / "RWC_P002.wav", 1)
        (self.beats / "RWC-P" / "RWC_P001.csv").write_text("0.5;1\n1.0;0\n", encoding="utf-8")
        (self.beats / "RWC-P" / "RWC_P002.csv").write_text("0.4;1\n0.9;0\n", encoding="utf-8")
        rows = [
            {"RWCID":"RWC_P001","CollID":"P","Title":"Track One","Artist":"Artist A","Tempo":"120",
             "GenreMain":"Popular","GenreSub":"J-pop","audio_start":"0.0","audio_end":"1.9","duration":"2.0"},
            {"RWCID":"RWC_P002","CollID":"P","Title":"Track Two","Artist":"Artist B","Tempo":"124",
             "GenreMain":"Popular","GenreSub":"J-pop","audio_start":"0.0","audio_end":"1.9","duration":"2.0"}
        ]
        fields = ["RWCID","CollID","Title","Artist","Tempo","GenreMain","GenreSub",
                  "audio_start","audio_end","duration"]
        with self.metadata.open("w", encoding="utf-8", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames=fields, delimiter=";")
            writer.writeheader()
            writer.writerows(rows)

    def _write_wav(self, path: Path, sample: int) -> None:
        with wave.open(str(path), "wb") as wav:
            wav.setnchannels(1)
            wav.setsampwidth(2)
            wav.setframerate(8000)
            wav.writeframes(sample.to_bytes(2, "little", signed=True) * 16000)

    def test_builds_hash_verified_noncommercial_manifest(self) -> None:
        manifest = build_manifest(self.metadata, self.audio, self.beats, "RWC-P", "test-seed")
        report = validate_manifest(manifest, self.audio)
        self.assertTrue(report["valid"], report["errors"])
        self.assertEqual(report["asset_count"], 2)
        self.assertEqual(report["verified_file_count"], 2)
        for asset in manifest["assets"]:
            self.assertEqual(asset["rights"]["license_id"], "CC-BY-NC-4.0")
            self.assertEqual(asset["annotations"][0]["rights"]["license_id"], "CC-BY-NC-4.0")
            self.assertEqual(asset["annotations"][0]["mapping_status"], "verified")

    def test_artist_assignment_is_stable_and_grouped(self) -> None:
        first = deterministic_split("Same Artist", "seed-1")
        second = deterministic_split("  same   artist  ", "seed-1")
        self.assertEqual(first, second)

    def test_missing_beat_annotation_fails_closed(self) -> None:
        (self.beats / "RWC-P" / "RWC_P002.csv").unlink()
        with self.assertRaisesRegex(BuildError, "missing curated beat annotation"):
            build_manifest(self.metadata, self.audio, self.beats, "RWC-P", "test-seed")

    def test_audio_duration_mismatch_fails_closed(self) -> None:
        text = self.metadata.read_text(encoding="utf-8")
        self.metadata.write_text(text.replace(";2.0\n", ";20.0\n", 1), encoding="utf-8")
        with self.assertRaisesRegex(BuildError, "duration mismatch"):
            build_manifest(self.metadata, self.audio, self.beats, "RWC-P", "test-seed")


if __name__ == "__main__":
    unittest.main()
