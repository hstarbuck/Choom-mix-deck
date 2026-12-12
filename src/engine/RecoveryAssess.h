#pragma once
// Pure policy: classify a decode as Complete / Partial / Failed by comparing decoded frames against an
// expected frame count obtained independently of the decoder output.  Standard C++17 only.
#include <cstdint>
#include <string>

namespace choom
{
enum class RecoveryState { Complete, Partial, Failed };

struct RecoveryAssessment
{
    RecoveryState state = RecoveryState::Failed;
    std::int64_t expectedFrames = 0, decodedFrames = 0, missingFrames = 0, toleranceFrames = 0;
    double sampleRate = 0, decodedSeconds = 0, missingSeconds = 0;
    std::string reason;
};

/** Tolerance covers MP3 encoder delay + decoder delay (~1105 frames), end padding (<1 MP3 frame = 1152) and rounding:
    4 MP3 frames (4608 sample frames) plus 0.01 % of the expected length (~0.14 s on a 23 min track) for VBR/estimate error. */
inline std::int64_t recoveryTolerance (std::int64_t expectedFrames) { return 4608 + expectedFrames / 10000; }

inline RecoveryAssessment assessRecovery (std::int64_t expectedFrames, std::int64_t decodedFrames, double sampleRate)
{
    RecoveryAssessment a; a.expectedFrames = expectedFrames; a.decodedFrames = decodedFrames; a.sampleRate = sampleRate;
    a.decodedSeconds = sampleRate > 0 ? (double) decodedFrames / sampleRate : 0;
    if (expectedFrames <= 0 || sampleRate <= 0) { a.state = RecoveryState::Failed; a.reason = "no independent expected length"; return a; }
    if (decodedFrames <= 0) { a.state = RecoveryState::Failed; a.reason = "no audio decoded"; return a; }
    a.toleranceFrames = recoveryTolerance (expectedFrames);
    const std::int64_t diff = expectedFrames - decodedFrames;
    if (diff > a.toleranceFrames) { a.state = RecoveryState::Partial; a.missingFrames = diff; a.missingSeconds = (double) diff / sampleRate; a.reason = "decoded output materially shorter than expected"; return a; }
    if (-diff > a.toleranceFrames) { a.state = RecoveryState::Failed; a.reason = "decoded output materially longer than expected (inconsistent length source)"; return a; }
    a.state = RecoveryState::Complete; a.reason = "within tolerance";
    return a;
}
}
