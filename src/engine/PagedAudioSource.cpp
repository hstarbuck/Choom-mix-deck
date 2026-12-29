#include "PagedAudioSource.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <condition_variable>
#include <mutex>
#include <vector>

namespace choom
{
/** One process-wide page scheduler. It owns two decoder workers and fairly services
    up to four live source contexts (the two active decks plus in-flight replacements).
    Each source retains a fixed 4 MiB cache; the aggregate page-cache ceiling is 16 MiB.
    Workers serialize access to each source's AudioFormatReader, but different sources
    can decode concurrently. */
class AudioPageManager
{
public:
    static constexpr int kWorkerCount = 2;
    static constexpr int kMaxSources = 4;

    AudioPageManager()
    {
        for (int i = 0; i < kWorkerCount; ++i)
            workers.emplace_back ([this] { workerLoop(); });
    }

    ~AudioPageManager()
    {
        stopping.store (true, std::memory_order_release);
        wakeCondition.notify_all();
        for (auto& worker : workers) if (worker.joinable()) worker.join();
    }

    bool registerSource (PagedAudioSource* source)
    {
        std::lock_guard<std::mutex> lock (mutex);
        for (auto& slot : sources)
            if (slot == nullptr) { slot = source; return true; }
        return false;
    }

    void unregisterSource (PagedAudioSource* source)
    {
        {
            std::lock_guard<std::mutex> lock (mutex);
            for (auto& slot : sources) if (slot == source) slot = nullptr;
        }
        // A worker increments activeJobs while holding mutex, before it can retain
        // the raw source pointer. Removing under the same mutex prevents new claims.
        while (source->activeJobs.load (std::memory_order_acquire) != 0)
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
    }

    void wake() noexcept { wakeCondition.notify_one(); }
    void setPausedForTesting (bool paused) noexcept
    {
        {
            std::lock_guard<std::mutex> lock (mutex);
            pausedForTesting.store (paused, std::memory_order_release);
        }
        if (paused)
        {
            // Wait for any worker that claimed a source before the pause to leave it.
            // The worker also checks the flag while holding mutex before claiming work.
            for (;;)
            {
                bool busy = false;
                {
                    std::lock_guard<std::mutex> lock (mutex);
                    for (auto* source : sources)
                        if (source != nullptr && source->activeJobs.load (std::memory_order_acquire) != 0) { busy = true; break; }
                }
                if (! busy) break;
                std::this_thread::sleep_for (std::chrono::milliseconds (1));
            }
        }
        wake();
    }

private:
    void workerLoop() noexcept
    {
        while (! stopping.load (std::memory_order_acquire))
        {
            if (pausedForTesting.load (std::memory_order_acquire))
            {
                std::this_thread::sleep_for (std::chrono::milliseconds (1));
                continue;
            }
            PagedAudioSource* source = nullptr;
            {
                std::lock_guard<std::mutex> lock (mutex);
                if (! pausedForTesting.load (std::memory_order_acquire))
                {
                    for (int n = 0; n < kMaxSources; ++n)
                    {
                        const int i = (nextSource + n) % kMaxSources;
                        if (sources[(size_t) i] != nullptr)
                        {
                            source = sources[(size_t) i];
                            source->activeJobs.fetch_add (1, std::memory_order_acq_rel);
                            nextSource = (i + 1) % kMaxSources;
                            break;
                        }
                    }
                }
            }

            bool didWork = false;
            if (source != nullptr)
            {
                didWork = source->serviceOneRequest();
                source->activeJobs.fetch_sub (1, std::memory_order_release);
            }

            if (! didWork)
            {
                std::unique_lock<std::mutex> lock (mutex);
                wakeCondition.wait_for (lock, std::chrono::milliseconds (2));
            }
        }
    }

