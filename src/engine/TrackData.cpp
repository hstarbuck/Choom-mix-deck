#include "TrackData.h"
#include "PagedAudioSource.h"
#include <limits>
#include <set>
#include <thread>

namespace choom
{
void TrackData::buildPeaks()
{
    // AudioBuffer's sample count is int-sized, but do the peak-count and block
    // arithmetic in 64 bits so the final partial block cannot overflow.
    const juce::int64 n = numFrames;
    if (n <= 0 || n > std::numeric_limits<int>::max() || audio.getNumChannels() < 2)
    {
        peaks.clear(); peakPyramid.clear();
        peaksFailed.store (n > 0, std::memory_order_relaxed);
        peaksReady.store (true, std::memory_order_release);
        return;
    }
    const juce::int64 nb64 = (n + kPeakStride - 1) / kPeakStride;
    peaks.assign ((size_t) nb64, WavePeak());
    const float* l = audio.getReadPointer (0);
    const float* r = audio.getReadPointer (1);
    // two one-pole low-passes split the signal into three bands for colouring
    const float a200  = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 200.0f  / (float) sampleRate);
    const float a2000 = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 2000.0f / (float) sampleRate);
    float lp1 = 0, lp2 = 0;
    for (juce::int64 b = 0; b < nb64; ++b)
    {
        float mn = 1e9f, mx = -1e9f, el = 0, em = 0, eh = 0;
        const juce::int64 s0 = b * kPeakStride;
        const juce::int64 s1 = std::min (n, s0 + kPeakStride);
        for (juce::int64 i = s0; i < s1; ++i)
        {
            const float m = 0.5f * (l[(int) i] + r[(int) i]);
            mn = std::min (mn, std::min (l[(int) i], r[(int) i]));
            mx = std::max (mx, std::max (l[(int) i], r[(int) i]));
            lp1 += a200 * (m - lp1);
            lp2 += a2000 * (m - lp2);
            const float lo = lp1, mid = lp2 - lp1, hi = m - lp2;
            el += lo * lo; em += mid * mid; eh += hi * hi;
        }
        const float inv = 1.0f / (float) std::max<juce::int64> (1, s1 - s0);
        auto q = [] (float e) { return (uint8_t) clampv (std::sqrt (e) * 640.0f, 0.0f, 255.0f); };
        peaks[(size_t) b] = { mn, mx, q (el * inv), q (em * inv), q (eh * inv) };
    }
    buildPeakPyramid();
    peaksFailed.store (false, std::memory_order_relaxed);
    peaksReady.store (true, std::memory_order_release);
}

void TrackData::buildPeakPyramid()
{
    peakPyramid.clear();
    if (peaks.size() < 2) return;
    const std::vector<WavePeak>* previous = &peaks;
    while (previous->size() > 1)
    {
        std::vector<WavePeak> next;
        next.reserve ((previous->size() + 1) / 2);
        for (size_t i = 0; i < previous->size(); i += 2)
        {
            const auto& a = (*previous)[i];
            if (i + 1 < previous->size())
            {
                const auto& b = (*previous)[i + 1];
                next.push_back ({ std::min (a.mn, b.mn), std::max (a.mx, b.mx),
                                  std::max (a.low, b.low), std::max (a.mid, b.mid), std::max (a.high, b.high) });
            }
            else next.push_back (a);
        }
        peakPyramid.push_back (std::move (next));
        previous = &peakPyramid.back();
    }
}

const std::vector<WavePeak>& TrackData::peakLevelForFramesPerPixel (double framesPerPixel) const noexcept
{
    const std::vector<WavePeak>* selected = &peaks;
    double stride = (double) kPeakStride;
    for (const auto& level : peakPyramid)
    {
        if (stride * 2.0 > std::max ((double) kPeakStride, framesPerPixel)) break;
        selected = &level;
        stride *= 2.0;
    }
    return *selected;
}

juce::int64 TrackData::peakStrideForFramesPerPixel (double framesPerPixel) const noexcept
{
    juce::int64 stride = kPeakStride;
    for (size_t i = 0; i < peakPyramid.size() && stride <= std::numeric_limits<juce::int64>::max() / 2; ++i)
    {
        if ((double) stride * 2.0 > std::max ((double) kPeakStride, framesPerPixel)) break;
        stride *= 2;
    }
    return stride;
}


