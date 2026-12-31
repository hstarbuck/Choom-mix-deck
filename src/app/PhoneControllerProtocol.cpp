#include "PhoneControllerProtocol.h"
#include <string>

namespace
{
bool reportFrameWriteFailure (std::size_t sent, std::size_t total, const juce::String& reason)
{
    juce::Logger::writeToLog ("[phone] Outbound frame write failed after "
        + juce::String ((juce::int64) sent) + "/" + juce::String ((juce::int64) total)
        + " bytes: " + reason);
    return false;
}
}

namespace choom
{
bool writePhoneControllerFrame (juce::StreamingSocket& socket,
                                const juce::String& json,
                                int maxChunkBytes)
{
    if (maxChunkBytes < 0)
        return reportFrameWriteFailure (0, 0, "invalid test chunk size");

    // Own the UTF-8 bytes for the entire send operation so buffer lifetime and
    // byte counts remain explicit across every partial socket write.
    std::string frame = json.toStdString();
    frame.push_back ('\n');

    std::size_t sent = 0;
    const auto startedAt = juce::Time::getMillisecondCounter();

    while (sent < frame.size())
    {
        if (! socket.isConnected())
            return reportFrameWriteFailure (sent, frame.size(), "socket disconnected");

        if (! socket.waitUntilReady (false, 50))
        {
            if (juce::Time::getMillisecondCounter() - startedAt >= 2000)
                return reportFrameWriteFailure (sent, frame.size(), "socket never became writable before 2-second deadline");
            continue;
        }

        const auto remaining = frame.size() - sent;
        const auto requested = maxChunkBytes > 0
            ? juce::jmin (remaining, (std::size_t) maxChunkBytes)
            : remaining;
        const int count = socket.write (frame.data() + sent, (int) requested);

        if (count < 0 || (std::size_t) count > requested)
            return reportFrameWriteFailure (sent, frame.size(),
                count < 0 ? "socket write returned an error" : "socket write exceeded requested byte count");

        if (count == 0)
        {
            if (juce::Time::getMillisecondCounter() - startedAt >= 2000)
                return reportFrameWriteFailure (sent, frame.size(), "socket write returned zero until 2-second deadline");
            continue;
        }

        sent += (std::size_t) count;
    }

    return true;
}
}
