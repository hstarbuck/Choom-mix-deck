#pragma once

#include <juce_core/juce_core.h>

namespace choom
{
// Writes one complete UTF-8 JSON line, including its single LF frame delimiter.
// maxChunkBytes is a deterministic test seam; production callers leave it at zero.
bool writePhoneControllerFrame (juce::StreamingSocket& socket,
                                const juce::String& json,
                                int maxChunkBytes = 0);
}