bool TrackData::buildPeaksFromReader (juce::AudioFormatReader& reader, const std::function<bool()>& shouldAbort, juce::int64* failedAt)
{
    const juce::int64 n = numFrames;
    if (failedAt != nullptr) *failedAt = -1;
    if (n <= 0 || reader.numChannels < 1 || sampleRate <= 0.0) { peaks.clear(); return false; }

    const juce::int64 blocks = n / kPeakStride + (n % kPeakStride != 0 ? 1 : 0);
    if ((std::uint64_t) blocks > (std::uint64_t) std::numeric_limits<size_t>::max()) return false;
    peaks.assign ((size_t) blocks, WavePeak());

    constexpr int chunk = 65536; // divisible by kPeakStride, so peak blocks align between reads
    juce::AudioBuffer<float> tmp (2, chunk);
    const float a200 = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 200.0f / (float) sampleRate);
    const float a2000 = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 2000.0f / (float) sampleRate);
    float lp1 = 0.0f, lp2 = 0.0f, el = 0.0f, em = 0.0f, eh = 0.0f;
    juce::int64 blockCount = 0;

    auto quantise = [] (float energy, juce::int64 count)
    {
        return (uint8_t) clampv (std::sqrt (energy / (float) std::max<juce::int64> (1, count)) * 640.0f, 0.0f, 255.0f);
    };

    for (juce::int64 pos = 0; pos < n; pos += chunk)
    {
        if (shouldAbort && shouldAbort()) return false;
        const int count = (int) std::min<juce::int64> (chunk, n - pos);
        tmp.clear();
        if (! reader.read (&tmp, 0, count, pos, true, reader.numChannels > 1))
        {
            if (failedAt != nullptr) *failedAt = pos;
            return false;
        }
        if (reader.numChannels == 1) tmp.copyFrom (1, 0, tmp, 0, 0, count);

        for (int i = 0; i < count; ++i)
        {
            const juce::int64 frame = pos + i;
            auto& peak = peaks[(size_t) (frame / kPeakStride)];
            if (frame % kPeakStride == 0)
            {
                peak.mn = 1.0e9f; peak.mx = -1.0e9f;
                el = em = eh = 0.0f; blockCount = 0;
            }

            const float left = tmp.getSample (0, i), right = tmp.getSample (1, i);
            const float mono = 0.5f * (left + right);
            lp1 += a200 * (mono - lp1);
            lp2 += a2000 * (mono - lp2);
            const float low = lp1, mid = lp2 - lp1, high = mono - lp2;
            peak.mn = std::min (peak.mn, std::min (left, right));
            peak.mx = std::max (peak.mx, std::max (left, right));
            el += low * low; em += mid * mid; eh += high * high;
            ++blockCount;

            if (frame % kPeakStride == kPeakStride - 1 || frame == n - 1)
            {
                peak.low = quantise (el, blockCount);
                peak.mid = quantise (em, blockCount);
                peak.high = quantise (eh, blockCount);
            }
        }
    }
    buildPeakPyramid();
    return true;
}

// ---------------------------------------------------------------- ID3v2 (title / artist / album / artwork)
static juce::String id3Text (const uint8_t* d, size_t n)
{
    if (n < 1) return {};
    const int enc = d[0]; d++; n--;
    if (enc == 0) { juce::String r; for (size_t i = 0; i < n; ++i) { if (d[i] == 0) break; r += juce::String::charToString ((juce::juce_wchar) d[i]); } return r.trim(); }
    if (enc == 3) return juce::String::fromUTF8 ((const char*) d, (int) n).trim();
    bool be = (enc == 2);
    if (n >= 2 && enc == 1) { if (d[0] == 0xFE && d[1] == 0xFF) be = true; if ((d[0] == 0xFF && d[1] == 0xFE) || (d[0] == 0xFE && d[1] == 0xFF)) { d += 2; n -= 2; } }
    juce::String s;
    for (size_t i = 0; i + 1 < n; i += 2)
    {
        const juce::juce_wchar c = be ? (juce::juce_wchar) ((d[i] << 8) | d[i + 1]) : (juce::juce_wchar) ((d[i + 1] << 8) | d[i]);
        if (c == 0) break;
        s += juce::String::charToString (c);
    }
    return s.trim();
}

static void parseId3 (const juce::File& f, TrackTags& t)
{
    juce::FileInputStream in (f);
    if (! in.openedOk()) return;
    uint8_t h[10];
    if (in.read (h, 10) != 10 || h[0] != 'I' || h[1] != 'D' || h[2] != '3') return;
    const int ver = h[3];
    if (ver < 3 || ver > 4) return;
    const size_t size = ((size_t) (h[6] & 0x7f) << 21) | ((size_t) (h[7] & 0x7f) << 14) | ((size_t) (h[8] & 0x7f) << 7) | (h[9] & 0x7f);
    if (size == 0 || size > 32u * 1024u * 1024u) return;
    std::vector<uint8_t> buf (size);
    if ((size_t) in.read (buf.data(), (int) size) != size) return;
    size_t p = 0;
    while (p + 10 <= size)
    {
        const char* id = (const char*) &buf[p];
        if (id[0] == 0) break;
        size_t fs = ver == 4 ? (((size_t) (buf[p + 4] & 0x7f) << 21) | ((size_t) (buf[p + 5] & 0x7f) << 14) | ((size_t) (buf[p + 6] & 0x7f) << 7) | (buf[p + 7] & 0x7f))
                             : (((size_t) buf[p + 4] << 24) | ((size_t) buf[p + 5] << 16) | ((size_t) buf[p + 6] << 8) | buf[p + 7]);
        p += 10;
        if (fs == 0 || p + fs > size) break;
        const juce::String fid (id, 4);
        if (fid == "TIT2") t.title = id3Text (&buf[p], fs);
        else if (fid == "TPE1") t.artist = id3Text (&buf[p], fs);
        else if (fid == "TALB") t.album = id3Text (&buf[p], fs);
        else if (fid == "APIC" && fs > 16 && ! t.artwork.isValid())
        {
            size_t q = p; const int enc = buf[q++];
            while (q < p + fs && buf[q] != 0) ++q;     // mime
            ++q; ++q;                                   // terminator, picture type
            if (enc == 0 || enc == 3) { while (q < p + fs && buf[q] != 0) ++q; ++q; }
            else { while (q + 1 < p + fs && ! (buf[q] == 0 && buf[q + 1] == 0)) q += 2; q += 2; }
            if (q < p + fs) t.artwork = juce::ImageFileFormat::loadFrom (&buf[q], p + fs - q);
        }
        p += fs;
    }
}

