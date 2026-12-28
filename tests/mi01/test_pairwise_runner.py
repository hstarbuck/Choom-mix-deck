import json
import os
import tempfile
import unittest
import wave
import math
from pathlib import Path

from tools.mi01.run_pairwise_experiment import build_candidate, run_experiment


def write_tone(path, frequency):
    with wave.open(str(path), "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(22050)
        frames = bytearray()
        for i in range(22050 * 8):
            sample = int(0.4 * math.sin(2 * math.pi * frequency * i / 22050) * 32767)
            frames.extend(sample.to_bytes(2, "little", signed=True))
        wav.writeframes(frames)


def record(candidate_id, incoming_path="low.wav"):
    window = {"path": "low.wav", "start_seconds": 0, "duration_seconds": 8,
              "bpm": 120, "grid_offset_seconds": 0}
    incoming = dict(window, path=incoming_path)
    return {
        "schema_version": 1,
        "candidate_id": candidate_id,
        "outgoing_track_id": "track-a",
        "incoming_track_id": "track-b-" + candidate_id,
        "overlap_seconds": 8,
        "usable_audio_seconds": 30,
        "outgoing": window,
        "incoming": incoming,
    }


class PairwiseExperimentRunnerTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name) / "audio"
        self.root.mkdir()
        write_tone(self.root / "low.wav", 70)
        write_tone(self.root / "high.wav", 900)
        self.input = Path(self.temp.name) / "candidates.jsonl"
        self.output = Path(self.temp.name) / "ranked.jsonl"

    def tearDown(self):
        self.temp.cleanup()

    def test_runner_ranks_local_candidates_and_writes_explanations(self):
        rows = [record("poor", "high.wav"), record("good", "low.wav")]
        self.input.write_text("\n".join(json.dumps(row) for row in rows) + "\n", encoding="utf-8")
        count = run_experiment(self.input, self.root, self.output)
        results = [json.loads(line) for line in self.output.read_text(encoding="utf-8").splitlines()]
        self.assertEqual(count, 2)
        self.assertEqual(results[0]["candidate_id"], "good")
        self.assertEqual(results[0]["rank"], 1)
        self.assertIn("explanation", results[0])
        self.assertEqual(results[1]["candidate_id"], "poor")

    def test_audio_path_traversal_is_rejected(self):
        row = record("unsafe")
        row["outgoing"]["path"] = "../outside.wav"
        with self.assertRaisesRegex(ValueError, "inside the audio root"):
            build_candidate(row, self.root)

    def test_unknown_record_fields_fail_closed(self):
        row = record("unknown")
        row["mystery"] = True
        with self.assertRaisesRegex(ValueError, "unknown fields"):
            build_candidate(row, self.root)

    def test_schema_version_must_be_an_integer(self):
        row = record("bad-schema")
        row["schema_version"] = 1.0
        with self.assertRaisesRegex(ValueError, "integer 1"):
            build_candidate(row, self.root)

    def test_duplicate_candidate_ids_are_rejected(self):
        rows = [record("duplicate"), record("duplicate")]
        self.input.write_text("\n".join(json.dumps(row) for row in rows) + "\n", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "duplicate candidate_id"):
            run_experiment(self.input, self.root, self.output)

    def test_ablation_is_recorded_in_output(self):
        self.input.write_text(json.dumps(record("ablate")) + "\n", encoding="utf-8")
        run_experiment(self.input, self.root, self.output, ("low_frequency",))
        result = json.loads(self.output.read_text(encoding="utf-8").splitlines()[0])
        self.assertEqual(result["ablation"], ["low_frequency"])


    def test_runner_compares_b1_b2_b3_on_same_candidate_set(self):
        rows = [record("poor", "high.wav"), record("good", "low.wav")]
        self.input.write_text("\\n".join(json.dumps(row) for row in rows) + "\\n", encoding="utf-8")
        run_experiment(self.input, self.root, self.output, compare_baselines=True)
        results = [json.loads(line) for line in self.output.read_text(encoding="utf-8").splitlines()]
        self.assertEqual({row["candidate_id"] for row in results}, {"poor", "good"})
        for row in results:
            self.assertEqual(set(row["scores"]), {
                "B1_mechanical_phrase", "B2_phrase_energy", "B3_full"
            })
            self.assertEqual(set(row["ranks"]), set(row["scores"]))

    def test_runner_rejects_ablation_combined_with_baseline_comparison(self):
        self.input.write_text(json.dumps(record("candidate")) + "\\n", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "cannot be combined"):
            run_experiment(self.input, self.root, self.output, ("texture",), compare_baselines=True)


if __name__ == "__main__":
    unittest.main()