    std::array<PagedAudioSource*, kMaxSources> sources {};
    std::mutex mutex;
    std::condition_variable wakeCondition;
    std::vector<std::thread> workers;
    int nextSource = 0;
    std::atomic<bool> stopping { false };
    std::atomic<bool> pausedForTesting { false };
};

static AudioPageManager& pageManager()
{
    static AudioPageManager manager;
    return manager;
}

void PagedAudioSource::setWorkerPausedForTesting (bool paused) noexcept
{
    pageManager().setPausedForTesting (paused);
}

PagedAudioSource::PagedAudioSource (std::unique_ptr<juce::AudioFormatReader> r)
    : reader (std::move (r)),
      frames (reader != nullptr ? reader->lengthInSamples : 0),
      sampleRate (reader != nullptr ? reader->sampleRate : 44100.0)
{
    registeredWithManager = pageManager().registerSource (this);
}

PagedAudioSource::~PagedAudioSource()
{
    stopping.store (true, std::memory_order_release);
    if (registeredWithManager) pageManager().unregisterSource (this);
}

bool PagedAudioSource::pinPage (std::uint64_t pageIndex, Slot*& result) const noexcept
{
    auto& slot = const_cast<Slot&> (slots[(size_t) (pageIndex % kPageSlots)]);
    auto state = slot.guard.load (std::memory_order_acquire);
    while ((state & kWriterBit) == 0 && (state & kReaderMask) != kReaderMask)
    {
        if (slot.guard.compare_exchange_weak (state, state + 1, std::memory_order_acq_rel, std::memory_order_acquire))
        {
            if (slot.pageKey.load (std::memory_order_acquire) == pageIndex + 1)
            {
                result = &slot;
                return true;
            }
            slot.guard.fetch_sub (1, std::memory_order_release);
            return false;
        }
    }
    return false;
}

void PagedAudioSource::unpin (Slot* slot) const noexcept
{
    if (slot != nullptr) slot->guard.fetch_sub (1, std::memory_order_release);
}

bool PagedAudioSource::enqueue (std::uint64_t pageKey, std::uint64_t generation) const noexcept
{
    const auto pageIndex = pageKey - 1;
    auto& queued = queuedKeys[(size_t) (pageIndex % kPageSlots)];
    // The original enqueue already woke a worker. Repeated sample-level
    // misses for the same pending page must not keep notifying the scheduler.
    if (queued.load (std::memory_order_acquire) == pageKey) return false;

    std::uint64_t empty = 0;
    if (! queued.compare_exchange_strong (empty, pageKey, std::memory_order_acq_rel))
        return false; // another page using this slot is already queued

    const auto w = writeIndex.load (std::memory_order_relaxed);
    const auto r = readIndex.load (std::memory_order_acquire);
    if (w - r >= kRequestCapacity)
    {
        queued.compare_exchange_strong (pageKey, 0, std::memory_order_release);
        return false;
    }
    requests[(size_t) (w % kRequestCapacity)] = { pageKey, generation };
    writeIndex.store (w + 1, std::memory_order_release);
    return true;
}

void PagedAudioSource::requestPage (std::uint64_t pageIndex) const noexcept
{
    const auto pageCount = (std::uint64_t) (frames / kPageFrames + (frames % kPageFrames != 0 ? 1 : 0));
    if (pageIndex >= pageCount || stopping.load (std::memory_order_acquire) || ! registeredWithManager) return;
    const auto key = pageIndex + 1;
    const auto& slot = slots[(size_t) (pageIndex % kPageSlots)];
    if (slot.pageKey.load (std::memory_order_acquire) == key || slot.failedKey.load (std::memory_order_acquire) == key) return;
    if (enqueue (key, requestGeneration.load (std::memory_order_acquire))) pageManager().wake();
}

bool PagedAudioSource::dequeue (Request& request) noexcept
{
    // Multiple process-wide workers may inspect this source. Keep dequeue serialised
    // on worker threads only; the audio-thread producer never takes this flag.
    if (dequeueLock.test_and_set (std::memory_order_acquire)) return false;
    const auto r = readIndex.load (std::memory_order_relaxed);
    if (r == writeIndex.load (std::memory_order_acquire))
    {
        dequeueLock.clear (std::memory_order_release);
        return false;
    }
    request = requests[(size_t) (r % kRequestCapacity)];
    readIndex.store (r + 1, std::memory_order_release);
    dequeueLock.clear (std::memory_order_release);
    return true;
}

void PagedAudioSource::decodePage (std::uint64_t pageKey, std::uint64_t generation) noexcept
{
    if (reader == nullptr || pageKey == 0 || generation != requestGeneration.load (std::memory_order_acquire)) return;
    const auto pageIndex = pageKey - 1;
    auto& slot = slots[(size_t) (pageIndex % kPageSlots)];
    if (slot.pageKey.load (std::memory_order_acquire) == pageKey) return;

    std::uint32_t empty = 0;
    if (! slot.guard.compare_exchange_strong (empty, kWriterBit, std::memory_order_acq_rel)) return;

    slot.pageKey.store (0, std::memory_order_relaxed);
    if (generation != requestGeneration.load (std::memory_order_acquire)) { slot.guard.store (0, std::memory_order_release); return; }
    slot.audio.clear();
    const auto start = (juce::int64) (pageIndex * (std::uint64_t) kPageFrames);
    const int count = (int) std::min<juce::int64> (kPageFrames, frames - start);
    bool ok = count > 0 && reader->read (&slot.audio, 0, count, start, true, reader->numChannels > 1);
    if (generation != requestGeneration.load (std::memory_order_acquire))
    {
        slot.pageKey.store (0, std::memory_order_relaxed);
        slot.guard.store (0, std::memory_order_release);
        return;
    }
    if (ok && reader->numChannels == 1)
        slot.audio.copyFrom (1, 0, slot.audio, 0, 0, count);

    if (ok)
    {
        slot.failedKey.store (0, std::memory_order_relaxed);
        slot.pageKey.store (pageKey, std::memory_order_release);
    }
    else
    {
        const auto previousFailure = slot.failedKey.exchange (pageKey, std::memory_order_acq_rel);
        if (previousFailure != pageKey) failedPages.fetch_add (1, std::memory_order_relaxed);
    }
    slot.guard.store (0, std::memory_order_release);
}

bool PagedAudioSource::serviceOneRequest() noexcept
{
    if (stopping.load (std::memory_order_acquire)) return false;
    bool expectedBusy = false;
    if (! decoding.compare_exchange_strong (expectedBusy, true, std::memory_order_acq_rel)) return false;

    Request request;
    const bool available = dequeue (request);
    if (available)
    {
        if (request.generation == requestGeneration.load (std::memory_order_acquire))
            decodePage (request.pageKey, request.generation);
        const auto pageIndex = request.pageKey - 1;
        auto& queued = queuedKeys[(size_t) (pageIndex % kPageSlots)];
        auto expectedKey = request.pageKey;
        queued.compare_exchange_strong (expectedKey, 0, std::memory_order_release);
    }
    decoding.store (false, std::memory_order_release);
    return available;
}

bool PagedAudioSource::primeStart (int timeoutMs, const std::function<bool()>& shouldAbort)
{
    if (frames <= 0 || timeoutMs < 0 || ! registeredWithManager) return false;
    const auto pageCount = (std::uint64_t) (frames / kPageFrames + (frames % kPageFrames != 0 ? 1 : 0));
    requestPage (0);
    if (pageCount > 1) requestPage (1);

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds (timeoutMs);
    for (;;)
    {
        if (shouldAbort && shouldAbort()) return false;
        const bool firstReady = slots[0].pageKey.load (std::memory_order_acquire) == 1;
        const bool secondReady = pageCount <= 1 || slots[1].pageKey.load (std::memory_order_acquire) == 2;
        if (firstReady && secondReady) return true;
        if (slots[0].failedKey.load (std::memory_order_acquire) == 1
            || (pageCount > 1 && slots[1].failedKey.load (std::memory_order_acquire) == 2))
            return false;
        if (std::chrono::steady_clock::now() >= deadline) return false;
        std::this_thread::sleep_for (std::chrono::milliseconds (1));
    }
}

bool PagedAudioSource::tryRead4 (juce::int64 firstFrame, double frameVelocity, float (&left)[4], float (&right)[4], bool primaryDemand) const noexcept
{
    for (int k = 0; k < 4; ++k) left[k] = right[k] = 0.0f;
    if (frames <= 0) return false;

    const auto maxFrame = std::numeric_limits<juce::int64>::max();
    const auto lastFrame = firstFrame > maxFrame - 3 ? maxFrame : firstFrame + 3;
    const auto validStart = std::max<juce::int64> (0, firstFrame);
    const auto validEnd = std::min<juce::int64> (frames - 1, lastFrame);
    if (validStart > validEnd) return true;

    const auto firstPage = (std::uint64_t) (validStart / kPageFrames);
    const auto lastPage = (std::uint64_t) (validEnd / kPageFrames);
    if (primaryDemand)
    {
        const auto previousDemand = lastDemandPage.exchange (firstPage, std::memory_order_relaxed);
        if (previousDemand != std::numeric_limits<std::uint64_t>::max()
            && (previousDemand > firstPage ? previousDemand - firstPage : firstPage - previousDemand) >= 8)
            requestGeneration.fetch_add (1, std::memory_order_acq_rel);
    }
    const auto pageCount = (std::uint64_t) (frames / kPageFrames + (frames % kPageFrames != 0 ? 1 : 0));

    // Prioritise the page needed for this interpolation window, then prefetch toward
    // the current platter velocity. The horizon is bounded to eight pages so an extreme
    // scratch gesture cannot flood the fixed request ring or evict the whole cache.
    requestPage (firstPage);
    if (lastPage != firstPage) requestPage (lastPage);
    const double velocity = std::isfinite (frameVelocity) ? frameVelocity : 1.0;
    const auto horizon = (juce::int64) std::clamp (std::abs (velocity) * 4096.0,
                                               (double) kPageFrames, (double) kPageFrames * 8.0);
    const juce::int64 targetFrame = velocity < 0.0
        ? (validStart > horizon ? validStart - horizon : 0)
        : (validStart > maxFrame - horizon ? frames - 1 : std::min (frames - 1, validStart + horizon));
    const auto targetPage = (std::uint64_t) (targetFrame / kPageFrames);
    requestPage (targetPage);
    if (targetPage > 0) requestPage (targetPage - 1);
    if (targetPage + 1 < pageCount) requestPage (targetPage + 1);

    Slot* firstSlot = nullptr;
    Slot* lastSlot = nullptr;
    if (! pinPage (firstPage, firstSlot)) return false;
    if (lastPage != firstPage && ! pinPage (lastPage, lastSlot))
    {
        unpin (firstSlot);
        return false;
    }
    if (lastPage == firstPage) lastSlot = firstSlot;

    const float* firstL = firstSlot->audio.getReadPointer (0);
    const float* firstR = firstSlot->audio.getReadPointer (1);
    const float* lastL = lastSlot->audio.getReadPointer (0);
    const float* lastR = lastSlot->audio.getReadPointer (1);
    for (int k = 0; k < 4; ++k)
    {
        if (firstFrame > maxFrame - k) continue;
        const auto frame = firstFrame + k;
        if (frame < 0 || frame >= frames) continue;
        const auto page = (std::uint64_t) (frame / kPageFrames);
        const int offset = (int) (frame % kPageFrames);
        if (page == firstPage) { left[k] = firstL[offset]; right[k] = firstR[offset]; }
        else if (page == lastPage) { left[k] = lastL[offset]; right[k] = lastR[offset]; }
        else { unpin (firstSlot); if (lastSlot != firstSlot) unpin (lastSlot); return false; }
    }

    unpin (firstSlot);
    if (lastSlot != firstSlot) unpin (lastSlot);
    return true;
}
}
