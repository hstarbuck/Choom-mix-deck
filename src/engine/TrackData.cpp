#include "TrackData.h"

namespace choom
{
void TrackData::buildPeaks()
{
    const int n = (int) numFrames;
    const int nb = (n + kPeakStride - 1) / kPeakStride;
    peaks.assign ((size_t) nb, WavePeak());
    const float* l = audio.getReadPointer (0);
    const float* r = audio.getReadPointer (1);
    // two one-pole low-passes split the signal into three bands for colouring
    const float a200  = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 200.0f  / (float) sampleRate);
    const float a2000 = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 2000.0f / (float) sampleRate);
    float lp1 = 0, lp2 = 0;
    for (int b = 0; b < nb; ++b)
    {
        float mn = 1e9f, mx = -1e9f, el = 0, em = 0, eh = 0;
        const int s0 = b * kPeakStride, s1 = std::min (n, s0 + kPeakStride);
        for (int i = s0; i < s1; ++i)
        {
            const float m = 0.5f * (l[i] + r[i]);
            mn = std::min (mn, std::min (l[i], r[i]));
            mx = std::max (mx, std::max (l[i], r[i]));
            lp1 += a200 * (m - lp1);
            lp2 += a2000 * (m - lp2);
            const float lo = lp1, mid = lp2 - lp1, hi = m - lp2;
            el += lo * lo; em += mid * mid; eh += hi * hi;
        }
        const float inv = 1.0f / (float) std::max (1, s1 - s0);
        auto q = [] (float e) { return (uint8_t) clampv (std::sqrt (e) * 640.0f, 0.0f, 255.0f); };
        peaks[(size_t) b] = { mn, mx, q (el * inv), q (em * inv), q (eh * inv) };
    }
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

std::shared_ptr<TrackData> TrackData::decode (const juce::File& f, juce::AudioFormatManager& fm,
                                              juce::String& error, std::function<bool()> shouldAbort)
{
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr) { error = "Unsupported or unreadable file: " + f.getFileName(); return nullptr; }
    if (reader->lengthInSamples <= 0) { error = "Empty file"; return nullptr; }
    const double bytes = (double) reader->lengthInSamples * 2.0 * sizeof (float);
    if (bytes > kMaxBytes)
    {
        error = "Track too long to decode into memory (" + juce::String (bytes / 1.0e6, 0) + " MB > "
              + juce::String (kMaxBytes / 1.0e6, 0) + " MB limit). Streaming playback is not implemented.";
        return nullptr;
    }
    auto t = std::make_shared<TrackData>();
    t->sampleRate = reader->sampleRate;
    t->numFrames = reader->lengthInSamples;
    t->path = f.getFullPathName();
    t->audio.setSize (2, (int) t->numFrames);
    const int chunk = 65536;
    juce::AudioBuffer<float> tmp (2, chunk);
    for (juce::int64 pos = 0; pos < t->numFrames; pos += chunk)
    {
        if (shouldAbort && shouldAbort()) { error = "Cancelled"; return nullptr; }
        const int n = (int) std::min<juce::int64> (chunk, t->numFrames - pos);
        tmp.clear();
        if (! reader->read (&tmp, 0, n, pos, true, reader->numChannels > 1))
        { error = "Read error at " + juce::String (pos); return nullptr; }
        if (reader->numChannels == 1) tmp.copyFrom (1, 0, tmp, 0, 0, n);
        t->audio.copyFrom (0, (int) pos, tmp, 0, 0, n);
        t->audio.copyFrom (1, (int) pos, tmp, 1, 0, n);
    }
    auto tags = readTags (f, fm);
    t->title = tags.title; t->artist = tags.artist; t->album = tags.album; t->artwork = tags.artwork;
    t->buildPeaks();
    return t;
}
}
