#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace choom::ui
{
/** Shared drag payload for moving tracks between Library, AutoMix and decks. */
inline juce::StringArray trackPathsFromDragDescription (const juce::var& description)
{
    const auto value = description.toString();
    juce::StringArray paths;
    if (value.startsWith ("choom-tracks:"))
        paths = juce::StringArray::fromLines (value.fromFirstOccurrenceOf ("choom-tracks:", false, false));
    else if (value.startsWith ("choom-track:"))
        paths.add (value.fromFirstOccurrenceOf ("choom-track:", false, false));
    paths.removeEmptyStrings();
    return paths;
}

inline juce::var makeTrackDragDescription (const juce::StringArray& paths)
{
    juce::StringArray valid;
    for (const auto& path : paths)
        if (path.isNotEmpty()) valid.addIfNotAlreadyThere (path);
    if (valid.isEmpty()) return {};
    if (valid.size() == 1) return "choom-track:" + valid[0];
    return "choom-tracks:" + valid.joinIntoString ("\n");
}
}
