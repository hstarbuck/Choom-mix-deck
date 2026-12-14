#pragma once
#include "DeckController.h"
#include "../midi/MidiMapper.h"

namespace choom
{
struct SurfaceHooks
{
    std::function<void (int)> loadSelected;
    std::function<void()> toggleRecord, openSettings, showShortcuts;
    std::atomic<float>* jogTicksPerRev = nullptr;
};

/** Registers every user-triggerable action (buttons, jog, params) so that MIDI mapping and keyboard shortcuts share one vocabulary. */
class ControlSurface
{
public:
    ControlSurface (ActionRegistry& reg, AudioEngine& e, DeckController* d0, DeckController* d1, SurfaceHooks hooks);
    void tick();                                   // ~30 Hz: releases auto-touched jog platters
    static bool isToggleParam (const Param& p);
private:
    struct JogState { juce::CriticalSection lock; double lastT = 0.0, lastScratchT = 0.0; };
    AudioEngine& audio; DeckController* decks[2]; SurfaceHooks hooks;
    std::shared_ptr<JogState> jog[2] { std::make_shared<JogState>(), std::make_shared<JogState>() };
};
}
