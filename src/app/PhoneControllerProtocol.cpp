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

    // Own the UTF-8 bytes for the entire send operation. Do not perform pointer
    // arithmetic on JUCE's character-pointer wrapper: the socket API counts bytes.
    std::string frame = json.toStdString();
    frame.push_back ('\n');

    std::size_t sent = 0;
    const auto deadline = juce::Time::getMillisecondCounter() + 2000;

    while (sent < frame.size())
    {
        if (! socket.isConnected())
            return false;

        if (! socket.waitUntilReady (false, 50))
        {
            if (juce::Time::getMillisecondCounter() >= deadline)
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
            if (juce::Time::getMillisecondCounter() >= deadline)
                return false;
            continue;
        }

        sent += (std::size_t) count;
    }

    return true;
}
}
