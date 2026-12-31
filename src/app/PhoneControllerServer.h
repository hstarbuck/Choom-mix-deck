#pragma once
#include "../engine/AudioEngine.h"
#include "../midi/MidiMapper.h"
#include "DeckController.h"

namespace choom
{
/** Local-LAN control endpoint for the separate CHOOM Controller Android app.
    Network work stays on this thread; audio playback never depends on the socket. */
class PhoneControllerServer final : private juce::Thread
{
public:
    static constexpr int tcpPort = 43821;
    PhoneControllerServer (AudioEngine&, ActionRegistry&, DeckController*, DeckController*,
                           int portNumber = tcpPort, juce::String bindAddress = {});
    ~PhoneControllerServer() override;

    juce::String pairingCode() const { return code; }
    bool isConnected() const noexcept { return connected.load (std::memory_order_acquire); }
    bool isListening() const noexcept { return listening.load (std::memory_order_acquire); }
    bool isPaired() const noexcept { return pairedState.load (std::memory_order_acquire); }
private:
    void run() override;
    void serveClient (juce::StreamingSocket&);
    void handleMessage (const juce::var&, bool& paired, juce::StreamingSocket&);
    bool sendState (juce::StreamingSocket&);
    void releaseMomentaryControls();

    AudioEngine& audio;
    ActionRegistry& registry;
    DeckController* decks[2];
    const int listenPort;
    const juce::String listenAddress;
    juce::StreamingSocket listener;
    juce::CriticalSection activeSocketLock;
    juce::StreamingSocket* activeSocket = nullptr; // guarded by activeSocketLock
    const juce::String code;
    std::atomic<bool> connected { false };
    std::atomic<bool> listening { false };
    std::atomic<bool> pairedState { false };
};
}
