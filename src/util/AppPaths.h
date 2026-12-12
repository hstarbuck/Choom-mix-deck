#pragma once
#include <juce_core/juce_core.h>
namespace choom
{
inline juce::File appDataDir()
{
    auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("CHOOM").getChildFile ("ChoomMixDeck");
    d.createDirectory();
    return d;
}
}
