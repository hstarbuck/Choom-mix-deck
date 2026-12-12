#pragma once
// Independent MP3 frame scanner.  Produces an expected frame count WITHOUT using any decoder, so it can serve as
// independent evidence when the decoder (JUCE's MP3 reader) is itself under suspicion.  Standard C++17 only.
// Layer III only.  Free-format streams are reported as unsupported (ok = false).
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace choom
{
struct Mp3ScanResult
{
    bool ok = false;                 // at least one validated frame chain was found
    int sampleRate = 0, channels = 0, samplesPerFrame = 0;
    std::int64_t audioFrames = 0;    // validated frames, excluding a Xing/Info/VBRI header frame
    std::int64_t expectedSamples = 0;// audioFrames * samplesPerFrame (before encoder delay / padding)
    bool hasVbrHeader = false;       // Xing, Info or VBRI frame present
    std::int64_t headerFrames = -1;  // frame count claimed by that header, -1 if not stated
    std::int64_t firstFrameOffset = -1, resyncs = 0, junkBytes = 0;
    bool truncatedFinalFrame = false;
    bool headerMatchesScan() const { return headerFrames < 0 || headerFrames == audioFrames; }
};

namespace mp3detail
{
struct Hdr { bool valid = false; int version = 0, sr = 0, ch = 0, len = 0, spf = 0; bool prot = false; };
inline Hdr parse (const std::uint8_t* d, std::size_t n, std::size_t i)
{
    Hdr h; if (i + 4 > n) return h;
    if (d[i] != 0xFF || (d[i + 1] & 0xE0) != 0xE0) return h;
    const int ver = (d[i + 1] >> 3) & 3, layer = (d[i + 1] >> 1) & 3;
    if (ver == 1 || layer != 1) return h;                       // reserved version, or not Layer III
    const int bi = d[i + 2] >> 4, si = (d[i + 2] >> 2) & 3, pad = (d[i + 2] >> 1) & 1;
    if (bi == 0 || bi == 15 || si == 3) return h;               // free-format / bad bitrate / bad rate
    static const int br1[16] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0 };
    static const int br2[16] = { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0 };
    static const int sr1[3] = { 44100, 48000, 32000 };
    const bool v1 = ver == 3;
    h.version = ver; h.sr = (v1 ? sr1[si] : sr1[si] / (ver == 2 ? 2 : 4)); h.ch = ((d[i + 3] >> 6) & 3) == 3 ? 1 : 2;
    h.spf = v1 ? 1152 : 576; h.prot = (d[i + 1] & 1) == 0;
    const int kbps = v1 ? br1[bi] : br2[bi];
    h.len = (v1 ? 144 : 72) * kbps * 1000 / h.sr + pad; h.valid = h.len > 4; return h;
}
inline std::int64_t be32 (const std::uint8_t* p) { return ((std::int64_t) p[0] << 24) | ((std::int64_t) p[1] << 16) | ((std::int64_t) p[2] << 8) | p[3]; }
}

inline Mp3ScanResult scanMp3 (const std::uint8_t* d, std::size_t n)
{
    using namespace mp3detail;
    Mp3ScanResult r; std::size_t pos = 0;
    if (n >= 10 && d[0] == 'I' && d[1] == 'D' && d[2] == '3')
    {
        std::size_t sz = ((std::size_t) (d[6] & 0x7f) << 21) | ((std::size_t) (d[7] & 0x7f) << 14) | ((std::size_t) (d[8] & 0x7f) << 7) | (d[9] & 0x7f);
        pos = 10 + sz + ((d[5] & 0x10) ? 10 : 0);
    }
    bool first = true, contig = false; std::int64_t pendingJunk = 0;   // contig: this position is exactly where the previous accepted frame ended
    while (pos + 4 <= n)
    {
        Hdr h = parse (d, n, pos); bool accept = false;
        if (h.valid)
        {
            const std::size_t next = pos + (std::size_t) h.len;
            if (contig && next <= n) accept = true;                     // continues a locked stream: no look-ahead needed
            else if (next == n) accept = true;
            else if (next > n) { r.truncatedFinalFrame = true; break; }   // partial last frame: not counted
            else { Hdr h2 = parse (d, n, next); accept = h2.valid && h2.sr == h.sr && h2.version == h.version; }
        }
        if (! accept) { ++pos; ++pendingJunk; contig = false; continue; }
        if (first)
        {
            first = false; r.ok = true; r.sampleRate = h.sr; r.channels = h.ch; r.samplesPerFrame = h.spf; r.firstFrameOffset = (std::int64_t) pos;
            const std::size_t side = h.version == 3 ? (h.ch == 1 ? 17 : 32) : (h.ch == 1 ? 9 : 17);
            const std::size_t x = pos + 4 + (h.prot ? 2 : 0) + side;
            if (x + 8 <= pos + (std::size_t) h.len && (! std::memcmp (d + x, "Xing", 4) || ! std::memcmp (d + x, "Info", 4)))
            { r.hasVbrHeader = true; if (d[x + 7] & 1 && x + 12 <= n) r.headerFrames = be32 (d + x + 8); pos += (std::size_t) h.len; pendingJunk = 0; contig = true; continue; }
            const std::size_t v = pos + 4 + 32;
            if (v + 18 <= pos + (std::size_t) h.len && ! std::memcmp (d + v, "VBRI", 4))
            { r.hasVbrHeader = true; r.headerFrames = be32 (d + v + 14); pos += (std::size_t) h.len; pendingJunk = 0; contig = true; continue; }
        }
        else if (h.sr != r.sampleRate) { ++pos; ++pendingJunk; contig = false; continue; }
        if (pendingJunk > 0 && r.audioFrames > 0) ++r.resyncs;
        r.junkBytes += pendingJunk; pendingJunk = 0;
        ++r.audioFrames; pos += (std::size_t) h.len; contig = true;
    }
    r.junkBytes += pendingJunk + (pos < n ? (std::int64_t) (n - pos) : 0);   // unscanned tail (<4 bytes, or a truncated final frame)
    r.expectedSamples = r.audioFrames * r.samplesPerFrame;
    return r;
}
}