TrackTags TrackData::readTags (const juce::File& f, juce::AudioFormatManager& fm)
{
    TrackTags t;
    parseId3 (f, t);
    if (t.title.isEmpty() || t.artist.isEmpty())
    {
        if (std::unique_ptr<juce::AudioFormatReader> r { fm.createReaderFor (f) })
        {
            auto get = [&] (const char* k) { for (auto* key : { k }) { auto v = r->metadataValues.getValue (key, ""); if (v.isNotEmpty()) return v; }
                                             return r->metadataValues.getValue (juce::String (k).toUpperCase(), ""); };
            if (t.title.isEmpty())  t.title  = get ("title");
            if (t.artist.isEmpty()) t.artist = get ("artist");
            if (t.album.isEmpty())  t.album  = get ("album");
        }
    }
    if (t.title.isEmpty()) t.title = f.getFileNameWithoutExtension();
    return t;
}

// ---------------------------------------------------------------- decode memory budget
bool TrackData::shouldUsePagedSource (juce::int64 frameCount, bool force) noexcept
{
    if (force) return true;
    if (frameCount <= 0) return false;
    if (frameCount > std::numeric_limits<int>::max()) return true;
    const auto decodedBytes = DecodeBudget::safeBytes ((std::uint64_t) frameCount, 2, sizeof (float));
    return decodedBytes > kResidentDecodedLimitBytes;
}

DecodeBudget& TrackData::budget()
{
    static DecodeBudget& b = [] () -> DecodeBudget&
    {
        auto& inst = DecodeBudget::instance();
        const juce::int64 physicalMb = juce::SystemStats::getMemorySizeInMegabytes();
        const juce::uint64 defaultMb = physicalMb > 0
            ? std::min<juce::uint64> (kMaxBudgetBytes / 1000000ull, std::max<juce::uint64> (256ull, (juce::uint64) physicalMb / 4ull))
            : 1500ull; // conservative fallback when the OS cannot report physical RAM
        inst.setBudget (defaultMb * 1000000ull);
        const juce::int64 overrideMb = juce::SystemStats::getEnvironmentVariable ("CHOOM_DECODE_BUDGET_MB", {}).getLargeIntValue();
        if (overrideMb >= 256) inst.setBudget ((juce::uint64) overrideMb * 1000000ull);
        return inst;
    }();
    return b;
}

static const char* outcomeName (DecodeOutcome o)
{
    switch (o)
    {
        case DecodeOutcome::Complete:           return "Complete";
        case DecodeOutcome::CompleteUnverified: return "CompleteUnverified";
        case DecodeOutcome::Partial:            return "Partial";
        case DecodeOutcome::Failed:             return "Failed";
        case DecodeOutcome::Cancelled:          return "Cancelled";
        case DecodeOutcome::BudgetTooLarge:     return "BudgetTooLarge";
        case DecodeOutcome::BudgetTimeout:      return "BudgetTimeout";
    }
    return "?";
}

juce::String DecodeReport::toString() const
{
    juce::String s;
    s << "[decode] outcome=" << outcomeName (outcome) << " backend=" << backend << " file=" << file << " bytes=" << fileBytes
      << " format=" << formatName << " sr=" << sampleRate << " ch=" << channels << " readerFrames=" << readerFrames << " recoveredFrames=" << recoveredFrames << " primedFrames=" << primedFrames
      << " expectedVerified=" << (expectedVerified ? "yes" : "no");
    if (scanRan) s << " scan{usable=" << (scanUsable ? "yes" : "no") << " expectedFrames=" << scanExpectedFrames << " frames=" << scanAudioFrames << " headerFrames=" << scanHeaderFrames
                   << " resyncs=" << scanResyncs << " junkBytes=" << scanJunkBytes << " truncatedFinal=" << (scanTruncatedFinal ? "yes" : "no") << " sr=" << scanSampleRate << "}";
    if (failedRequestStart >= 0) s << " failedRequest{start=" << failedRequestStart << " frames=" << failedRequestFrames << " (request start, not exact failure point)}";
    if (probeBlocksTried > 0) s << " probe{tried=" << probeBlocksTried << " failed=" << probeBlocksFailed << " firstFailedBlockStart=" << probeFirstFailedBlock << "}";
    if (budgetRequested > 0) s << " budget{requested=" << (juce::int64) budgetRequested << " inUse=" << (juce::int64) budgetInUse << " limit=" << (juce::int64) budgetLimit << "}";
    if (missingSeconds > 0) s << " missingSeconds=" << juce::String (missingSeconds, 2);
    return s;
}

