// usage: mp3scan_cli <file.mp3> [decodedFrames]   -- prints one key=value line
#include "Mp3Scan.h"
#include "RecoveryAssess.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>
int main (int argc, char** argv)
{
    if (argc < 2) return 2;
    std::ifstream f (argv[1], std::ios::binary); std::vector<std::uint8_t> d ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
    auto r = choom::scanMp3 (d.data(), d.size());
    std::printf ("ok=%d sr=%d ch=%d frames=%lld expected=%lld vbrhdr=%d hdrframes=%lld resyncs=%lld junk=%lld truncfinal=%d", r.ok, r.sampleRate, r.channels, (long long) r.audioFrames, (long long) r.expectedSamples, r.hasVbrHeader, (long long) r.headerFrames, (long long) r.resyncs, (long long) r.junkBytes, r.truncatedFinalFrame);
    if (argc > 2) { auto a = choom::assessRecovery (r.expectedSamples, atoll (argv[2]), r.sampleRate > 0 ? r.sampleRate : 1);
                    std::printf (" state=%s missing_s=%.3f", a.state == choom::RecoveryState::Complete ? "Complete" : a.state == choom::RecoveryState::Partial ? "Partial" : "Failed", a.missingSeconds); }
    std::printf ("\n"); return 0;
}
