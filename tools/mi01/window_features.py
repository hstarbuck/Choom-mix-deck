"""Offline PCM window measurements for MI-01 pairwise transition research.

Only integer PCM WAV is accepted. Heuristic outputs are fit proxies, not
vocal detection, source separation, or validated musical judgements.
"""
from __future__ import annotations

from dataclasses import dataclass
import math
import wave

from tools.mi01.pairwise import WindowEvidence


@dataclass(frozen=True)
class TrackWindow:
    path: str
    start_seconds: float
    duration_seconds: float
    bpm: float
    grid_offset_seconds: float
    phrase_bars: int = 8


@dataclass(frozen=True)
class WindowMeasurements:
    rms: float
    low_band_rms: float
    low_band_share: float
    zero_crossing_rate: float
    crest_factor: float
    rms_envelope: tuple[float, ...]
    confidence: float
    sample_rate: int
    duration_seconds: float


def _decode_sample(raw: bytes, width: int) -> float:
    if width == 1:
        return (raw[0] - 128) / 128.0
    value = int.from_bytes(raw, "little", signed=True)
    return value / float(1 << (8 * width - 1))


def measure_window(window: TrackWindow) -> WindowMeasurements:
    if (not math.isfinite(window.start_seconds) or not math.isfinite(window.duration_seconds)
            or window.start_seconds < 0 or not 4.0 <= window.duration_seconds <= 60.0):
        raise ValueError("window must start at or after zero and last 4..60 seconds")
    if not math.isfinite(window.bpm) or not 40.0 <= window.bpm <= 240.0:
        raise ValueError("BPM must be finite and in 40..240")
    if not math.isfinite(window.grid_offset_seconds) or window.phrase_bars <= 0:
        raise ValueError("grid offset must be finite and phrase bars positive")

    try:
        with wave.open(window.path, "rb") as wav:
            channels, width, rate = wav.getnchannels(), wav.getsampwidth(), wav.getframerate()
            if channels not in (1, 2) or width not in (1, 2, 3, 4) or wav.getcomptype() != "NONE":
                raise ValueError("only mono/stereo uncompressed integer PCM WAV is supported")
            if rate < 8000 or rate > 192000:
                raise ValueError("sample rate outside supported 8..192 kHz range")
            first = int(round(window.start_seconds * rate))
            count = int(round(window.duration_seconds * rate))
            if count * channels * width > 32 * 1024 * 1024:
                raise ValueError("requested PCM window exceeds the 32 MiB read budget")
            if first + count > wav.getnframes():
                raise ValueError("requested window extends beyond available audio")
            wav.setpos(first)
            raw = wav.readframes(count)
            if len(raw) != count * channels * width:
                raise ValueError("audio file ended before the requested PCM window was complete")
    except (wave.Error, EOFError) as exc:
        raise ValueError(f"invalid or unreadable PCM WAV: {exc}") from exc

    frame_bytes = channels * width
    stride = max(1, rate // 11025)
    channel_samples: list[list[float]] = [[] for _ in range(channels)]
    for frame in range(0, count, stride):
        group_end = min(count, frame + stride)
        for channel in range(channels):
            group_sum = 0.0
            for source_frame in range(frame, group_end):
                base = source_frame * frame_bytes + channel * width
                group_sum += _decode_sample(raw[base:base + width], width)
            channel_samples[channel].append(group_sum / (group_end - frame))
    sample_count = len(channel_samples[0])
    if sample_count < 1000:
        raise ValueError("window contains too few usable samples")

    effective_rate = rate / stride
    alpha = 1.0 - math.exp(-2.0 * math.pi * 150.0 / effective_rate)
    lows = [0.0] * channels
    previous = [0.0] * channels
    sum_sq = low_sq = peak = 0.0
    crossings = 0
    envelope: list[float] = []
    bin_size = max(1, sample_count // 8)
    bin_sq = bin_count = 0
    for index in range(sample_count):
        frame_energy = 0.0
        for channel in range(channels):
            sample = channel_samples[channel][index]
            lows[channel] += alpha * (sample - lows[channel])
            frame_energy += sample * sample
            low_sq += lows[channel] * lows[channel]
            peak = max(peak, abs(sample))
            if index and ((sample >= 0) != (previous[channel] >= 0)):
                crossings += 1
            previous[channel] = sample
        frame_energy /= channels
        sum_sq += frame_energy
        bin_sq += frame_energy
        bin_count += 1
        if bin_count == bin_size and len(envelope) < 7:
            envelope.append(math.sqrt(bin_sq / bin_count))
            bin_sq = bin_count = 0
    if bin_count:
        envelope.append(math.sqrt(bin_sq / bin_count))
    rms = math.sqrt(sum_sq / sample_count)
    low_rms = math.sqrt(low_sq / (sample_count * channels))
    if rms < 1e-7:
        raise ValueError("silent window cannot provide useful feature evidence")
    return WindowMeasurements(
        rms=rms,
        low_band_rms=low_rms,
        low_band_share=min(1.0, low_rms / rms),
        zero_crossing_rate=crossings / max(1, channels * (sample_count - 1)),
        crest_factor=peak / rms,
        rms_envelope=tuple(envelope),
        confidence=min(0.70, 0.40 + 0.03 * min(window.duration_seconds, 10.0)),
        sample_rate=rate,
        duration_seconds=window.duration_seconds,
    )


def _similarity(a: float, b: float, scale: float) -> float:
    return math.exp(-abs(a - b) / max(scale, 1e-9))


def _phrase_phase(window: TrackWindow) -> float:
    phrase_seconds = (60.0 / window.bpm) * 4.0 * window.phrase_bars
    return ((window.start_seconds - window.grid_offset_seconds) % phrase_seconds) / phrase_seconds


def build_pairwise_evidence(outgoing: TrackWindow, incoming: TrackWindow) -> WindowEvidence:
    """Measure selected, time-aligned windows and form explicit fit proxies.

    Vocal fit is intentionally None: no vocal detector or source separation
    model is present. Bass, energy and texture values are heuristic proxies.
    """
    if abs(outgoing.duration_seconds - incoming.duration_seconds) > 0.01:
        raise ValueError("outgoing and incoming windows must have matching durations")
    a = measure_window(outgoing)
    b = measure_window(incoming)
    mechanical = math.exp(-abs(outgoing.bpm - incoming.bpm) / 18.0)

    phase_distance = abs(_phrase_phase(outgoing) - _phrase_phase(incoming))
    phase_distance = min(phase_distance, 1.0 - phase_distance)
    phrase = math.exp(-phase_distance * 8.0)

    bass = _similarity(a.low_band_share, b.low_band_share, 0.20)
    outgoing_tail = a.rms_envelope[-2:]
    incoming_head = b.rms_envelope[:2]
    energy = sum(_similarity(math.log(max(x, 1e-8)), math.log(max(y, 1e-8)), 0.70)
                 for x, y in zip(outgoing_tail, incoming_head)) / min(len(outgoing_tail), len(incoming_head))
    zcr = _similarity(a.zero_crossing_rate, b.zero_crossing_rate, 0.08)
    crest = _similarity(a.crest_factor, b.crest_factor, 2.0)
    texture = 0.5 * zcr + 0.5 * crest
    return WindowEvidence(
        mechanical_fit=mechanical,
        phrase_fit=phrase,
        low_frequency_fit=bass,
        vocal_fit=None,
        energy_fit=energy,
        texture_fit=texture,
        confidence=min(a.confidence, b.confidence),
    )
