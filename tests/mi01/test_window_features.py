import math
import os
import tempfile
import unittest
import wave

from tools.mi01.window_features import TrackWindow, build_pairwise_evidence, measure_window


def write_tone(path, *, rate=22050, seconds=12, frequency=90, amplitude=0.5, channels=2, invert_right=False):
    with wave.open(path, "wb") as wav:
        wav.setnchannels(channels)
        wav.setsampwidth(2)
        wav.setframerate(rate)
        frames = bytearray()
        for i in range(rate * seconds):
            sample = int(max(-1.0, min(1.0, amplitude * math.sin(2 * math.pi * frequency * i / rate))) * 32767)
            packed = sample.to_bytes(2, "little", signed=True)
            if channels == 2 and invert_right:
                frames.extend(packed + (-sample).to_bytes(2, "little", signed=True))
            else:
                frames.extend(packed * channels)
        wav.writeframes(frames)



def write_enveloped_tone(path, amplitudes, *, rate=22050, frequency=70):
    with wave.open(path, "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(rate)
        frames = bytearray()
        for second, amplitude in enumerate(amplitudes):
            for i in range(rate):
                sample = int(amplitude * math.sin(2 * math.pi * frequency * (second * rate + i) / rate) * 32767)
                frames.extend(sample.to_bytes(2, "little", signed=True))
        wav.writeframes(frames)


class WindowFeatureTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.a = os.path.join(self.temp.name, "a.wav")
        self.b = os.path.join(self.temp.name, "b.wav")
        write_tone(self.a, frequency=70, amplitude=0.5)
        write_tone(self.b, frequency=900, amplitude=0.25)

    def tearDown(self):
        self.temp.cleanup()

    def spec(self, path, *, bpm=120.0, start=0.0):
        return TrackWindow(path, start, 8.0, bpm, 0.0, 8)

    def test_measures_pcm_window_and_returns_bounded_values(self):
        result = measure_window(self.spec(self.a))
        self.assertGreater(result.rms, 0.0)
        self.assertGreater(result.low_band_rms, 0.0)
        self.assertGreaterEqual(result.confidence, 0.0)
        self.assertLessEqual(result.confidence, 1.0)
        self.assertEqual(len(result.rms_envelope), 8)

    def test_pairwise_evidence_is_deterministic_and_vocal_is_unknown(self):
        first = build_pairwise_evidence(self.spec(self.a), self.spec(self.b))
        second = build_pairwise_evidence(self.spec(self.a), self.spec(self.b))
        self.assertEqual(first, second)
        self.assertIsNone(first.vocal_fit)
        for value in (first.mechanical_fit, first.phrase_fit, first.low_frequency_fit,
                      first.energy_fit, first.texture_fit, first.confidence):
            self.assertIsNotNone(value)
            self.assertGreaterEqual(value, 0.0)
            self.assertLessEqual(value, 1.0)

    def test_antiphase_stereo_does_not_cancel_to_silence(self):
        anti = os.path.join(self.temp.name, "anti.wav")
        write_tone(anti, frequency=70, amplitude=0.5, invert_right=True)
        result = measure_window(self.spec(anti))
        self.assertGreater(result.rms, 0.1)
        self.assertGreater(result.low_band_rms, 0.1)

    def test_low_frequency_proxy_distinguishes_low_and_high_tones(self):
        low = measure_window(self.spec(self.a))
        high = measure_window(self.spec(self.b))
        self.assertGreater(low.low_band_share, high.low_band_share)
        evidence = build_pairwise_evidence(self.spec(self.a), self.spec(self.b))
        self.assertLess(evidence.low_frequency_fit, 0.5)

    def test_energy_fit_compares_outgoing_tail_with_incoming_head(self):
        outgoing = os.path.join(self.temp.name, "outgoing.wav")
        matching = os.path.join(self.temp.name, "matching.wav")
        mismatching = os.path.join(self.temp.name, "mismatching.wav")
        write_enveloped_tone(outgoing, [0.5] * 6 + [0.05] * 6)
        write_enveloped_tone(matching, [0.05] * 2 + [0.5] * 10)
        write_enveloped_tone(mismatching, [0.5] * 12)
        good = build_pairwise_evidence(self.spec(outgoing), self.spec(matching))
        poor = build_pairwise_evidence(self.spec(outgoing), self.spec(mismatching))
        self.assertGreater(good.energy_fit, poor.energy_fit)

    def test_phrase_fit_uses_grid_phase_without_claiming_phrase_detection(self):
        phrase_a = os.path.join(self.temp.name, "phrase_a.wav")
        phrase_b = os.path.join(self.temp.name, "phrase_b.wav")
        write_tone(phrase_a, seconds=20, frequency=70)
        write_tone(phrase_b, seconds=20, frequency=90)
        same_phase = build_pairwise_evidence(self.spec(phrase_a, start=0.0), self.spec(phrase_b, start=0.0))
        shifted_phase = build_pairwise_evidence(self.spec(phrase_a, start=0.0), self.spec(phrase_b, start=8.0))
        self.assertGreater(same_phase.phrase_fit, shifted_phase.phrase_fit)

    def test_tempo_difference_reduces_mechanical_fit_without_pitch_matching(self):
        close = build_pairwise_evidence(self.spec(self.a, bpm=120), self.spec(self.b, bpm=122))
        far = build_pairwise_evidence(self.spec(self.a, bpm=120), self.spec(self.b, bpm=150))
        self.assertGreater(close.mechanical_fit, far.mechanical_fit)

    def test_pairwise_windows_must_be_time_aligned(self):
        with self.assertRaisesRegex(ValueError, "matching durations"):
            build_pairwise_evidence(self.spec(self.a), TrackWindow(self.b, 0.0, 7.0, 120.0, 0.0))

    def test_window_bounds_are_checked_before_reading(self):
        with self.assertRaises(ValueError):
            measure_window(TrackWindow(self.a, 10.0, 8.0, 120.0, 0.0))
        with self.assertRaises(ValueError):
            measure_window(TrackWindow(self.a, -1.0, 8.0, 120.0, 0.0))

    def test_truncated_pcm_file_fails_with_clear_error(self):
        truncated = os.path.join(self.temp.name, "truncated.wav")
        write_tone(truncated, seconds=8, frequency=70)
        os.truncate(truncated, os.path.getsize(truncated) - 16)
        with self.assertRaisesRegex(ValueError, "ended before"):
            measure_window(self.spec(truncated))

    def test_silence_is_not_fabricated_into_evidence(self):
        silent = os.path.join(self.temp.name, "silent.wav")
        with wave.open(silent, "wb") as wav:
            wav.setnchannels(1)
            wav.setsampwidth(2)
            wav.setframerate(22050)
            wav.writeframes(bytes(2 * 22050 * 8))
        with self.assertRaisesRegex(ValueError, "silent"):
            measure_window(self.spec(silent))


if __name__ == "__main__":
    unittest.main()
