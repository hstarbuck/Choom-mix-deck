#include "BpmAnalyzer.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <new>

namespace choom
{
static inline double interp (const std::vector<float>& v, double idx) noexcept
{
    if (idx < 0 || idx >= (double) v.size() - 1) return 0.0;
    const int i = (int) idx; const double f = idx - i;
    return v[(size_t) i] * (1.0 - f) + v[(size_t) i + 1] * f;
}

BpmResult BpmAnalyzer::analyse (const float* L, const float* R, juce::int64 n, double sr, std::function<bool()> shouldExit)
{
    BpmResult res;
    const juce::int64 maxFrames = (juce::int64) (sr * 240.0);
    n = std::min (n, maxFrames);
    if (n < (juce::int64) (sr * 8.0)) return res;

    // ---- mono, decimated to ~22 kHz
    const int dec = std::max (1, (int) std::lround (sr / 22050.0));
    const double sr2 = sr / dec;
    std::vector<float> x ((size_t) (n / dec));
    float peak = 1e-9f;
    for (size_t i = 0; i < x.size(); ++i)
    {
        float s = 0; for (int k = 0; k < dec; ++k) s += L[i * (size_t) dec + (size_t) k] + R[i * (size_t) dec + (size_t) k];
        x[i] = s / (2.0f * dec); peak = std::max (peak, std::abs (x[i]));
    }
    if (peak < 1e-4f) return res;
    for (auto& v : x) v /= peak;

    // ---- onset envelope: log-magnitude spectral flux, hop 128 @ 22 kHz (~5.8 ms)
    const int order = 9, fftSize = 1 << order, hop = 128;
    juce::dsp::FFT fft (order);
    std::vector<float> win ((size_t) fftSize), data ((size_t) fftSize * 2), prev ((size_t) fftSize / 2 + 1, 0.0f);
    for (int i = 0; i < fftSize; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * i / (fftSize - 1));
    const int nFrames = ((int) x.size() - fftSize) / hop;
    if (nFrames < 400) return res;
    const double binHz = sr2 / fftSize;
    const int kLo = std::max (1, (int) (30.0 / binHz)), kHi = std::min (fftSize / 2, (int) (8000.0 / binHz)), kSplit = (int) (200.0 / binHz);
    std::vector<float> env ((size_t) nFrames, 0.0f), envLow ((size_t) nFrames, 0.0f);
    for (int t = 0; t < nFrames; ++t)
    {
        if ((t & 1023) == 0 && shouldExit && shouldExit()) return res;
        std::fill (data.begin(), data.end(), 0.0f);
        for (int i = 0; i < fftSize; ++i) data[(size_t) i] = x[(size_t) (t * hop + i)] * win[(size_t) i];
        fft.performRealOnlyForwardTransform (data.data(), true);
        float fl = 0, fh = 0;
        for (int k = kLo; k <= kHi; ++k)
        {
            const float mag = std::hypot (data[(size_t) 2 * k], data[(size_t) 2 * k + 1]);
            const float lm = std::log1p (4.0f * mag);
            const float d = lm - prev[(size_t) k];
            prev[(size_t) k] = lm;
            if (d > 0) { if (k <= kSplit) fl += d; else fh += d; }
        }
        env[(size_t) t] = fl * 1.5f + fh;
        envLow[(size_t) t] = fl;
    }
    const double fr = sr2 / hop;

    auto detrend = [&] (std::vector<float>& e)
    {
        const int w = (int) (0.5 * fr);
        std::vector<float> out (e.size());
        double acc = 0; std::vector<double> cs (e.size() + 1, 0.0);
        for (size_t i = 0; i < e.size(); ++i) cs[i + 1] = cs[i] + e[i];
        for (size_t i = 0; i < e.size(); ++i)
        {
            const size_t a = i > (size_t) w ? i - (size_t) w : 0, b = std::min (e.size(), i + (size_t) w + 1);
            const float mean = (float) ((cs[b] - cs[a]) / (double) (b - a));
            out[i] = std::max (0.0f, e[i] - mean);
        }
        (void) acc; e.swap (out);
    };
    detrend (env); detrend (envLow);

    // ---- autocorrelation of the envelope
    const int M = (int) env.size();
    const int maxLag = (int) (fr * 2.0) + 4;                // up to 2 s (30 BPM beat)
    std::vector<double> acf ((size_t) maxLag + 1, 0.0);
    for (int lag = 1; lag <= maxLag; ++lag)
    {
        double s = 0;
        for (int i = 0; i + lag < M; ++i) s += (double) env[(size_t) i] * env[(size_t) (i + lag)];
        acf[(size_t) lag] = s / (double) (M - lag);
    }
    auto acfAt = [&] (double lag) { if (lag < 1 || lag >= maxLag) return 0.0; const int i = (int) lag; const double f = lag - i; return acf[(size_t) i] * (1 - f) + acf[(size_t) i + 1] * f; };

    // ---- tempo candidates from the comb-filtered autocorrelation
    std::vector<double> bpms, scores;
    double sumScore = 0;
    for (double bpm = 60.0; bpm <= 200.0; bpm += 0.1)
    {
        const double lag = 60.0 * fr / bpm;
        const double s = acfAt (lag) + 0.7 * acfAt (2 * lag) + 0.5 * acfAt (3 * lag) + 0.4 * acfAt (4 * lag);
        bpms.push_back (bpm); scores.push_back (s); sumScore += s;
    }
    std::vector<std::pair<double, double>> peaks;            // (score, bpm) local maxima
    for (size_t i = 1; i + 1 < scores.size(); ++i) if (scores[i] > scores[i - 1] && scores[i] >= scores[i + 1] && scores[i] > 0) peaks.push_back ({ scores[i], bpms[i] });
    std::sort (peaks.begin(), peaks.end(), [] (auto& a, auto& b) { return a.first > b.first; });
    std::vector<double> cands;
    auto addCand = [&] (double b) { if (b < 60.0 || b > 200.0) return; for (double c : cands) if (std::abs (c / b - 1.0) < 0.03) return; cands.push_back (b); };
    for (size_t i = 0; i < peaks.size() && cands.size() < 6; ++i) addCand (peaks[i].second);
    if (cands.empty()) return res;
    for (size_t i = 0, n0 = cands.size(); i < n0; ++i) { addCand (cands[i] * 2.0); addCand (cands[i] * 0.5); }
    res.confidence = peaks.front().first / (sumScore / (double) scores.size());

    // kick-weighted selection envelope: the low band separates the beat from off-beat hats and from double-time candidates
    std::vector<float> envSel (env.size());
    for (size_t i = 0; i < env.size(); ++i) envSel[i] = envLow[i] + 0.06f * env[i];

    // ---- choose the candidate whose beat comb sits on the strongest onsets (mean envelope value at the beat positions), with a soft tempo prior
    auto combMean = [&] (double bpm, double& bestPhase)
    {
        const double P = 60.0 * fr / bpm; double best = -1; bestPhase = 0;
        for (double ph = 0; ph < P; ph += 1.0)
        { double s = 0; int k = 0; for (double pos = ph; pos < M - 1; pos += P, ++k) s += interp (envSel, pos); s /= std::max (1, k); if (s > best) { best = s; bestPhase = ph; } }
        return best;
    };
    double bestBpm = cands[0], bestObj = -1;
    for (double c : cands)
    {
        if (shouldExit && shouldExit()) return res;
        double top = -1, ph = 0, bph = 0;
        for (double bpm = c - 0.8; bpm <= c + 0.8; bpm += 0.1) { const double v = combMean (bpm, ph); if (v > top) { top = v; bph = ph; } }
        if (std::getenv ("CHOOM_DEBUG_BPM")) { const double P = 60.0 * fr / c; double s2 = 0; int k2 = 0; for (double pos = bph + P * 0.5; pos < M - 1; pos += P, ++k2) s2 += interp (envSel, pos); std::printf ("   [bpm dbg]   c=%.1f on=%.3f midpoint=%.3f\n", c, top, s2 / std::max (1, k2)); }
        const double oct = std::log2 (c / 125.0);
        const double obj = top * std::sqrt (c / 125.0) * std::exp (-0.5 * oct * oct / (1.5 * 1.5));   // sqrt(#beats) rewards explaining more onsets per second
        if (std::getenv ("CHOOM_DEBUG_BPM")) std::printf ("   [bpm dbg] candidate %.1f comb=%.4f obj=%.4f\n", c, top, obj);
        if (obj > bestObj) { bestObj = obj; bestBpm = c; }
    }

    // octave folding into the DJ working range (75..175 BPM): 60 -> 120, 180 -> 90. This is the standard way to resolve the half/double-time ambiguity.
    while (bestBpm < 75.0)   bestBpm *= 2.0;
    while (bestBpm >= 175.0) bestBpm *= 0.5;

    // ---- fine (bpm, phase) fit against the envelope
    double fitBpm = bestBpm, fitPhase = 0, fitScore = -1;
    for (double bpm = bestBpm - 1.0; bpm <= bestBpm + 1.0; bpm += 0.02)
    {
        const double P = 60.0 * fr / bpm;
        for (double ph = 0; ph < P; ph += 0.5)
        {
            double s = 0; int k = 0;
            for (double pos = ph; pos < M - 1; pos += P, ++k) s += interp (envSel, pos);
            s /= std::max (1, k);
            if (s > fitScore) { fitScore = s; fitBpm = bpm; fitPhase = ph; }
        }
    }
    {   // parabolic refinement of phase
        const double P = 60.0 * fr / fitBpm;
        auto sc = [&] (double ph) { double s = 0; int k = 0; for (double pos = ph; pos < M - 1; pos += P, ++k) s += interp (envSel, pos); return s / std::max (1, k); };
        const double a = sc (fitPhase - 0.5), b = sc (fitPhase), c = sc (fitPhase + 0.5);
        const double den = a - 2 * b + c;
        if (std::abs (den) > 1e-12) fitPhase += 0.5 * 0.5 * (a - c) / den;
    }
    double bpm = fitBpm;
    if (std::abs (bpm - std::round (bpm)) < 0.05) bpm = std::round (bpm);
    const double period = 60.0 / bpm;                               // seconds
    // envelope frame time -> seconds (window starts at t*hop; onset first visible roughly when it enters the window end)
    double first = fitPhase / fr;
    const double firstSpectral = first;

    // ---- time-domain refinement: align predicted beats to waveform attacks (~1 ms resolution)
    {
        const int step = std::max (1, (int) (sr / 1000.0));
        const double fs1 = sr / step;                                     // true rate of the refinement envelope
        const int m = (int) (n / step);
        std::vector<float> e1 ((size_t) m, 0.0f);
        float lp = 0; const float a = 1.0f - std::exp (-1.0f / (0.002f * (float) fs1));    // 2 ms smoothing
        for (int i = 0; i < m; ++i)
        {
            float mx = 0; for (int k = 0; k < step; ++k) { const size_t j = (size_t) i * (size_t) step + (size_t) k; mx = std::max (mx, std::abs (0.5f * (L[j] + R[j]))); }
            lp += a * (mx - lp); e1[(size_t) i] = lp;
        }
        const int lag3 = std::max (1, (int) std::lround (0.003 * fs1)), halfWin = (int) std::lround (0.045 * fs1);
        std::vector<float> on ((size_t) m, 0.0f);
        for (int i = lag3; i < m; ++i) on[(size_t) i] = std::max (0.0f, e1[(size_t) i] - e1[(size_t) i - (size_t) lag3]);
        std::vector<double> offs;
        for (int b = 0; ; ++b)
        {
            const double tb = first + b * period;
            const int c = (int) std::lround (tb * fs1);
            if (c + halfWin + 2 >= m) break;
            if (c < halfWin + 2) continue;
            float best = 0; int bi = c;
            for (int i = c - halfWin; i <= c + halfWin; ++i) if (on[(size_t) i] > best) { best = on[(size_t) i]; bi = i; }
            if (best > 0.02f) offs.push_back ((bi - c) / fs1);
            if (offs.size() > 400) break;
        }
        if (offs.size() >= 8) { std::nth_element (offs.begin(), offs.begin() + (long) offs.size() / 2, offs.end()); first += offs[offs.size() / 2]; }
    }
    if (std::getenv ("CHOOM_DEBUG_BPM")) std::printf ("   [bpm dbg] first(spectral)=%.4f  after time-domain=%.4f\n", firstSpectral, first);
    first = std::fmod (first, period); if (first < 0) first += period;

    // ---- downbeat: low-frequency energy (kick weight) just after each beat, averaged per position in a 4-beat cycle
    {
        std::vector<float> lo ((size_t) n);
        float a1 = 0, a2 = 0; const float k = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 150.0f / (float) sr);
        for (juce::int64 i = 0; i < n; ++i) { const float m = 0.5f * (L[i] + R[i]); a1 += k * (m - a1); a2 += k * (a1 - a2); lo[(size_t) i] = a2; }
        double acc[4] = { 0, 0, 0, 0 }; int cnt[4] = { 0, 0, 0, 0 };
        const juce::int64 win = (juce::int64) (0.12 * sr);
        for (int bI = 0; ; ++bI)
        {
            const juce::int64 s0 = (juce::int64) ((first + bI * period) * sr);
            if (s0 + win >= n) break;
            double e = 0; for (juce::int64 i = s0; i < s0 + win; ++i) e += (double) lo[(size_t) i] * lo[(size_t) i];
            acc[bI & 3] += e; ++cnt[bI & 3];
        }
        int bestPhase = 0; double bestAcc = -1;
        for (int i = 0; i < 4; ++i) { const double v = cnt[i] ? acc[i] / cnt[i] : 0; if (v > bestAcc) { bestAcc = v; bestPhase = i; } }
        res.gridOffsetSec = std::fmod (first + bestPhase * period, 4.0 * period);
        if (std::getenv ("CHOOM_DEBUG_BPM")) std::printf ("   [bpm dbg] bpm=%.3f first(after time-domain)=%.4f downbeatPhase=%d accents=%.3g %.3g %.3g %.3g\n", bpm, first, bestPhase, acc[0] / std::max (1, cnt[0]), acc[1] / std::max (1, cnt[1]), acc[2] / std::max (1, cnt[2]), acc[3] / std::max (1, cnt[3]));
    }
    res.bpm = bpm;
    res.valid = true;
    return res;
}

