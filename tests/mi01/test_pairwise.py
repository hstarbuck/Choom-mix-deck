import unittest

from tools.mi01.pairwise import TransitionCandidate, WindowEvidence, evaluate, rank


def candidate(candidate_id="a", **changes):
    values = dict(
        candidate_id=candidate_id,
        outgoing_track_id="track-a",
        incoming_track_id="track-b",
        overlap_seconds=16.0,
        usable_audio_seconds=32.0,
        evidence=WindowEvidence(0.9, 0.8, 0.7, 0.6, 0.8, 0.7, 0.9),
    )
    values.update(changes)
    return TransitionCandidate(**values)


class PairwiseEvaluatorTests(unittest.TestCase):
    def test_complete_evidence_returns_explainable_score(self):
        result = evaluate(candidate())
        self.assertTrue(result.feasible)
        self.assertFalse(result.abstain)
        self.assertIsNotNone(result.score)
        self.assertEqual(result.coverage, 1.0)
        self.assertEqual(len(result.explanation), 6)

    def test_hard_failure_excludes_candidate_regardless_of_score(self):
        result = evaluate(candidate(hard_failures=("tempo exceeds safe range",)))
        self.assertFalse(result.feasible)
        self.assertTrue(result.abstain)
        self.assertIsNone(result.score)

    def test_missing_evidence_reduces_coverage_not_fake_zero(self):
        evidence = WindowEvidence(0.9, 0.8, None, None, 0.8, 0.7, 0.9)
        result = evaluate(candidate(evidence=evidence))
        self.assertAlmostEqual(result.coverage, 0.70 / 1.00)
        self.assertTrue(any("unavailable" in item for item in result.explanation))

    def test_low_coverage_abstains(self):
        evidence = WindowEvidence(0.9, None, None, None, None, None, 0.9)
        result = evaluate(candidate(evidence=evidence))
        self.assertTrue(result.abstain)
        self.assertIsNone(result.score)

    def test_low_confidence_abstains(self):
        evidence = WindowEvidence(0.9, 0.8, 0.7, 0.6, 0.8, 0.7, 0.2)
        result = evaluate(candidate(evidence=evidence))
        self.assertTrue(result.abstain)

    def test_ablation_changes_denominator_and_is_deterministic(self):
        full = evaluate(candidate())
        no_vocals = evaluate(candidate(), ablate=("vocal",))
        self.assertNotEqual(full.score, no_vocals.score)
        self.assertEqual(no_vocals.coverage, 1.0)

    def test_ranking_is_stable_and_excluded_items_remain_visible(self):
        weak = candidate("weak", evidence=WindowEvidence(0.4, 0.4, 0.4, 0.4, 0.4, 0.4, 0.9))
        blocked = candidate("blocked", hard_failures=("insufficient usable audio",))
        results = rank([weak, blocked, candidate("strong")])
        self.assertEqual([r.candidate_id for r in results], ["strong", "weak", "blocked"])
        self.assertIsNone(results[-1].score)

    def test_invalid_inputs_fail_closed(self):
        with self.assertRaises(ValueError):
            evaluate(candidate(overlap_seconds=40.0))
        with self.assertRaises(ValueError):
            evaluate(candidate(evidence=WindowEvidence(1.2, 0.8, 0.7, 0.6, 0.8, 0.7, 0.9)))
        with self.assertRaises(ValueError):
            evaluate(candidate(), ablate=("invented",))


if __name__ == "__main__":
    unittest.main()
