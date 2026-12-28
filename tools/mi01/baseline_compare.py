"""Compare MI-01 transition strategies on one identical candidate set.

B1 is mechanical + grid-phase; B2 is grid-phase + energy trajectory;
B3 is the full currently available pairwise evaluator. Scores are uncalibrated.
"""
from __future__ import annotations

from dataclasses import asdict, dataclass
from typing import Iterable

from tools.mi01.pairwise import Evaluation, TransitionCandidate, rank


STRATEGIES = {
    "B1_mechanical_phrase": ("low_frequency", "vocal", "energy", "texture"),
    "B2_phrase_energy": ("mechanical", "low_frequency", "vocal", "texture"),
    "B3_full": (),
}


@dataclass(frozen=True)
class StrategyResult:
    candidate_id: str
    scores: dict[str, float | None]
    ranks: dict[str, int | None]
    abstentions: dict[str, bool]
    coverage: dict[str, float]
    confidence: float
    score_deltas_vs_b1: dict[str, float | None]


def compare_strategies(candidates: Iterable[TransitionCandidate]) -> list[StrategyResult]:
    """Score every candidate under B1/B2/B3 without changing the candidate set."""
    items = list(candidates)
    if not items:
        raise ValueError("at least one candidate is required")
    ids = [item.candidate_id for item in items]
    if len(set(ids)) != len(ids):
        raise ValueError("candidate IDs must be unique")

    ranked: dict[str, list[Evaluation]] = {}
    for name, removed in STRATEGIES.items():
        ranked[name] = rank(items, ablate=removed)

    by_strategy = {
        name: {result.candidate_id: result for result in results}
        for name, results in ranked.items()
    }
    rank_maps: dict[str, dict[str, int | None]] = {}
    for name, results in by_strategy.items():
        ordered = [result.candidate_id for result in ranked[name] if result.score is not None]
        rank_maps[name] = {candidate_id: position for position, candidate_id in enumerate(ordered, 1)}
        rank_maps[name].update({candidate_id: None for candidate_id in ids if candidate_id not in rank_maps[name]})

    output = []
    for candidate in sorted(items, key=lambda item: item.candidate_id):
        evaluations = {name: by_strategy[name][candidate.candidate_id] for name in STRATEGIES}
        scores = {name: evaluations[name].score for name in STRATEGIES}
        baseline = scores["B1_mechanical_phrase"]
        deltas = {
            name: (score - baseline if score is not None and baseline is not None else None)
            for name, score in scores.items()
        }
        output.append(StrategyResult(
            candidate_id=candidate.candidate_id,
            scores=scores,
            ranks={name: rank_maps[name][candidate.candidate_id] for name in STRATEGIES},
            abstentions={name: evaluations[name].abstain for name in STRATEGIES},
            coverage={name: evaluations[name].coverage for name in STRATEGIES},
            confidence=candidate.evidence.confidence,
            score_deltas_vs_b1=deltas,
        ))
    return output