namespace
{
constexpr int kProbeBlock = 1152;       // one MPEG-1 Layer III frame
constexpr int kProbeMaxBlocks = 64;     // bounds the probe (a 65,536-frame request is 57 blocks)

juce::String secs (juce::int64 frames, double sr) { return juce::String (sr > 0 ? (double) frames / sr : 0.0, 1) + " s"; }
juce::String mb (juce::uint64 bytes) { return juce::String ((double) bytes / 1.0e6, 0) + " MB"; }

void storeBlock (juce::AudioBuffer<float>& dst, juce::AudioBuffer<float>& tmp, unsigned int sourceChannels, juce::int64 pos, int n)
{
    if (sourceChannels == 1) tmp.copyFrom (1, 0, tmp, 0, 0, n);     // mono source: duplicate into the right channel
    dst.copyFrom (0, (int) pos, tmp, 0, 0, n);
    dst.copyFrom (1, (int) pos, tmp, 1, 0, n);
}

/** DIAGNOSTIC ONLY.  Re-reads a failed request in 1152-frame blocks with a SEPARATE reader, so the original reader's state
    and the decode result are untouched.  Bounded (kProbeMaxBlocks reads) and cancellable.  Its findings go into the
    report; a failed decode is never turned into a success because some blocks are readable. */
void probeFailedRegion (juce::AudioFormatManager& fm, const juce::File& f, juce::int64 start, int frames,
                        const std::function<bool()>& shouldAbort, DecodeReport& rep)
{
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) return;
    juce::AudioBuffer<float> tmp (2, kProbeBlock);
    int off = 0;
    for (int i = 0; off < frames && i < kProbeMaxBlocks; ++i, off += kProbeBlock)
    {
        if (shouldAbort && shouldAbort()) return;
        const int n = std::min (kProbeBlock, frames - off);
        tmp.clear();
        const bool ok = r->read (&tmp, 0, n, start + off, true, r->numChannels > 1);
        ++rep.probeBlocksTried;
        if (! ok) { ++rep.probeBlocksFailed; if (rep.probeFirstFailedBlock < 0) rep.probeFirstFailedBlock = start + off; }
    }
}
}


