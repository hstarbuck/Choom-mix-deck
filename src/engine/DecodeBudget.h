#pragma once
// Process-wide admission control for whole-track decodes.  Standard C++17 only (no JUCE) so it is unit-testable standalone.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>

namespace choom
{
class DecodeBudget
{
public:
    enum class Status { Granted, TooLargeForBudget, Cancelled, TimedOut };

    class Reservation
    {
    public:
        Reservation() = default;
        Reservation (DecodeBudget* b, std::uint64_t n) : owner (b), bytes (n) {}
        Reservation (const Reservation&) = delete;
        Reservation& operator= (const Reservation&) = delete;
        Reservation (Reservation&& o) noexcept : owner (o.owner), bytes (o.bytes) { o.owner = nullptr; o.bytes = 0; }
        Reservation& operator= (Reservation&& o) noexcept { if (this != &o) { release(); owner = o.owner; bytes = o.bytes; o.owner = nullptr; o.bytes = 0; } return *this; }
        ~Reservation() { release(); }
        void release() { if (owner != nullptr) { owner->give (bytes); owner = nullptr; bytes = 0; } }
        bool valid() const noexcept { return owner != nullptr; }
        std::uint64_t size() const noexcept { return bytes; }
    private:
        DecodeBudget* owner = nullptr; std::uint64_t bytes = 0;
    };

    struct Result { Status status = Status::Cancelled; Reservation reservation; std::uint64_t requested = 0, budget = 0, inUseAtDecision = 0; };

    explicit DecodeBudget (std::uint64_t totalBytes) : total (totalBytes) {}

    static DecodeBudget& instance() { static DecodeBudget b (defaultBudget); return b; }
    static constexpr std::uint64_t defaultBudget = 1500ull * 1000ull * 1000ull;   // see docs/MP3_COMPATIBILITY_REMEDIATION.md

    /** Blocks (never on the audio thread) until bytes are available, shouldAbort() is true, or timeout elapses. */
    Result acquire (std::uint64_t bytes, const std::function<bool()>& shouldAbort = {}, std::chrono::milliseconds timeout = std::chrono::milliseconds::max())
    {
        Result r; r.requested = bytes; r.budget = total;
        std::unique_lock<std::mutex> lk (m);
        if (bytes > total) { r.status = Status::TooLargeForBudget; r.inUseAtDecision = used; return r; }
        const auto start = std::chrono::steady_clock::now();
        for (;;)
        {
            if (shouldAbort && shouldAbort()) { r.status = Status::Cancelled; r.inUseAtDecision = used; return r; }
            if (used + bytes <= total) { used += bytes; peak = std::max (peak, used); r.status = Status::Granted; r.inUseAtDecision = used; r.reservation = Reservation (this, bytes); return r; }
            if (timeout != std::chrono::milliseconds::max() && std::chrono::steady_clock::now() - start >= timeout)
            { r.status = Status::TimedOut; r.inUseAtDecision = used; return r; }
            cv.wait_for (lk, std::chrono::milliseconds (25));   // short poll so cancellation is noticed
        }
    }
    std::uint64_t inUse() const { std::lock_guard<std::mutex> lk (m); return used; }
    std::uint64_t peakInUse() const { std::lock_guard<std::mutex> lk (m); return peak; }
    std::uint64_t budgetBytes() const noexcept { return total; }

private:
    void give (std::uint64_t n) { { std::lock_guard<std::mutex> lk (m); used = (n > used) ? 0 : used - n; } cv.notify_all(); }
    const std::uint64_t total;
    mutable std::mutex m; std::condition_variable cv;
    std::uint64_t used = 0, peak = 0;
};
}
