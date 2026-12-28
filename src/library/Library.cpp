#include "Library.h"

namespace choom
{
Library::Library (juce::File dataDir) : file (dataDir.getChildFile ("library.xml")) {}

bool Library::isAudioFile (const juce::File& f)
{
    static const juce::StringArray exts { ".wav", ".aif", ".aiff", ".mp3", ".flac", ".ogg", ".oga" };
    return f.existsAsFile() && exts.contains (f.getFileExtension().toLowerCase());
}

TrackInfo* Library::find (const juce::String& path) const
{
    for (auto& t : items) if (t->path == path) return t.get();
    return nullptr;
}

TrackInfo& Library::addOrUpdate (const juce::File& f, juce::AudioFormatManager& fm)
{
    TrackInfo* t = find (f.getFullPathName());
    if (t == nullptr) { items.push_back (std::make_unique<TrackInfo>()); t = items.back().get(); t->path = f.getFullPathName(); }
    const bool changed = (t->size != f.getSize() || t->mtime != f.getLastModificationTime().toMilliseconds());
    if (changed || t->title.isEmpty())
    {
        auto tags = TrackData::readTags (f, fm);
        t->title = tags.title; t->artist = tags.artist; t->album = tags.album;
        if (std::unique_ptr<juce::AudioFormatReader> r { fm.createReaderFor (f) })
        { t->sampleRate = r->sampleRate; t->duration = r->sampleRate > 0 ? (double) r->lengthInSamples / r->sampleRate : 0.0; }
        if (changed) { t->analysed = false; t->bpm = 0; t->key = -1; }
        t->size = f.getSize(); t->mtime = f.getLastModificationTime().toMilliseconds();
    }
    dirty = true;
    return *t;
}

int Library::importFiles (const juce::Array<juce::File>& files, juce::AudioFormatManager& fm)
{
    int n = 0;
    for (auto& f : files) if (isAudioFile (f)) { addOrUpdate (f, fm); ++n; }
    save();
    return n;
}

int Library::importFolder (const juce::File& dir, juce::AudioFormatManager& fm, bool recursive)
{
    juce::Array<juce::File> found;
    dir.findChildFiles (found, juce::File::findFiles, recursive, "*");
    return importFiles (found, fm);
}

void Library::importPrepared (const std::vector<PreparedTrackInfo>& prepared)
{
    int imported = 0;
    for (const auto& p : prepared)
    {
        if (p.path.isEmpty()) continue;
        auto* t = find (p.path);
        if (t == nullptr)
        {
            items.push_back (std::make_unique<TrackInfo>());
            t = items.back().get();
            t->path = p.path;
        }

        const bool changed = (t->size != p.size || t->mtime != p.mtime);
        if (changed || t->title.isEmpty())
        {
            t->title = p.title.isNotEmpty() ? p.title : juce::File (p.path).getFileNameWithoutExtension();
            t->artist = p.artist;
            t->album = p.album;
            t->sampleRate = p.sampleRate > 0.0 ? p.sampleRate : 44100.0;
            t->duration = p.duration;
            if (changed) { t->analysed = false; t->bpm = 0.0; t->key = -1; }
            t->size = p.size;
            t->mtime = p.mtime;
        }
        ++imported;
    }
    if (imported > 0) dirty = true;
}

void Library::remove (const juce::String& path)
{
    items.erase (std::remove_if (items.begin(), items.end(), [&] (auto& t) { return t->path == path; }), items.end());
    for (auto& c : crates) c.paths.removeString (path);
    recent.removeString (path);
    dirty = true;
}

void Library::storeAnalysis (const juce::String& path, const Analysis& a, const juce::File& f)
{
    if (auto* t = find (path))
    {
        // An unsuccessful BPM estimate must never erase a manually entered or previously
        // verified tempo/grid. A valid key estimate may still be useful independently.
        if (a.valid)
        {
            t->analysed = true;
            t->bpm = a.bpm;
            t->gridOffset = a.gridOffsetSec;
        }
        if (a.key >= 0) t->key = a.key;
        // Only a valid BPM analysis certifies this file fingerprint for the analysis cache.
        if (a.valid)
        {
            t->size = f.getSize();
            t->mtime = f.getLastModificationTime().toMilliseconds();
        }
        dirty = true;
    }
}

Crate* Library::findCrate (const juce::String& name)
{
    for (auto& c : crates) if (c.name == name) return &c;
    return nullptr;
}

void Library::noteLoaded (const juce::String& path)
{
    recent.removeString (path); recent.insert (0, path);
    while (recent.size() > 30) recent.remove (recent.size() - 1);
    if (auto* t = find (path)) t->lastLoaded = juce::Time::getCurrentTime();
    dirty = true;
}

bool Library::save()
{
    if (savingBlocked) return false;
    juce::XmlElement root ("ChoomLibrary");
    root.setAttribute ("version", 1);
    for (auto& t : items)
    {
        auto* e = root.createNewChildElement ("Track");
        e->setAttribute ("path", t->path); e->setAttribute ("title", t->title); e->setAttribute ("artist", t->artist); e->setAttribute ("album", t->album);
        e->setAttribute ("duration", t->duration); e->setAttribute ("sr", t->sampleRate);
        e->setAttribute ("size", (juce::String) t->size); e->setAttribute ("mtime", (juce::String) t->mtime);
        e->setAttribute ("analysed", t->analysed ? 1 : 0); e->setAttribute ("bpm", t->bpm); e->setAttribute ("grid", t->gridOffset); e->setAttribute ("key", t->key);
        e->setAttribute ("cue", t->cue);
        for (int i = 0; i < kNumHotCues; ++i)
            if (t->hot[i] >= 0) { auto* h = e->createNewChildElement ("HotCue"); h->setAttribute ("i", i); h->setAttribute ("pos", t->hot[i]); h->setAttribute ("label", t->hotLabel[i]); h->setAttribute ("colour", (int) t->hotColour[i]); }
        for (auto& m : t->mem) { auto* h = e->createNewChildElement ("MemCue"); h->setAttribute ("pos", m.frame); h->setAttribute ("label", m.label); }
    }
    for (auto& c : crates)
    {
        auto* e = root.createNewChildElement ("Crate"); e->setAttribute ("name", c.name);
        for (auto& p : c.paths) e->createNewChildElement ("Item")->setAttribute ("path", p);
    }
    for (auto& r : recent) root.createNewChildElement ("Recent")->setAttribute ("path", r);
    // Write beside the destination, then replace it only after the complete XML has
    // been written and flushed. A failed write/replace leaves the previous library intact.
    if (file.getParentDirectory().createDirectory().failed()) return false;

    const auto temp = file.getSiblingFile (file.getFileName() + ".tmp-" + juce::Uuid().toString());
    std::unique_ptr<juce::FileOutputStream> stream (temp.createOutputStream());
    if (stream == nullptr) return false;

    root.writeTo (*stream);
    stream->flush();
    const bool writeSucceeded = stream->getStatus().wasOk();
    stream.reset();

    if (! writeSucceeded || ! temp.replaceFileIn (file))
    {
        temp.deleteFile();
        return false;
    }

    dirty = false;
    return true;
}

void Library::load()
{
    items.clear(); crates.clear(); recent.clear();
    loadWarningMessage.clear();
    savingBlocked = false;
    if (! file.existsAsFile()) return;
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName ("ChoomLibrary"))
    {
        const auto stamp = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S");
        auto backup = file.getSiblingFile (file.getFileName() + ".corrupt-" + stamp);
        int suffix = 1;
        while (backup.exists()) backup = file.getSiblingFile (file.getFileName() + ".corrupt-" + stamp + "-" + juce::String (suffix++));
        if (file.copyFileTo (backup))
            loadWarningMessage = "Library XML could not be read. A copy was saved as " + backup.getFullPathName() + ". The library will start empty.";
        else
        {
            savingBlocked = true;
            loadWarningMessage = "Library XML could not be read, and its backup could not be created. The original file is protected from overwrite: " + file.getFullPathName();
        }
        dirty = ! savingBlocked;
        return;
    }
    for (auto* e : xml->getChildIterator())
    {
        if (e->hasTagName ("Track"))
        {
            auto t = std::make_unique<TrackInfo>();
            t->path = e->getStringAttribute ("path"); t->title = e->getStringAttribute ("title"); t->artist = e->getStringAttribute ("artist"); t->album = e->getStringAttribute ("album");
            t->duration = e->getDoubleAttribute ("duration"); t->sampleRate = e->getDoubleAttribute ("sr", 44100.0);
            t->size = e->getStringAttribute ("size").getLargeIntValue(); t->mtime = e->getStringAttribute ("mtime").getLargeIntValue();
            t->analysed = e->getBoolAttribute ("analysed"); t->bpm = e->getDoubleAttribute ("bpm"); t->gridOffset = e->getDoubleAttribute ("grid"); t->key = e->getIntAttribute ("key", -1);
            t->cue = e->getDoubleAttribute ("cue");
            for (auto* h : e->getChildWithTagNameIterator ("HotCue"))
            { const int i = h->getIntAttribute ("i"); if (i >= 0 && i < kNumHotCues) { t->hot[i] = h->getDoubleAttribute ("pos", -1); t->hotLabel[i] = h->getStringAttribute ("label"); t->hotColour[i] = (juce::uint32) h->getIntAttribute ("colour"); } }
            for (auto* h : e->getChildWithTagNameIterator ("MemCue")) t->mem.push_back ({ h->getDoubleAttribute ("pos"), h->getStringAttribute ("label") });
            items.push_back (std::move (t));
        }
        else if (e->hasTagName ("Crate"))
        {
            Crate c; c.name = e->getStringAttribute ("name");
            for (auto* i : e->getChildWithTagNameIterator ("Item")) c.paths.add (i->getStringAttribute ("path"));
            crates.push_back (std::move (c));
        }
        else if (e->hasTagName ("Recent")) recent.add (e->getStringAttribute ("path"));
    }
}
}
