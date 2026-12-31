#include "PhoneControllerServer.h"
#include <cstring>

namespace choom
{
namespace
{
juce::var object()
{
    return juce::var (new juce::DynamicObject());
}

void set (juce::var& target, const juce::String& key, const juce::var& value)
{
    if (auto* o = target.getDynamicObject()) o->setProperty (juce::Identifier (key), value);
}

bool isAllowedPhoneAction (const juce::String& id)
{
    for (int d = 1; d <= kNumDecks; ++d)
    {
        const auto prefix = "deck" + juce::String (d) + ".";
        if (id == prefix + "play" || id == prefix + "cue"
            || id == prefix + "jog.touch" || id == prefix + "jog.wheel")
            return true;
        for (const auto* parameter : { "trim", "eqHigh", "eqMid", "eqLow", "fader" })
            if (id == "param:" + prefix + parameter) return true;
    }
    return id == "param:xf.pos" || id == "param:master.gain"
        || id == "param:hp.vol" || id == "param:hp.mix";
}

bool writeLine (juce::StreamingSocket& socket, const juce::String& line)
{
    const auto framed = line + "\n";
    const auto bytes = framed.toRawUTF8();
    const int length = (int) std::strlen (bytes);
    int sent = 0;
    // A short readiness timeout is not a failed connection. Keep waiting for the
    // socket to become writable, but impose a hard bound so a stalled phone cannot
    // hold the controller thread forever. Never abandon a partially sent JSON frame.
    const auto deadline = juce::Time::getMillisecondCounter() + 2000;
    while (sent < length)
    {
        if (! socket.isConnected()) return false;
        if (! socket.waitUntilReady (false, 50))
        {
            if (juce::Time::getMillisecondCounter() >= deadline) return false;
            continue;
        }
        const int count = socket.write (bytes + sent, length - sent);
        if (count < 0) return false;
        if (count == 0)
        {
            if (juce::Time::getMillisecondCounter() >= deadline) return false;
            continue;
        }
        sent += count;
    }
    return true;
}
}

PhoneControllerServer::PhoneControllerServer (AudioEngine& e, ActionRegistry& a,
                                               DeckController* d0, DeckController* d1)
    : juce::Thread ("CHOOM phone controller"),
      audio (e), registry (a), decks { d0, d1 },
      code (juce::String (100000 + juce::Random::getSystemRandom().nextInt (900000)))
{
    startThread();
}

PhoneControllerServer::~PhoneControllerServer()
{
    signalThreadShouldExit();
    listener.close(); // releases waitForNextConnection()
    {
        const juce::ScopedLock sl (activeSocketLock);
        if (activeSocket != nullptr) activeSocket->close();
    }
    // The socket close above is the cancellation signal. Do not destroy referenced
    // engine/deck state until the worker has definitely exited.
    stopThread (-1);
}

void PhoneControllerServer::run()
{
    if (! listener.createListener (tcpPort))
    {
        juce::Logger::writeToLog ("[phone] ERROR: could not listen on TCP port " + juce::String (tcpPort));
        listening.store (false, std::memory_order_release);
        return;
    }
    listening.store (true, std::memory_order_release);
    juce::Logger::writeToLog ("[phone] Controller listening on TCP port " + juce::String (tcpPort));
    while (! threadShouldExit())
    {
        std::unique_ptr<juce::StreamingSocket> client (listener.waitForNextConnection());
        if (threadShouldExit()) break;
        if (client != nullptr)
            serveClient (*client);
    }
    listening.store (false, std::memory_order_release);
}

void PhoneControllerServer::serveClient (juce::StreamingSocket& socket)
{
    {
        const juce::ScopedLock sl (activeSocketLock);
        activeSocket = &socket;
    }
    connected.store (true, std::memory_order_release);
    pairedState.store (false, std::memory_order_release);
    bool paired = false;
    juce::String pending;
    auto nextState = juce::Time::getMillisecondCounter();

    if (! writeLine (socket, "{\"type\":\"pair_required\",\"protocol\":1}"))
    {
        juce::Logger::writeToLog ("[phone] Failed to send pairing challenge");
        connected.store (false, std::memory_order_release);
        const juce::ScopedLock sl (activeSocketLock);
        activeSocket = nullptr;
        return;
    }
    juce::Logger::writeToLog ("[phone] Client connected; waiting for PIN");
    while (! threadShouldExit() && socket.isConnected())
    {
        if (socket.waitUntilReady (true, 20))
        {
            char bytes[4096];
            const int count = socket.read (bytes, (int) sizeof (bytes), false);
            if (count <= 0) break;
            pending += juce::String::fromUTF8 (bytes, count);
            if (pending.length() > 16384) break;
            int newline = pending.indexOfChar ('\n');
            while (newline >= 0)
            {
                const auto line = pending.substring (0, newline).trim();
                pending = pending.substring (newline + 1);
                if (line.isNotEmpty())
                {
                    const auto message = juce::JSON::parse (line);
                    // Never log raw payloads: the hello message contains the pairing PIN.
                    juce::Logger::writeToLog ("[phone] Received message type: "
                        + (message.isObject() ? message["type"].toString() : juce::String ("invalid")));
                    if (message.isObject())
                        handleMessage (message, paired, socket);
                }
                newline = pending.indexOfChar ('\n');
            }
        }

        const auto now = juce::Time::getMillisecondCounter();
        if (paired && now >= nextState)
        {
            if (! sendState (socket)) break;
            nextState = now + 50;
        }
    }
    // A dropped phone must never leave a held Cue or platter-touch state behind.
    if (paired) releaseMomentaryControls();
    pairedState.store (false, std::memory_order_release);
    connected.store (false, std::memory_order_release);
    {
        const juce::ScopedLock sl (activeSocketLock);
        activeSocket = nullptr;
    }
}

void PhoneControllerServer::releaseMomentaryControls()
{
    for (int d = 1; d <= kNumDecks; ++d)
        for (const auto* suffix : { "cue", "jog.touch" })
            if (const auto* action = registry.find ("deck" + juce::String (d) + "." + suffix))
                if (action->fn) action->fn (0.0f);
}

void PhoneControllerServer::handleMessage (const juce::var& message, bool& paired,
                                           juce::StreamingSocket& socket)
{
    const auto type = message["type"].toString();
    if (type == "hello")
    {
        paired = (int) message["protocol"] == 1 && message["pin"].toString() == code;
        pairedState.store (paired, std::memory_order_release);
        juce::Logger::writeToLog (paired
            ? "[phone] PIN accepted; controller paired"
            : "[phone] PIN rejected; controller not paired");
        if (! writeLine (socket, paired
            ? "{\"type\":\"paired\",\"protocol\":1}"
            : "{\"type\":\"pair_error\"}"))
            juce::Logger::writeToLog ("[phone] Failed to send PIN response");
        return;
    }
    if (! paired || type != "control") return;

    const auto actionId = message["action"].toString();
    const auto valueVar = message["value"];
    if (actionId.isEmpty() || ! valueVar.isDouble() && ! valueVar.isInt()) return;
    if (! isAllowedPhoneAction (actionId)) return;
    const auto* action = registry.find (actionId);
    if (action == nullptr || ! action->fn) return;

    float value = (float) (double) valueVar;
    if (! std::isfinite (value)) return;
    value = actionId.endsWith ("jog.wheel") ? clampv (value, -240.0f, 240.0f)
                                            : clampv (value, 0.0f, 1.0f);
    auto fn = action->fn;
    if (action->realtime)
        fn (value);
    else
        juce::MessageManager::callAsync ([fn = std::move (fn), value] { fn (value); });
}

bool PhoneControllerServer::sendState (juce::StreamingSocket& socket)
{
    auto state = object();
    set (state, "type", "state");
    auto params = object();
    for (int i = 0; i < audio.params.size(); ++i)
    {
        const auto& p = audio.params.at (i);
        set (params, p.id, p.getNorm());
    }
    set (state, "params", params);

    juce::Array<juce::var> deckStates;
    for (int d = 0; d < kNumDecks; ++d)
    {
        const auto& e = decks[d]->engine;
        auto deck = object();
        set (deck, "loaded", e.status.loaded.load (std::memory_order_acquire));
        set (deck, "playing", e.status.playing.load (std::memory_order_acquire));
        set (deck, "touched", e.status.touched.load (std::memory_order_acquire));
        set (deck, "position", e.status.pos.load (std::memory_order_acquire));
        set (deck, "duration", e.status.trackFrames.load (std::memory_order_acquire));
        set (deck, "sampleRate", e.status.trackSR.load (std::memory_order_acquire));
        set (deck, "bpm", e.effectiveBpm());
        set (deck, "pitch", e.pitch.load (std::memory_order_acquire));
        deckStates.add (deck);
    }
    set (state, "decks", juce::var (deckStates));
    // writeLine appends the one frame delimiter; do not append a second newline.
    return writeLine (socket, juce::JSON::toString (state));
}
}