// ---------------------------------------------------------------------------------------------- key
int KeyAnalyzer::analyse (const float* L, const float* R, juce::int64 n, double sr)
{
    const double maxSec = 120.0;
    n = std::min (n, (juce::int64) (sr * maxSec));
    if (n < (juce::int64) (sr * 6)) return -1;
    const int dec = std::max (1, (int) std::lround (sr / 11025.0));
    const double sr2 = sr / dec;
    std::vector<float> x ((size_t) (n / dec));
    for (size_t i = 0; i < x.size(); ++i) { float s = 0; for (int k = 0; k < dec; ++k) s += L[i * (size_t) dec + (size_t) k] + R[i * (size_t) dec + (size_t) k]; x[i] = s / (2.0f * dec); }
    const int order = 12, N = 1 << order, hop = N / 2;
    juce::dsp::FFT fft (order);
    std::vector<float> win ((size_t) N), data ((size_t) N * 2);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * i / (N - 1));
    double chroma[12] = {};
    for (size_t pos = 0; pos + (size_t) N <= x.size(); pos += (size_t) hop)
    {
        std::fill (data.begin(), data.end(), 0.0f);
        for (int i = 0; i < N; ++i) data[(size_t) i] = x[pos + (size_t) i] * win[(size_t) i];
        fft.performRealOnlyForwardTransform (data.data(), true);
        for (int k = 1; k < N / 2; ++k)
        {
            const double f = k * sr2 / N;
            if (f < 55.0 || f > 1800.0) continue;
            const double midi = 69.0 + 12.0 * std::log2 (f / 440.0);
            const int pc = ((int) std::lround (midi) % 12 + 12) % 12;
            const double mag = std::hypot (data[(size_t) 2 * k], data[(size_t) 2 * k + 1]);
            chroma[pc] += std::sqrt (mag);
        }
    }
    static const double major[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double minor[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    auto corr = [&] (const double* prof, int rot)
    {
        double mc = 0, mp = 0; for (int i = 0; i < 12; ++i) { mc += chroma[i]; mp += prof[i]; } mc /= 12; mp /= 12;
        double num = 0, dc = 0, dp = 0;
        for (int i = 0; i < 12; ++i) { const double c = chroma[(i + rot) % 12] - mc, p = prof[i] - mp; num += c * p; dc += c * c; dp += p * p; }
        return num / std::sqrt (dc * dp + 1e-12);
    };
    double best = -2; int key = -1;
    for (int r = 0; r < 12; ++r)
    {
        const double a = corr (major, r), b = corr (minor, r);
        if (a > best) { best = a; key = r; }
        if (b > best) { best = b; key = 12 + r; }
    }
    return best > 0.2 ? key : -1;
}

juce::String KeyAnalyzer::name (int key)
{
    static const char* n[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    if (key < 0) return "-";
    return juce::String (n[key % 12]) + (key >= 12 ? "m" : "");
}
juce::String KeyAnalyzer::camelot (int key)
{
    if (key < 0) return "-";
    const int pc = key % 12;
    const int relMajor = key >= 12 ? (pc + 3) % 12 : pc;
    const int fifths = (relMajor * 7) % 12;
    const int num = ((fifths + 7) % 12) + 1;
    return juce::String (num) + (key >= 12 ? "A" : "B");
}

bool BpmAnalyzer::analyseTrack (const TrackData& track, juce::AudioFormatManager& formats, Analysis& result,
                                std::function<bool()> shouldExit)
{
    try
    {
    result = {};
    if (shouldExit && shouldExit()) return false;

    if (track.audio.getNumSamples() > 0)
    {
        const auto bpm = analyse (track.audio.getReadPointer (0), track.audio.getReadPointer (1),
                                  track.numFrames, track.sampleRate, shouldExit);
        if (shouldExit && shouldExit()) return false;
        result.valid = bpm.valid;
        result.bpm = bpm.bpm;
        result.gridOffsetSec = bpm.gridOffsetSec;
        result.confidence = bpm.confidence;
        result.key = KeyAnalyzer::analyse (track.audio.getReadPointer (0), track.audio.getReadPointer (1),
                                           track.numFrames, track.sampleRate);
        return result.valid || result.key >= 0;
    }

    // Paged tracks deliberately have no resident PCM. Reopen the exact decoded backing
    // file (which may be an FFmpeg recovery WAV) and analyse a bounded 240-second window.
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (track.decodedAudioFile()));
    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->numChannels < 1) return false;
    const auto frames = std::min<juce::int64> (track.numFrames,
        (juce::int64) std::ceil (reader->sampleRate * 240.0));
    if (frames <= 0 || frames > std::numeric_limits<int>::max()) return false;

    const auto scratchBytes = DecodeBudget::safeBytes ((std::uint64_t) frames, 2, sizeof (float),
                                                        65536ull * 2ull * sizeof (float));
    auto scratch = TrackData::budget().acquire (scratchBytes, shouldExit, std::chrono::milliseconds (60000));
    if (scratch.status != DecodeBudget::Status::Granted) return false;

    juce::AudioBuffer<float> window (2, (int) frames);
    juce::AudioBuffer<float> chunk (2, 65536);
    for (juce::int64 pos = 0; pos < frames; pos += 65536)
    {
        if (shouldExit && shouldExit()) return false;
        const int count = (int) std::min<juce::int64> (65536, frames - pos);
        chunk.clear();
        if (! reader->read (&chunk, 0, count, pos, true, reader->numChannels > 1)) return false;
        if (reader->numChannels == 1) chunk.copyFrom (1, 0, chunk, 0, 0, count);
        window.copyFrom (0, (int) pos, chunk, 0, 0, count);
        window.copyFrom (1, (int) pos, chunk, 1, 0, count);
    }

    const auto bpm = analyse (window.getReadPointer (0), window.getReadPointer (1), frames,
                              reader->sampleRate, shouldExit);
    if (shouldExit && shouldExit()) return false;
    result.valid = bpm.valid;
    result.bpm = bpm.bpm;
    result.gridOffsetSec = bpm.gridOffsetSec;
    result.confidence = bpm.confidence;
    result.key = KeyAnalyzer::analyse (window.getReadPointer (0), window.getReadPointer (1),
                                       frames, reader->sampleRate);
    return result.valid || result.key >= 0;
}

    catch (const std::bad_alloc&)
    {
        result = {};
        return false;
    }
}

}
