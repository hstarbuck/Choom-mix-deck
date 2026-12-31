#include "PhoneControllerProtocol.h"
#include <string>

namespace choom
{
bool writePhoneControllerFrame (juce::StreamingSocket& socket,
                                const juce::String& json,
                                int maxChunkBytes)
{
    if (maxChunkBytes < 0)
        return false;

    // Own the UTF-8 bytes for the entire send operation so buffer lifetime and
    // byte counts remain explicit across every partial socket write.
    std::string frame = json.toStdString();
    frame.push_back ('\n');

    std::size_t sent = 0;
    const auto startedAt = juce::Time::getMillisecondCounter();

    while (sent < frame.size())
    {
        if (! socket.isConnected())
            return false;

        if (! socket.waitUntilReady (false, 50))
        {
            if (juce::Time::getMillisecondCounter() - startedAt >= 2000)
                return false;
            continue;
        }

        const auto remaining = frame.size() - sent;
        const auto requested = maxChunkBytes > 0
            ? juce::jmin (remaining, (std::size_t) maxChunkBytes)
            : remaining;
        const int count = socket.write (frame.data() + sent, (int) requested);

        if (count < 0 || (std::size_t) count > requested)
            return false;

        if (count == 0)
        {
            if (juce::Time::getMillisecondCounter() - startedAt >= 2000)
                return false;
            continue;
        }

        sent += (std::size_t) count;
    }

    return true;
}
}
