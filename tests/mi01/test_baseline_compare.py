import unittest

from tools.mi01.baseline_compare import compare_strategies
from tools.mi01.pairwise import TransitionCandidate, WindowEvidence


def candidate(candidate_id, mechanical, phrase, energy, *, hard_failures=()):
    return TransitionCandidate(
        candidate_id=candidate_id,
        outgoing_track_id="out-" + candidate_id,
        incoming_track_id="in-" + candidate_id,
        overlap_seconds=8.0,
        usable_audio_seconds=30.0,
        evidence=WindowEvidence(
            mechanical_fit=mechanical,
            phrase_fit=phrase,
            low_frequency_fit=0.5,
            vocal_fit=None,
            energy_fit=energy,
            texture_fit=0.5,
            confidence=0.9,
        ),
        hard_failures=hard_failures,
    )


class BaselineComparisonTests(unittest.TestCase):
    def test_all_strategies_use_same_candidates_and_return_stable_results(self):
        items = [
            candidate("a", 0.9, 0.8, 0.2),
            candidate("b", 0.4, 0.7, 0.95),
            candidate("c", 0.6, 0.6, 0.6),
        ]
        first = compare_strategies(items)
        second = compare_strategies(reversed(items))
        self.assertEqual(first, second)
        self.assertEqual([row.candidate_id for row in first], ["a", "b", "c"])
        for row in first:
            self.assertEqual(set(row.scores), {
                "B1_mechanical_phrase", "B2_phrase_energy", "B3_full"
            })
            self.assertEqual(set(row.ranks), set(row.scores))
            self.assertEqual(set(row.abstentions), set(row.scores))

    def test_baselines_can_disagree_on_candidate_order(self):
        rows = compare_strategies([
            candidate("mechanical", 1.0, 0.9, 0.1),
            candidate("energy", 0.1, 0.9, 1.0),
        ])
        by_id = {row.candidate_id: row for row in rows}
        self.assertLess(by_id["mechanical"].ranks["B1_mechanical_phrase"],
                        by_id["energy"].ranks["B1_mechanical_phrase"])
        self.assertLess(by_id["energy"].ranks["B2_phrase_energy"],
                        by_id["mechanical"].ranks["B2_phrase_energy"])

    def test_hard_failure_is_preserved_in_every_strategy(self):
        rows = compare_strategies([
            candidate("valid", 0.8, 0.8, 0.8),
            candidate("blocked", 1.0, 1.0, 1.0, hard_failures=("unsafe overlap",)),
        ])
        blocked = next(row for row in rows if row.candidate_id == "blocked")
        self.assertTrue(all(blocked.abstentions.values()))
        self.assertTrue(all(value is None for value in blocked.ranks.values()))

    def test_duplicate_ids_fail_closed(self):
        with self.assertRaisesRegex(ValueError, "unique"):
            compare_strategies([candidate("same", 0.5, 0.5, 0.5),
                                candidate("same", 0.5, 0.5, 0.5)])

    def test_empty_input_fails_closed(self):
        with self.assertRaisesRegex(ValueError, "at least one"):
            compare_strategies([])


if __name__ == "__main__":
    unittest.main()
