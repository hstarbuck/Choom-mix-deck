#pragma once
#include "AudioSource.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <limits>

namespace choom
{
/** Bounded, worker-decoded random-access source.
    The audio thread only pins already-published pages, copies four samples, and enqueues
    misses. Decoder access, page writes, allocation and thread shutdown stay off that thread. */
class PagedAudioSource final : public AudioSource
{
public:
    static constexpr int kPageFrames = 16384;
    static constexpr int kPageSlots = 32;
    static constexpr int kRequestCapacity = 128;
    static constexpr std::uint64_t kCacheBytes =
        (std::uint64_t) kPageFrames * 2u * sizeof (float) * (std::uint64_t) kPageSlots;

    explicit PagedAudioSource (std::unique_ptr<juce::AudioFormatReader> reader);
    ~PagedAudioSource() override;

    PagedAudioSource (const PagedAudioSource&) = delete;
    PagedAudioSource& operator= (const PagedAudioSource&) = delete;

    juce::int64 frameCount() const noexcept override { return frames; }
    double sourceSampleRate() const noexcept override { return sampleRate; }
    bool hasPermanentReadFailure() const noexcept override { return failedPages.load (std::memory_order_relaxed) > 0; }
    bool tryRead4 (juce::int64 firstFrame, double frameVelocity, float (&left)[4], float (&right)[4], bool primaryDemand = true) const noexcept override;
    bool isRegisteredWithManager() const noexcept { return registeredWithManager; }
    bool primeStart (int timeoutMs, const std::function<bool()>& shouldAbort = {}); // message/worker thread only; never call from the audio callback
    static void setWorkerPausedForTesting (bool paused) noexcept;

private:
    struct Slot
    {
        Slot() : audio (2, kPageFrames) {}
        juce::AudioBuffer<float> audio;
        std::atomic<std::uint32_t> guard { 0 }; // writer bit or reader pin count
        std::atomic<std::uint64_t> pageKey { 0 }; // page index + 1; zero means empty
        std::atomic<std::uint64_t> failedKey { 0 }; // decoder failures are not retried on every audio sample
    };
    struct Request { std::uint64_t pageKey = 0; std::uint64_t generation = 0; };

    static constexpr std::uint32_t kWriterBit = 0x80000000u;
    static constexpr std::uint32_t kReaderMask = 0x7fffffffu;

    bool pinPage (std::uint64_t pageIndex, Slot*& slot) const noexcept;
    void unpin (Slot* slot) const noexcept;
    void requestPage (std::uint64_t pageIndex) const noexcept;
    bool enqueue (std::uint64_t pageKey, std::uint64_t generation) const noexcept;
    bool dequeue (Request& request) noexcept;
    bool serviceOneRequest() noexcept;
    friend class AudioPageManager;
    void decodePage (std::uint64_t pageKey, std::uint64_t generation) noexcept;

    std::unique_ptr<juce::AudioFormatReader> reader; // shared manager workers serialize all reader access per source
    const juce::int64 frames;
    const double sampleRate;
    std::array<Slot, kPageSlots> slots;
    mutable std::array<std::atomic<std::uint64_t>, kPageSlots> queuedKeys {};
    mutable std::array<Request, kRequestCapacity> requests {};
    mutable std::atomic<std::uint64_t> writeIndex { 0 };
    mutable std::atomic<std::uint64_t> requestGeneration { 0 };
    mutable std::atomic<std::uint64_t> lastDemandPage { std::numeric_limits<std::uint64_t>::max() };
    std::atomic<std::uint64_t> readIndex { 0 };
    std::atomic_flag dequeueLock = ATOMIC_FLAG_INIT; // worker-side only; never touched by the audio callback
    std::atomic<bool> decoding { false };
    std::atomic<unsigned> activeJobs { 0 };
    std::atomic<bool> stopping { false };
    bool registeredWithManager = false;
    std::atomic<std::uint64_t> failedPages { 0 };
};
}
