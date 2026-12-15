// Standalone tests (no JUCE).  Build: g++ -std=c++17 -O1 -pthread -I../../src/engine decode_policy_tests.cpp
#include "DecodeBudget.h"
#include "RecoveryAssess.h"
#include "Mp3Scan.h"
#include <cstring>
#include <memory>
#include <cmath>
#include <cstdio>
#include <thread>
#include <vector>
using namespace choom; using namespace std::chrono_literals;
static int fails = 0, runs = 0;
#define CHECK(c) do { ++runs; if (! (c)) { ++fails; std::printf ("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main()
{
    // ---- RecoveryAssess
    const double sr = 44100; const std::int64_t exp = (std::int64_t) (1434.0 * sr);
    CHECK (assessRecovery (exp, exp, sr).state == RecoveryState::Complete);
    CHECK (assessRecovery (exp, exp - 1105, sr).state == RecoveryState::Complete);       // encoder/decoder delay
    CHECK (assessRecovery (exp, exp - 1152, sr).state == RecoveryState::Complete);       // one frame padding
    CHECK (assessRecovery (exp, exp + 2257, sr).state == RecoveryState::Complete);
    { auto a = assessRecovery (exp, (std::int64_t) ((1434.0 - 17.0) * sr), sr);            // the 17 s loss from the audit
      CHECK (a.state == RecoveryState::Partial); CHECK (std::abs (a.missingSeconds - 17.0) < 0.001); CHECK (std::abs (a.decodedSeconds - 1417.0) < 0.001); }
    { auto a = assessRecovery (exp, exp - (std::int64_t) (0.3 * sr), sr); CHECK (a.state == RecoveryState::Partial); }   // 0.3 s lost is NOT hidden
    CHECK (assessRecovery (exp, 0, sr).state == RecoveryState::Failed);
    CHECK (assessRecovery (0, 1000, sr).state == RecoveryState::Failed);                   // no independent expectation => never Complete
    CHECK (assessRecovery (exp, exp * 2, sr).state == RecoveryState::Failed);
    CHECK (assessRecovery (exp, 10, 0).state == RecoveryState::Failed);

    // ---- DecodeBudget
    { DecodeBudget b (1000); auto r = b.acquire (1001); CHECK (r.status == DecodeBudget::Status::TooLargeForBudget); CHECK (b.inUse() == 0); }
    { DecodeBudget b (1000); auto r1 = b.acquire (600); auto r2 = b.acquire (400); CHECK (r1.status == DecodeBudget::Status::Granted && r2.status == DecodeBudget::Status::Granted); CHECK (b.inUse() == 1000);
      auto r3 = b.acquire (1, {}, 60ms); CHECK (r3.status == DecodeBudget::Status::TimedOut); CHECK (! r3.reservation.valid()); }
    { DecodeBudget b (1000); { auto r = b.acquire (900); CHECK (b.inUse() == 900); } CHECK (b.inUse() == 0); }                 // RAII release
    { DecodeBudget b (1000); try { auto r = b.acquire (900); throw 1; } catch (int) {} CHECK (b.inUse() == 0); }               // release on exception
    { DecodeBudget b (1000); auto r = b.acquire (800); auto m = std::move (r.reservation); CHECK (b.inUse() == 800); m.release(); CHECK (b.inUse() == 0); m.release(); CHECK (b.inUse() == 0); }
    { DecodeBudget b (1000); auto hold = b.acquire (900); std::atomic<bool> stop { false }; DecodeBudget::Status st {};
      std::thread t ([&] { st = b.acquire (500, [&] { return stop.load(); }).status; });
      std::this_thread::sleep_for (80ms); stop = true; t.join(); CHECK (st == DecodeBudget::Status::Cancelled); CHECK (b.inUse() == 900); }   // cancel while waiting
    { DecodeBudget b (1000); auto hold = std::make_unique<DecodeBudget::Result> (b.acquire (900)); DecodeBudget::Status st {};
      std::thread t ([&] { auto r = b.acquire (500); st = r.status; });
      std::this_thread::sleep_for (60ms); hold.reset(); t.join(); CHECK (st == DecodeBudget::Status::Granted); CHECK (b.inUse() == 0); }  // waiter admitted after release
    { // stress: 8 threads x 200 jobs, budget fits 3 at a time; in-use must never exceed budget
      DecodeBudget b (300); std::atomic<int> over { 0 }; std::vector<std::thread> ts;
      for (int i = 0; i < 8; ++i) ts.emplace_back ([&] { for (int j = 0; j < 200; ++j) { auto r = b.acquire (100); if (r.status != DecodeBudget::Status::Granted) { ++over; continue; } if (b.inUse() > 300) ++over; std::this_thread::yield(); } });
      for (auto& t : ts) { t.join(); }
      CHECK (over == 0); CHECK (b.inUse() == 0); CHECK (b.peakInUse() <= 300); }
    { // two ~506 MB tracks (23:54 @44.1k stereo float) vs default budget
      const std::uint64_t one = (std::uint64_t) (1434.0 * 44100) * 8, two = 2 * one; DecodeBudget b (DecodeBudget::defaultBudget);
      auto a = b.acquire (one), c = b.acquire (one); CHECK (a.status == DecodeBudget::Status::Granted && c.status == DecodeBudget::Status::Granted); CHECK (b.inUse() == two);
      auto d = b.acquire (one, {}, 40ms); CHECK (d.status == DecodeBudget::Status::TimedOut); }

    // A 50-minute 44.1 kHz stereo-float mix is about 1.06 GB of PCM.
    // It must not be rejected by an obsolete per-track 1 GB ceiling; admission
    // is based on the complete reservation (PCM + peak index + decode chunk).
    {
      const std::uint64_t frames = 50ull * 60ull * 44100ull;
      const std::uint64_t peaks = ((frames + 127ull) / 128ull) * 12ull;
      const std::uint64_t reservation = DecodeBudget::safeBytes (frames, 2, sizeof(float), peaks + 65536ull * 2ull * sizeof(float));
      DecodeBudget b (3000ull * 1000ull * 1000ull);
      auto first = b.acquire (reservation);
      auto second = b.acquire (reservation);
      CHECK (reservation > 1000000000ull);
      CHECK (first.status == DecodeBudget::Status::Granted);
      CHECK (second.status == DecodeBudget::Status::Granted);
      CHECK (b.inUse() == 2 * reservation);
      CHECK (b.acquire (reservation, {}, 30ms).status == DecodeBudget::Status::TimedOut);
    }

    // ---- DecodeBudget: overflow, boundary, reconfiguration
    { const auto mx = ~0ull; CHECK (DecodeBudget::safeBytes (mx, 2, 4) == mx); CHECK (DecodeBudget::safeBytes (mx / 2 + 1, 2, 1) == mx); CHECK (DecodeBudget::safeBytes (mx / 8, 2, 4, 100) == mx);
      CHECK (DecodeBudget::safeBytes (1000, 2, 4, 5) == 8005); CHECK (DecodeBudget::safeBytes (0, 2, 4) == 0); CHECK (DecodeBudget::safeBytes (10, 0, 4, 7) == 7);
      DecodeBudget b (mx - 1); CHECK (b.acquire (mx).status == DecodeBudget::Status::TooLargeForBudget); }                       // overflow sentinel always rejected
    { DecodeBudget b (1000); auto r = b.acquire (1000); CHECK (r.status == DecodeBudget::Status::Granted); CHECK (b.acquire (1, {}, 30ms).status == DecodeBudget::Status::TimedOut); }   // exact boundary
    { DecodeBudget b (1000); auto r = b.acquire (0); CHECK (r.status == DecodeBudget::Status::Granted); }
    { DecodeBudget b (1000); auto r = b.acquire (800); b.setBudget (500); CHECK (b.inUse() == 800);                                  // shrink below usage: nothing new admitted, nothing revoked
      CHECK (b.acquire (1, {}, 30ms).status == DecodeBudget::Status::TimedOut); r.reservation.release(); CHECK (b.acquire (500).status == DecodeBudget::Status::Granted); }
    { DecodeBudget b (1000); auto hold = b.acquire (900); DecodeBudget::Status st {}; std::thread t ([&] { st = b.acquire (500).status; }); std::this_thread::sleep_for (50ms); b.setBudget (2000); t.join(); CHECK (st == DecodeBudget::Status::Granted); }
    { DecodeBudget b (1000); std::atomic<bool> stop { true }; CHECK (b.acquire (10, [&] { return stop.load(); }).status == DecodeBudget::Status::Cancelled); CHECK (b.inUse() == 0); }   // cancelled before wait: nothing reserved
    { DecodeBudget b (1000); auto r = b.acquire (400); DecodeBudget::Reservation a = std::move (r.reservation), c; c = std::move (a); CHECK (! a.valid()); CHECK (c.valid()); CHECK (b.inUse() == 400); c = DecodeBudget::Reservation(); CHECK (b.inUse() == 0); }  // move-assign releases target

    // ---- Mp3Scan on hand-built streams (MPEG1 L3, 128 kbps, 44.1 kHz stereo: frame = 417 or 418 bytes)
    auto frame = [] (std::vector<std::uint8_t>& v, int pad) { const size_t len = 417 + pad, o = v.size(); v.resize (o + len, 0); v[o] = 0xFF; v[o + 1] = 0xFB; v[o + 2] = (std::uint8_t) (0x90 | (0 << 2) | (pad << 1)); v[o + 3] = 0x00; };
    { std::vector<std::uint8_t> v; for (int i = 0; i < 100; ++i) frame (v, i & 1); auto r = scanMp3 (v.data(), v.size());
      CHECK (r.ok && r.audioFrames == 100 && r.sampleRate == 44100 && r.channels == 2 && r.samplesPerFrame == 1152 && r.expectedSamples == 115200 && ! r.hasVbrHeader && r.junkBytes == 0 && ! r.truncatedFinalFrame); }
    { std::vector<std::uint8_t> v; for (int i = 0; i < 100; ++i) frame (v, 0); v.resize (v.size() - 100); auto r = scanMp3 (v.data(), v.size()); CHECK (r.audioFrames == 99 && r.truncatedFinalFrame); }   // truncated tail not counted
    { std::vector<std::uint8_t> v; for (int i = 0; i < 50; ++i) frame (v, 0); for (int i = 0; i < 300; ++i) v.push_back (0x11); for (int i = 0; i < 50; ++i) frame (v, 0);
      auto r = scanMp3 (v.data(), v.size()); CHECK (r.audioFrames == 100 && r.resyncs == 1 && r.junkBytes == 300); }                                        // mid-stream junk: resync, loss visible
    { std::vector<std::uint8_t> v (2000, 0x5a); auto r = scanMp3 (v.data(), v.size()); CHECK (! r.ok && r.audioFrames == 0); }
    { std::vector<std::uint8_t> v = { 'I', 'D', '3', 3, 0, 0, 0, 0, 0, 4, 1, 2, 3, 4 }; for (int i = 0; i < 10; ++i) frame (v, 0); auto r = scanMp3 (v.data(), v.size()); CHECK (r.ok && r.audioFrames == 10 && r.firstFrameOffset == 14); }   // ID3v2 skipped
    { std::vector<std::uint8_t> v; for (int i = 0; i < 10; ++i) frame (v, 0); v.push_back ('T'); v.push_back ('A'); v.push_back ('G'); v.resize (v.size() + 125, 0); auto r = scanMp3 (v.data(), v.size()); CHECK (r.audioFrames == 10 && r.junkBytes == 128); }  // ID3v1 trailer
    { std::vector<std::uint8_t> v; frame (v, 0); std::memcpy (&v[4 + 32], "Xing", 4); v[4 + 32 + 7] = 1; v[4 + 32 + 11] = 99; for (int i = 0; i < 99; ++i) frame (v, 0);
      auto r = scanMp3 (v.data(), v.size()); CHECK (r.hasVbrHeader && r.headerFrames == 99 && r.audioFrames == 99 && r.headerMatchesScan()); }                 // Xing frame excluded from audio
    { std::vector<std::uint8_t> v; frame (v, 0); std::memcpy (&v[4 + 32], "Info", 4); v[4 + 32 + 7] = 1; v[4 + 32 + 11] = 120; for (int i = 0; i < 99; ++i) frame (v, 0);
      auto r = scanMp3 (v.data(), v.size()); CHECK (r.hasVbrHeader && r.headerFrames == 120 && r.audioFrames == 99 && ! r.headerMatchesScan()); }                // header claims more than present
    std::printf ("%d checks, %d failed\n", runs, fails);
    return fails != 0;
}
