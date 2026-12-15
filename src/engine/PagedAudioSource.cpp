#include "PagedAudioSource.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

namespace choom
{
PagedAudioSource::PagedAudioSource (std::unique_ptr<juce::AudioFormatReader> r)
    : reader (std::move (r)),
      frames (reader != nullptr ? reader->lengthInSamples : 0),
      sampleRate (reader != nullptr ? reader->sampleRate : 44100.0)
{
    worker = std::thread ([this] { workerLoop(); });
}

PagedAudioSource::~PagedAudioSource()
{
    stopping.store (true, std::memory_order_release);
    if (worker.joinable()) worker.join();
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
    if (queued.load (std::memory_order_acquire) == pageKey) return true;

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
    if (pageIndex >= pageCount) return;
    const auto key = pageIndex + 1;
    const auto& slot = slots[(size_t) (pageIndex % kPageSlots)];
    if (slot.pageKey.load (std::memory_order_acquire) == key || slot.failedKey.load (std::memory_order_acquire) == key) return;
    enqueue (key, requestGeneration.load (std::memory_order_acquire));
}

bool PagedAudioSource::dequeue (Request& request) noexcept
{
    const auto r = readIndex.load (std::memory_order_relaxed);
    if (r == writeIndex.load (std::memory_order_acquire)) return false;
    request = requests[(size_t) (r % kRequestCapacity)];
    readIndex.store (r + 1, std::memory_order_release);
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

void PagedAudioSource::workerLoop() noexcept
{
    while (! stopping.load (std::memory_order_acquire))
    {
        Request request;
        if (! dequeue (request))
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
            continue;
        }

        if (request.generation == requestGeneration.load (std::memory_order_acquire))
            decodePage (request.pageKey, request.generation);
        const auto pageIndex = request.pageKey - 1;
        auto& queued = queuedKeys[(size_t) (pageIndex % kPageSlots)];
        auto expected = request.pageKey;
        queued.compare_exchange_strong (expected, 0, std::memory_order_release);
    }
}

bool PagedAudioSource::primeStart (int timeoutMs)
{
    if (frames <= 0 || timeoutMs < 0) return false;
    const auto pageCount = (std::uint64_t) (frames / kPageFrames + (frames % kPageFrames != 0 ? 1 : 0));
    requestPage (0);
    if (pageCount > 1) requestPage (1);

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds (timeoutMs);
    for (;;)
    {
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