namespace
{
// Shared ownership ties the temporary WAV lifetime to TrackData. The custom deleter runs only
// after the paged reader and all waveform/analysis jobs release their TrackData references.
std::shared_ptr<juce::File> makeTemporaryBackingFile()
{
    return std::shared_ptr<juce::File> (
        new juce::File (juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getNonexistentChildFile ("choom_mp3_fallback", ".wav", false)),
        [] (juce::File* file)
        {
            if (file == nullptr) return;
            if (file->existsAsFile() && ! file->deleteFile())
                juce::Logger::writeToLog ("[decode] failed to remove temporary FFmpeg WAV: " + file->getFullPathName());
            delete file;
        });
}

std::shared_ptr<TrackData> decodeMp3Fallback (const juce::File& source, juce::AudioFormatManager& fm,
                                               double preferredRate, juce::String& error,
                                               const std::function<bool()>& shouldAbort, const DecodeOptions& opts)
{
    static juce::CriticalSection fallbackLock;
    // A cancelled/replaced load must not block behind another long-running fallback decode.
    while (! fallbackLock.tryEnter())
    {
        if (shouldAbort && shouldAbort()) { error = "Cancelled while waiting for FFmpeg"; return nullptr; }
        juce::Thread::sleep (10);
    }
    struct FallbackUnlock
    {
        juce::CriticalSection& lock;
        ~FallbackUnlock() { lock.exit(); }
    } unlock { fallbackLock };
    if (shouldAbort && shouldAbort()) { error = "Cancelled"; return nullptr; }
    auto appDir = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
   #if JUCE_WINDOWS
    auto bundled = appDir.getChildFile ("ffmpeg.exe");
   #else
    auto bundled = appDir.getChildFile ("ffmpeg");
   #endif
    const juce::String executable = opts.ffmpegExecutableForTesting.isNotEmpty() ? opts.ffmpegExecutableForTesting
                                      : (bundled.existsAsFile() ? bundled.getFullPathName() : juce::String ("ffmpeg"));

    // Failure classes are kept apart: process creation, executable launch, FFmpeg decode, missing output, WAV re-entry.
    // A package-manager shim, a moved install or a missing DLL fails this launch check before the MP3 is ever opened.
    // Only success is cached (guarded by fallbackLock), so repairing the install does not need an application restart.
    static std::set<juce::String> launchVerified;
    if (launchVerified.count (executable) == 0)
    {
        juce::StringArray probeArgs; probeArgs.add (executable);
        for (const auto& a : opts.ffmpegArgumentsPrefixForTesting) probeArgs.add (a);
        probeArgs.add ("-hide_banner"); probeArgs.add ("-version");
        juce::ChildProcess probe;
        if (! probe.start (probeArgs, juce::ChildProcess::wantStdErr | juce::ChildProcess::wantStdOut))
        { error = "FFmpeg process could not be created: " + executable + ". Place a genuine ffmpeg.exe beside CHOOM MIX DECK."; return nullptr; }
        bool probeDone = false;
        for (int wait = 0; wait < 100; ++wait)
        {
            if (shouldAbort && shouldAbort())
            {
                probe.kill(); probe.waitForProcessToFinish (2000);
                error = "Cancelled while checking FFmpeg";
                return nullptr;
            }
            if (probe.waitForProcessToFinish (100)) { probeDone = true; break; }
        }
        if (! probeDone)
        {
            probe.kill(); probe.waitForProcessToFinish (2000);
            error = "FFmpeg was started but did not answer '-version' within 10 s: " + executable;
            return nullptr;
        }
        const auto probeText = probe.readAllProcessOutput();
        const auto probeExit = juce::String ((juce::int64) probe.getExitCode());
        if (probe.getExitCode() != 0 || ! probeText.containsIgnoreCase ("ffmpeg version"))
        {
            error = "FFmpeg executable could not be launched correctly: " + executable + " (exit code " + probeExit + "). Output: "
                  + probeText.substring (0, 300).replace ("\r", " ").replace ("\n", " ");
            return nullptr;
        }
        launchVerified.insert (executable);
    }

    auto output = makeTemporaryBackingFile();
    juce::StringArray args; args.add (executable);
    for (const auto& a : opts.ffmpegArgumentsPrefixForTesting) args.add (a);
    for (const auto* a : { "-hide_banner", "-loglevel", "error", "-nostdin", "-y", "-err_detect", "ignore_err", "-i" }) args.add (a);
    args.add (source.getFullPathName());
    for (const auto* a : { "-map", "0:a:0", "-vn", "-sn", "-dn", "-c:a", "pcm_f32le", "-ac", "2" }) args.add (a);
    if (preferredRate > 0.0) { args.add ("-ar"); args.add (juce::String ((int) std::round (preferredRate))); }
    args.add (output->getFullPathName());
    juce::ChildProcess process;
    if (! process.start (args, juce::ChildProcess::wantStdErr | juce::ChildProcess::wantStdOut))
    { error = "FFmpeg not found. Install FFmpeg or place ffmpeg.exe beside CHOOM MIX DECK."; return nullptr; }

    // Pipe reads are deliberately isolated from the supervisor. JUCE's process-output
    // read can block until the requested buffer fills or the child closes its pipe;
    // it must never be allowed to stall cancellation or the hard deadline.
    juce::MemoryOutputStream diagnostics;
    std::thread outputReader;
    try
    {
        outputReader = std::thread ([&]
        {
            char b[1024];
            for (;;)
            {
                const int n = process.readProcessOutput (b, (int) sizeof (b));
                if (n <= 0) break;
                constexpr size_t cap = 8192;
                const size_t room = cap - std::min (cap, diagnostics.getDataSize());
                if (room != 0) diagnostics.write (b, std::min ((size_t) n, room));
            }
        });
    }
    catch (...)
    {
        process.kill();
        process.waitForProcessToFinish (2000);
        error = "Could not start FFmpeg diagnostic reader thread";
        return nullptr;
    }

    constexpr double productionTimeoutMs = 10.0 * 60.0 * 1000.0;
    const double timeoutMs = opts.ffmpegTimeoutMsForTesting > 0
                           ? (double) opts.ffmpegTimeoutMsForTesting : productionTimeoutMs;
    const double deadline = juce::Time::getMillisecondCounterHiRes() + timeoutMs;
    bool done = false, wasCancelled = false, timedOut = false;
    while (! done)
    {
        if (shouldAbort && shouldAbort()) { wasCancelled = true; break; }
        if (juce::Time::getMillisecondCounterHiRes() >= deadline) { timedOut = true; break; }
        done = process.waitForProcessToFinish (50);
    }

    if (! done)
    {
        process.kill();
        process.waitForProcessToFinish (2000);
    }
    // The child has exited (naturally or after kill), so its pipe reaches EOF.
    outputReader.join();

    if (wasCancelled) { error = "Cancelled"; return nullptr; }
    if (timedOut) { error = "FFmpeg compatibility decode timed out"; return nullptr; }
    if (! done) { error = "FFmpeg process could not be stopped after cancellation or timeout"; return nullptr; }
    const auto detail = diagnostics.toString();
    // ChildProcess::getExitCode() is uint32. Cast before constructing a JUCE String:
    // otherwise overload resolution may treat the value as a Unicode character.
    const auto exitCode = process.getExitCode();
    const auto exitCodeText = juce::String ((juce::int64) exitCode);
    if (exitCode != 0 || ! output->existsAsFile() || output->getSize() <= 44)
    {
        // Preserve the complete bounded FFmpeg stderr: the UI error dialog is deliberately short,
        // while this log gives us the actual decoder failure without requiring the user to resize it.
        auto logDir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                          .getChildFile ("CHOOM MIX DECK").getChildFile ("Logs");
        juce::File logFile;
        if (logDir.createDirectory().wasOk())
        {
            logFile = logDir.getNonexistentChildFile ("mp3-fallback", ".log", false);
            juce::FileOutputStream log (logFile);
            if (log.openedOk())
            {
                juce::String report;
                report << "CHOOM MIX DECK MP3 fallback failure\n"
                       << "Time: " << juce::Time::getCurrentTime().toISO8601 (true) << "\n"
                       << "Source: " << source.getFullPathName() << "\n"
                       << "FFmpeg exit code (unsigned decimal): " << exitCodeText << "\n"
                       << "Output exists: " << (output->existsAsFile() ? "yes" : "no") << "\n"
                       << "Output bytes: " << output->getSize() << "\n"
                       << "Arguments (one per line):\n";
                for (const auto& arg : args) report << "  " << arg << "\n";
                report << "\nCaptured FFmpeg stderr (bounded to 8192 bytes):\n"
                       << (detail.isNotEmpty() ? detail : "(empty)") << "\n";
                log.writeText (report, false, false, "\n");
                log.flush();
            }
            else logFile = juce::File();
        }

        // exit code 0 with no usable output is a different failure from FFmpeg reporting a decode error
        error = exitCode == 0 ? juce::String ("FFmpeg exited normally but produced no usable WAV output.")
                              : "FFmpeg could not decode this MP3 (exit code " + exitCodeText + ").";
        if (logFile.existsAsFile())
            error << " Full diagnostic log: " << logFile.getFullPathName();
        else if (detail.isNotEmpty())
            error << " FFmpeg: " << detail.substring (0, 500);
        return nullptr;
    }

    juce::String wavError;
    auto recovered = TrackData::decode (*output, fm, wavError, shouldAbort, nullptr, opts);
    if (! recovered) { error = "FFmpeg WAV could not be loaded: " + wavError; return nullptr; }
    recovered->temporaryBackingFile = std::move (output);
    recovered->path = source.getFullPathName();
    recovered->decoderBackend = "FFmpeg compatibility fallback";
    error.clear(); return recovered;
}
}

