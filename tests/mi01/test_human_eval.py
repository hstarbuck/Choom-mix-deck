import json
import tempfile
import unittest
import wave
from pathlib import Path

from tools.mi01.human_eval import create_blinded_ballots, summarize_votes


class HumanEvaluationTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.audio = self.root / "audio"
        self.audio.mkdir()
        for name, frequency in (("a.wav", 440), ("b.wav", 660), ("c.wav", 880)):
            with wave.open(str(self.audio / name), "wb") as output:
                output.setnchannels(1)
                output.setsampwidth(2)
                output.setframerate(8000)
                output.writeframes(b"\x00\x00" * 800)
        self.input = self.root / "candidates.jsonl"
        self.ballots = self.root / "ballots.jsonl"
        self.key = self.root / "key.jsonl"

    def tearDown(self):
        self.temp.cleanup()

    def write_candidates(self, rows):
        self.input.write_text("".join(json.dumps(row) + "\n" for row in rows), encoding="utf-8")

    def test_blinded_ballots_are_deterministic_and_identity_is_separate(self):
        self.write_candidates([
            {"candidate_id": "A", "comparison_group": "same-outgoing", "audio_path": "a.wav"},
            {"candidate_id": "B", "comparison_group": "same-outgoing", "audio_path": "b.wav"},
            {"candidate_id": "C", "comparison_group": "same-outgoing", "audio_path": "c.wav"},
        ])
        count = create_blinded_ballots(self.input, self.audio, self.ballots, self.key, seed=17)
        first = self.ballots.read_text(encoding="utf-8")
        create_blinded_ballots(self.input, self.audio, self.ballots, self.key, seed=17)
        self.assertEqual(count, 3)
        self.assertEqual(first, self.ballots.read_text(encoding="utf-8"))
        self.assertNotIn('"candidate_id"', first)
        self.assertIn('"candidate_id"', self.key.read_text(encoding="utf-8"))

    def test_every_pair_is_compared_once_within_group(self):
        self.write_candidates([
            {"candidate_id": value, "comparison_group": "g", "audio_path": f"{value.lower()}.wav"}
            for value in ("A", "B", "C")
        ])
        self.assertEqual(create_blinded_ballots(self.input, self.audio, self.ballots, self.key, seed=2), 3)

    def test_groups_need_at_least_two_candidates(self):
        self.write_candidates([{"candidate_id": "A", "comparison_group": "g", "audio_path": "a.wav"}])
        with self.assertRaisesRegex(ValueError, "at least two"):
            create_blinded_ballots(self.input, self.audio, self.ballots, self.key, seed=1)

    def test_path_traversal_is_rejected(self):
        self.write_candidates([
            {"candidate_id": "A", "comparison_group": "g", "audio_path": "../outside.wav"},
            {"candidate_id": "B", "comparison_group": "g", "audio_path": "b.wav"},
        ])
        with self.assertRaisesRegex(ValueError, "outside audio_root"):
            create_blinded_ballots(self.input, self.audio, self.ballots, self.key, seed=1)

    def test_duplicate_candidate_ids_are_rejected(self):
        self.write_candidates([
            {"candidate_id": "A", "comparison_group": "g", "audio_path": "a.wav"},
            {"candidate_id": "A", "comparison_group": "g", "audio_path": "b.wav"},
        ])
        with self.assertRaisesRegex(ValueError, "duplicate"):
            create_blinded_ballots(self.input, self.audio, self.ballots, self.key, seed=1)

    def test_vote_summary_counts_ties_and_rejects_duplicate_listener_votes(self):
        self.write_candidates([
            {"candidate_id": "A", "comparison_group": "g", "audio_path": "a.wav"},
            {"candidate_id": "B", "comparison_group": "g", "audio_path": "b.wav"},
        ])
        create_blinded_ballots(self.input, self.audio, self.ballots, self.key, seed=1)
        ballot_id = json.loads(self.ballots.read_text(encoding="utf-8"))["ballot_id"]
        responses = self.root / "responses.jsonl"
        responses.write_text("".join(json.dumps(row) + "\n" for row in [
            {"ballot_id": ballot_id, "listener_id": "listener-1", "choice": "left"},
            {"ballot_id": ballot_id, "listener_id": "listener-2", "choice": "tie"},
        ]), encoding="utf-8")
        summary = summarize_votes(self.ballots, responses)
        self.assertEqual(summary["response_count"], 2)
        self.assertEqual(summary["ballots"][0]["left"], 1)
        self.assertEqual(summary["ballots"][0]["tie"], 1)
        responses.write_text(responses.read_text(encoding="utf-8") +
                             json.dumps({"ballot_id": ballot_id, "listener_id": "listener-1", "choice": "right"}) + "\n",
                             encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "duplicate listener"):
            summarize_votes(self.ballots, responses)

    def test_missing_or_invalid_ballot_responses_are_rejected(self):
        self.write_candidates([
            {"candidate_id": "A", "comparison_group": "g", "audio_path": "a.wav"},
            {"candidate_id": "B", "comparison_group": "g", "audio_path": "b.wav"},
        ])
        create_blinded_ballots(self.input, self.audio, self.ballots, self.key, seed=1)
        responses = self.root / "responses.jsonl"
        responses.write_text(json.dumps({
            "ballot_id": "unknown", "listener_id": "listener", "choice": "left"
        }) + "\n", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "unknown ballot"):
            summarize_votes(self.ballots, responses)


    def test_output_cannot_overwrite_candidate_manifest(self):
        self.write_candidates([
            {"candidate_id": "A", "comparison_group": "g", "audio_path": "a.wav"},
            {"candidate_id": "B", "comparison_group": "g", "audio_path": "b.wav"},
        ])
        with self.assertRaisesRegex(ValueError, "must not overwrite"):
            create_blinded_ballots(self.input, self.audio, self.input, self.key, seed=1)

    def test_non_string_vote_choice_is_rejected_without_crashing(self):
        self.write_candidates([
            {"candidate_id": "A", "comparison_group": "g", "audio_path": "a.wav"},
            {"candidate_id": "B", "comparison_group": "g", "audio_path": "b.wav"},
        ])
        create_blinded_ballots(self.input, self.audio, self.ballots, self.key, seed=1)
        ballot_id = json.loads(self.ballots.read_text(encoding="utf-8"))["ballot_id"]
        responses = self.root / "responses.jsonl"
        responses.write_text(json.dumps({
            "ballot_id": ballot_id, "listener_id": "listener", "choice": []
        }) + "\\n", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "choice must be"):
            summarize_votes(self.ballots, responses)


    def test_outputs_must_not_be_written_into_audio_root(self):
        self.write_candidates([
            {"candidate_id": "A", "comparison_group": "g", "audio_path": "a.wav"},
            {"candidate_id": "B", "comparison_group": "g", "audio_path": "b.wav"},
        ])
        with self.assertRaisesRegex(ValueError, "outside the audio root"):
            create_blinded_ballots(self.input, self.audio, self.audio / "ballots.jsonl",
                                   self.key, seed=1)


if __name__ == "__main__":
    unittest.main()
