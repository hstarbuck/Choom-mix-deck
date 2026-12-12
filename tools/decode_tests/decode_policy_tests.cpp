// Standalone tests (no JUCE).  Build: g++ -std=c++17 -O1 -pthread -I../../src/engine decode_policy_tests.cpp
#include "DecodeBudget.h"
#include "RecoveryAssess.h"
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
    std::printf ("%d checks, %d failed\n", runs, fails);
    return fails != 0;
}