std::shared_ptr<TrackData> TrackData::decode (const juce::File& f, juce::AudioFormatManager& fm, juce::String& error,
                                              std::function<bool()> shouldAbort, DecodeReport* reportOut, const DecodeOptions& opts)
{
    DecodeReport rep; rep.file = f.getFileName(); rep.fileBytes = f.getSize();
    auto finish = [&] (DecodeOutcome o, const juce::String& msg) -> std::shared_ptr<TrackData>
    {
        rep.outcome = o; rep.message = msg; error = msg;
        juce::Logger::writeToLog (rep.toString());
        if (reportOut != nullptr) *reportOut = rep;
        return nullptr;
    };
    const auto aborted = [&] { return shouldAbort && shouldAbort(); };

    const bool isMp3 = f.hasFileExtension ("mp3");
    if (isMp3 && opts.forceMp3FallbackForTesting)
    {
        juce::String fallbackError;
        auto recovered = decodeMp3Fallback (f, fm, 0.0, fallbackError, shouldAbort, opts);
        if (recovered)
        {
            auto tags = readTags (f, fm);
            recovered->title = tags.title; recovered->artist = tags.artist; recovered->album = tags.album; recovered->artwork = tags.artwork;
            rep.backend = "FFmpeg"; rep.outcome = DecodeOutcome::CompleteUnverified; rep.recoveredFrames = recovered->numFrames;
            rep.sampleRate = recovered->sampleRate; rep.message = "Forced test path: FFmpeg fallback succeeded; original MP3 completeness remains unverified.";
            if (reportOut != nullptr) *reportOut = rep;
            juce::Logger::writeToLog (rep.toString()); error.clear(); return recovered;
        }
        return finish (fallbackError == "Cancelled" ? DecodeOutcome::Cancelled : DecodeOutcome::Failed,
                       "Forced FFmpeg fallback failed: " + fallbackError);
    }
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr)
    {
        if (isMp3)
        {
            juce::String fallbackError; auto recovered = decodeMp3Fallback (f, fm, 0.0, fallbackError, shouldAbort, opts);
            if (recovered) { auto tags = readTags (f, fm); recovered->title = tags.title; recovered->artist = tags.artist; recovered->album = tags.album; recovered->artwork = tags.artwork;
                rep.backend = "FFmpeg"; rep.outcome = DecodeOutcome::CompleteUnverified; rep.recoveredFrames = recovered->numFrames; rep.sampleRate = recovered->sampleRate;
                rep.message = "JUCE reader unavailable; FFmpeg fallback succeeded; original MP3 completeness remains unverified."; if (reportOut) *reportOut = rep;
                juce::Logger::writeToLog (rep.toString()); error.clear(); return recovered; }
            return finish (fallbackError == "Cancelled" ? DecodeOutcome::Cancelled : DecodeOutcome::Failed, "JUCE reader unavailable; FFmpeg fallback failed: " + fallbackError);
        }
        return finish (DecodeOutcome::Failed, "Unsupported or unreadable file: " + f.getFileName());
    }
    rep.formatName = reader->getFormatName(); rep.sampleRate = reader->sampleRate; rep.channels = (int) reader->numChannels; rep.readerFrames = reader->lengthInSamples;
    if (reader->lengthInSamples <= 0)
    {
        if (isMp3) { reader.reset(); juce::String e; auto recovered = decodeMp3Fallback (f, fm, 0.0, e, shouldAbort, opts);
            if (recovered) { auto tags = readTags (f, fm); recovered->title = tags.title; recovered->artist = tags.artist; recovered->album = tags.album; recovered->artwork = tags.artwork; error.clear(); return recovered; }
            return finish (e == "Cancelled" ? DecodeOutcome::Cancelled : DecodeOutcome::Failed, "Empty JUCE MP3 stream; FFmpeg fallback failed: " + e); }
        return finish (DecodeOutcome::Failed, "Empty file");
    }
    if (reader->numChannels < 1 || reader->sampleRate <= 0) return finish (DecodeOutcome::Failed, "Invalid stream parameters reported by the decoder");
    // Long tracks use a bounded page cache; only the resident adapter is constrained
    // by AudioBuffer's int-sized frame count. The source interface itself is 64-bit.
    const bool usePaged = shouldUsePagedSource (reader->lengthInSamples, opts.forcePagedForTesting);

    // Independent MP3 evidence: a frame scan of the file bytes.  It does not use JUCE's reported length.
    // isMp3 was classified from the source file extension above.
    if (isMp3 && rep.fileBytes > 0 && rep.fileBytes <= 512ll * 1024 * 1024)
    {
        // The independent scanner needs a contiguous compressed-file copy. Account for
        // that temporary allocation instead of silently bypassing the process budget.
        auto scanMemory = budget().acquire ((std::uint64_t) rep.fileBytes, shouldAbort, std::chrono::milliseconds (5));
        if (scanMemory.status == DecodeBudget::Status::Granted)
        {
            juce::MemoryBlock mbk;
            if (f.loadFileAsData (mbk))
            {
                const auto scan = scanMp3 ((const uint8_t*) mbk.getData(), mbk.getSize());
                rep.scanRan = true; rep.scanAudioFrames = scan.audioFrames; rep.scanResyncs = scan.resyncs; rep.scanJunkBytes = scan.junkBytes;
                rep.scanTruncatedFinal = scan.truncatedFinalFrame; rep.scanSampleRate = scan.sampleRate;
                rep.scanHeaderFrames = scan.headerFrames >= 0 ? scan.headerFrames * scan.samplesPerFrame : -1;
                if (scan.ok && scan.audioFrames > 0 && scan.sampleRate == (int) reader->sampleRate) { rep.scanUsable = true; rep.scanExpectedFrames = scan.expectedSamples; }
            }
        }
    }
    if (aborted()) return finish (DecodeOutcome::Cancelled, "Cancelled");

    // Reserve decode memory BEFORE allocating: resident PCM or paged cache, peaks, decode chunk and caller scratch.
    const juce::int64 peakBlocks = reader->lengthInSamples / kPeakStride + (reader->lengthInSamples % kPeakStride != 0 ? 1 : 0);
    // The complete pyramid is strictly smaller than one additional base level; reserve 2x the base index.
    const juce::uint64 peakBytes = DecodeBudget::safeBytes ((std::uint64_t) peakBlocks, 1, sizeof (WavePeak) * 2ull);
    juce::uint64 extra = DecodeBudget::safeBytes (1, 1, peakBytes, 65536ull * 2ull * sizeof (float));
    extra = DecodeBudget::safeBytes (1, 1, usePaged ? PagedAudioSource::kCacheBytes : 0, extra);
    extra = DecodeBudget::safeBytes (1, 1, (std::uint64_t) std::max<juce::int64> (0, opts.extraBytes), extra);
    const juce::uint64 want = usePaged ? extra
                                        : DecodeBudget::safeBytes ((std::uint64_t) reader->lengthInSamples, 2, sizeof (float), extra);
    auto grant = budget().acquire (want, shouldAbort, std::chrono::milliseconds (std::max (1, opts.budgetWaitMs)));
    rep.budgetRequested = grant.requested; rep.budgetInUse = grant.inUseAtDecision; rep.budgetLimit = grant.budget;
    if (grant.status == DecodeBudget::Status::TooLargeForBudget)
        return finish (DecodeOutcome::BudgetTooLarge, "This track needs about " + mb (want) + " of decode memory but the whole decode-memory budget is " + mb (grant.budget) + " (set CHOOM_DECODE_BUDGET_MB to change it).");
    if (grant.status == DecodeBudget::Status::TimedOut)
        return finish (DecodeOutcome::BudgetTimeout, "Not enough free decode memory after waiting " + juce::String (opts.budgetWaitMs / 1000) + " s: needs " + mb (want) + ", " + mb (grant.inUseAtDecision) + " of " + mb (grant.budget) + " is in use by loaded or loading tracks. Unload a track and try again.");
    if (grant.status != DecodeBudget::Status::Granted) return finish (DecodeOutcome::Cancelled, "Cancelled");

    auto t = std::make_shared<TrackData>();
    t->reservation = std::move (grant.reservation);          // freed when this TrackData and its resident buffer or page cache are destroyed
    t->sampleRate = reader->sampleRate;
    t->numFrames = reader->lengthInSamples;
    t->path = f.getFullPathName();
    t->decoderBackend = "JUCE";
    bool failed = false; juce::int64 failPos = 0; int failN = 0;
    if (! usePaged)
    {
        t->audio.setSize (2, (int) t->numFrames);
        const int chunk = 65536;
        juce::AudioBuffer<float> tmp (2, chunk);
        for (juce::int64 pos = 0; pos < t->numFrames; pos += chunk)
        {
            if (aborted()) return finish (DecodeOutcome::Cancelled, "Cancelled");
            const int n = (int) std::min<juce::int64> (chunk, t->numFrames - pos);
            tmp.clear();
            if (! reader->read (&tmp, 0, n, pos, true, reader->numChannels > 1)) { failed = true; failPos = pos; failN = n; break; }
            storeBlock (t->audio, tmp, reader->numChannels, pos, n);
        }
    }

    juce::String note;
    const double sr = reader->sampleRate;
    auto scanSummary = [&]
    {
        if (! rep.scanRan) return juce::String (" No independent MP3 scan was performed.");
        if (! rep.scanUsable) return juce::String (" The independent MP3 frame scan could not describe this stream.");
        return " Independent scan: about " + secs (rep.scanExpectedFrames, sr) + " of audio, " + juce::String (rep.scanResyncs) + " resync(s), " + juce::String (rep.scanJunkBytes)
               + " junk byte(s), truncated final frame: " + (rep.scanTruncatedFinal ? "yes" : "no") + ".";
    };

    if (failed)
    {
        rep.failedRequestStart = failPos; rep.failedRequestFrames = failN; rep.recoveredFrames = failPos;
        probeFailedRegion (fm, f, failPos, failN, shouldAbort, rep);
        juce::String msg = "Read error at " + juce::String (failPos) + " (start of the failed " + juce::String (failN) + "-frame request, not the exact failure point; "
                         + secs (failPos, sr) + " decoded before it, decoder declared " + secs (rep.readerFrames, sr) + ").";
        if (rep.probeBlocksTried > 0) msg << " Diagnostic re-read: " << juce::String (rep.probeBlocksFailed) << " of " << juce::String (rep.probeBlocksTried) << " 1152-frame blocks failed";
        if (rep.probeFirstFailedBlock >= 0) msg << ", first at frame " << juce::String (rep.probeFirstFailedBlock);
        if (rep.probeBlocksTried > 0) msg << ".";
        msg << scanSummary();
        if (rep.scanUsable) { const auto a = assessRecovery (rep.scanExpectedFrames, failPos, sr); rep.missingSeconds = a.missingSeconds; rep.expectedVerified = true; }
        if (! opts.allowPartial || failPos <= 0)
        {
            if (isMp3 && ! aborted())
            {
                const double sr = reader->sampleRate; reader.reset(); t.reset(); // release JUCE reservation before FFmpeg retry
                juce::String e; auto recovered = decodeMp3Fallback (f, fm, sr, e, shouldAbort, opts);
                if (recovered)
                {
                    auto tags = readTags (f, fm); recovered->title = tags.title; recovered->artist = tags.artist; recovered->album = tags.album; recovered->artwork = tags.artwork;
                    rep.backend = "FFmpeg"; rep.outcome = DecodeOutcome::CompleteUnverified; rep.recoveredFrames = recovered->numFrames; rep.sampleRate = recovered->sampleRate;
                    rep.message = msg + " FFmpeg fallback succeeded; completeness remains unverified against the original MP3.";
                    if (reportOut) *reportOut = rep; juce::Logger::writeToLog (rep.toString()); error.clear(); return recovered;
                }
                return finish (e == "Cancelled" ? DecodeOutcome::Cancelled : DecodeOutcome::Failed, msg + " FFmpeg fallback failed: " + e);
            }
            return finish (DecodeOutcome::Failed, msg);
        }
        if (usePaged) return finish (DecodeOutcome::Failed, msg + " Partial paged sources are not retained; the track was rejected.");
        t->audio.setSize (2, (int) failPos, true); t->numFrames = failPos;
        rep.outcome = DecodeOutcome::Partial; note = msg + " Partial audio kept because the caller allows it.";
    }
    else
    {
        rep.recoveredFrames = t->numFrames;
        rep.outcome = DecodeOutcome::CompleteUnverified;
        note = "Paged source primed for playback; remaining audio is decoded on demand and waveform/analysis work continues in the background.";
        if (rep.scanUsable)
        {
            const auto recovery = assessRecovery (rep.scanExpectedFrames, rep.recoveredFrames, sr);
            rep.expectedVerified = true; rep.missingSeconds = recovery.missingSeconds;
            if (recovery.state == RecoveryState::Partial)
            {
                const juce::String msg = "The reader declares " + secs (rep.recoveredFrames, sr) + " but the independent MP3 scan finds about " + secs (rep.scanExpectedFrames, sr) + " of audio (about " + juce::String (recovery.missingSeconds, 1) + " s discrepancy)." + scanSummary();
                return finish (DecodeOutcome::Partial, msg + " Paged source not activated.");
            }
            if (recovery.state == RecoveryState::Failed)
            {
                const juce::String mismatch = "JUCE reports " + secs (rep.recoveredFrames, sr)
                    + " but the independent MP3 frame scan finds about " + secs (rep.scanExpectedFrames, sr)
                    + "; the decoder's declared duration is materially too long.";

                // A paged source would otherwise advertise frames that do not exist. Playback
                // can appear to load because only the opening pages are primed, while the later
                // waveform scan eventually reaches the false end-of-file and fails. Recover the
                // complete source before publishing it instead of accepting a known-bad length.
                if (isMp3 && ! aborted())
                {
                    reader.reset(); t.reset(); // release the JUCE reader and its budget reservation before retry
                    juce::String fallbackError;
                    auto recovered = decodeMp3Fallback (f, fm, sr, fallbackError, shouldAbort, opts);
                    if (recovered)
                    {
                        auto tags = readTags (f, fm);
                        recovered->title = tags.title; recovered->artist = tags.artist;
                        recovered->album = tags.album; recovered->artwork = tags.artwork;
                        rep.backend = "FFmpeg"; rep.outcome = DecodeOutcome::CompleteUnverified;
                        rep.recoveredFrames = recovered->numFrames; rep.sampleRate = recovered->sampleRate;
                        rep.message = mismatch + " FFmpeg recovery succeeded; completeness remains unverified.";
                        if (reportOut != nullptr) *reportOut = rep;
                        juce::Logger::writeToLog (rep.toString());
                        error.clear();
                        return recovered;
                    }
                    return finish (fallbackError == "Cancelled" ? DecodeOutcome::Cancelled : DecodeOutcome::Failed,
                                   mismatch + " FFmpeg recovery failed: " + fallbackError);
                }
                return finish (aborted() ? DecodeOutcome::Cancelled : DecodeOutcome::Failed, mismatch);
            }
        }
    }
    auto tags = readTags (f, fm);
    t->title = tags.title; t->artist = tags.artist; t->album = tags.album; t->artwork = tags.artwork;
    if (usePaged)
    {
        auto paged = std::make_unique<PagedAudioSource> (std::move (reader));
        if (! paged->isRegisteredWithManager())
            return finish (DecodeOutcome::Failed, "The shared audio page manager has reached its four-source limit. Unload a deck or wait for an in-flight track replacement to finish.");
        if (! paged->primeStart (5000, shouldAbort))
            return finish (aborted() ? DecodeOutcome::Cancelled : DecodeOutcome::Failed,
                           aborted() ? "Cancelled" : "Paged source could not decode its initial playback window within 5 seconds.");
        rep.primedFrames = std::min<juce::int64> (t->numFrames, (juce::int64) PagedAudioSource::kPageFrames * 2);
        t->source = std::move (paged);
    }
    else
    {
        t->buildPeaks();
        t->attachResidentSource();
    }
    rep.message = note;
    if (rep.outcome != DecodeOutcome::Complete) juce::Logger::writeToLog (rep.toString());
    if (reportOut != nullptr) *reportOut = rep;
    return t;
}
}
