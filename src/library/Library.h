#pragma once
#include "../engine/Common.h"
#include "../engine/TrackData.h"

namespace choom
{
struct MemCue { double frame = 0; juce::String label; };

struct TrackInfo
{
    juce::String path, title, artist, album;
    double duration = 0.0, bpm = 0.0, gridOffset = 0.0, sampleRate = 44100.0;
    int key = -1;
    juce::int64 size = 0, mtime = 0;
    bool analysed = false;
    double hot[kNumHotCues];
    juce::String hotLabel[kNumHotCues];
    juce::uint32 hotColour[kNumHotCues];
    double cue = 0.0;
    std::vector<MemCue> mem;
    juce::Time lastLoaded;
    TrackInfo() { for (int i = 0; i < kNumHotCues; ++i) { hot[i] = -1; hotColour[i] = 0; } }
    juce::File file() const { return juce::File (path); }
    bool cacheValid() const { auto f = file(); return analysed && f.existsAsFile() && f.getSize() == size && f.getLastModificationTime().toMilliseconds() == mtime; }
};

struct PreparedTrackInfo
{
    juce::String path, title, artist, album;
    double duration = 0.0, sampleRate = 44100.0;
    juce::int64 size = 0, mtime = 0;
};

struct Crate { juce::String name; juce::StringArray paths; };

/** Local track database: metadata, analysis cache, per-track cues, crates/playlists. Message-thread only. Stored as XML. */
class Library
{
public:
    explicit Library (juce::File dataDir);
    void load();
    bool save();
    const juce::String& loadWarning() const { return loadWarningMessage; }
    void markDirty() { dirty = true; }
    bool saveIfDirty() { return ! dirty || save(); }

    TrackInfo* find (const juce::String& path) const;
    TrackInfo& addOrUpdate (const juce::File& f, juce::AudioFormatManager& fm);
    int importFiles (const juce::Array<juce::File>& files, juce::AudioFormatManager& fm);
    int importFolder (const juce::File& dir, juce::AudioFormatManager& fm, bool recursive = true);
    void importPrepared (const std::vector<PreparedTrackInfo>& prepared); // message-thread-only commit of worker metadata
    void remove (const juce::String& path);
    void storeAnalysis (const juce::String& path, const Analysis& a, const juce::File& f);

    const std::vector<std::unique_ptr<TrackInfo>>& tracks() const { return items; }
    std::vector<Crate> crates;
    Crate* findCrate (const juce::String& name);
    juce::StringArray recent;   // most recently loaded, newest first
    void noteLoaded (const juce::String& path);
    static bool isAudioFile (const juce::File& f);

private:
    juce::File file;
    std::vector<std::unique_ptr<TrackInfo>> items;
    bool dirty = false;
    bool savingBlocked = false;
    juce::String loadWarningMessage;
};
}
