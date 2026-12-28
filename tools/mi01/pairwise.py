"""MI-01E pairwise transition evaluator (offline research prototype).

Scores are ranking aids, not probabilities or claims of musical quality.
Feature extraction and human validation are deliberately separate.
"""
from __future__ import annotations

from dataclasses import dataclass, asdict
from typing import Iterable


@dataclass(frozen=True)
class WindowEvidence:
    """Pairwise evidence already measured for one directed A-to-B window pair.

    All fit/confidence fields are normalized to [0, 1]. A feature extractor
    must use None when it cannot measure a feature; it must not invent zero.
    """
    mechanical_fit: float | None
    phrase_fit: float | None
    low_frequency_fit: float | None
    vocal_fit: float | None
    energy_fit: float | None
    texture_fit: float | None
    confidence: float


@dataclass(frozen=True)
class TransitionCandidate:
    candidate_id: str
    outgoing_track_id: str
    incoming_track_id: str
    overlap_seconds: float
    usable_audio_seconds: float
    evidence: WindowEvidence
    hard_failures: tuple[str, ...] = ()
    risks: tuple[str, ...] = ()


@dataclass(frozen=True)
class Evaluation:
    candidate_id: str
    feasible: bool
    abstain: bool
    score: float | None
    confidence: float
    coverage: float
    components: dict[str, float | None]
    hard_failures: tuple[str, ...]
    risks: tuple[str, ...]
    explanation: tuple[str, ...]


WEIGHTS = {
    "mechanical": 0.25,
    "phrase": 0.20,
    "low_frequency": 0.15,
    "vocal": 0.15,
    "energy": 0.15,
    "texture": 0.10,
}
FEATURE_FIELDS = {
    "mechanical": "mechanical_fit",
    "phrase": "phrase_fit",
    "low_frequency": "low_frequency_fit",
    "vocal": "vocal_fit",
    "energy": "energy_fit",
    "texture": "texture_fit",
}


def _validate(candidate: TransitionCandidate) -> None:
    if not candidate.candidate_id or not candidate.outgoing_track_id or not candidate.incoming_track_id:
        raise ValueError("candidate and track identifiers must be non-empty")
    if candidate.outgoing_track_id == candidate.incoming_track_id:
        raise ValueError("outgoing and incoming track IDs must differ")
    if candidate.overlap_seconds <= 0 or candidate.usable_audio_seconds < 0:
        raise ValueError("durations must be positive overlap and non-negative usable audio")
    if candidate.overlap_seconds > candidate.usable_audio_seconds:
        raise ValueError("overlap exceeds available usable audio")
    values = [getattr(candidate.evidence, field) for field in FEATURE_FIELDS.values()]
    values.append(candidate.evidence.confidence)
    if any(v is not None and not 0.0 <= v <= 1.0 for v in values):
        raise ValueError("feature and confidence values must be in [0, 1]")


def evaluate(candidate: TransitionCandidate, *, ablate: Iterable[str] = ()) -> Evaluation:
    """Evaluate one directed transition. Missing evidence reduces coverage.

    A hard failure always excludes the candidate. Scores are uncalibrated and
    must never be rendered as probabilities. Abstention is explicit.
    """
    _validate(candidate)
    removed = set(ablate)
    unknown = removed.difference(WEIGHTS)
    if unknown:
        raise ValueError(f"unknown ablation(s): {', '.join(sorted(unknown))}")

    components = {
        name: getattr(candidate.evidence, FEATURE_FIELDS[name])
        for name in WEIGHTS
    }
    active = {name: weight for name, weight in WEIGHTS.items() if name not in removed}
    denominator = sum(active.values())
    if denominator <= 0:
        raise ValueError("at least one feature family must remain")

    available_weight = sum(weight for name, weight in active.items() if components[name] is not None)
    coverage = available_weight / denominator
    if available_weight:
        score = sum(active[name] * components[name] for name in active if components[name] is not None) / available_weight
    else:
        score = None

    feasible = not candidate.hard_failures
    abstain = (not feasible) or coverage < 0.60 or candidate.evidence.confidence < 0.35
    explanation = []
    for name in active:
        value = components[name]
        if value is None:
            explanation.append(f"{name}: unavailable; excluded from score")
        else:
            explanation.append(f"{name}: fit {value:.2f}")
    if candidate.hard_failures:
        explanation.extend(f"hard failure: {reason}" for reason in candidate.hard_failures)
    if candidate.risks:
        explanation.extend(f"risk: {risk}" for risk in candidate.risks)
    if abstain and feasible:
        explanation.append("abstain: insufficient feature coverage or evidence confidence")
    return Evaluation(
        candidate_id=candidate.candidate_id,
        feasible=feasible,
        abstain=abstain,
        score=score if feasible and not abstain else None,
        confidence=candidate.evidence.confidence,
        coverage=coverage,
        components=components,
        hard_failures=candidate.hard_failures,
        risks=candidate.risks,
        explanation=tuple(explanation),
    )


def rank(candidates: Iterable[TransitionCandidate], *, ablate: Iterable[str] = ()) -> list[Evaluation]:
    """Rank feasible, non-abstained candidates; preserve excluded results after them."""
    results = [evaluate(candidate, ablate=ablate) for candidate in candidates]
    eligible = sorted(
        (result for result in results if result.score is not None),
        key=lambda result: (-result.score, result.candidate_id),
    )
    excluded = sorted(
        (result for result in results if result.score is None),
        key=lambda result: result.candidate_id,
    )
    return eligible + excluded
