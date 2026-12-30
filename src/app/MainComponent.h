#pragma once
#include <cstdint>
#include <juce_audio_devices/juce_audio_devices.h>
#include "../engine/AudioEngine.h"
#include "DeckController.h"
#include "ControlSurface.h"
#include "PhoneControllerServer.h"
#include "Shortcuts.h"
#include "../ui/LookAndFeel.h"
#include "../ui/DeckPanel.h"
#include "../ui/MixerPanel.h"
#include "../ui/FxPanel.h"
#include "../ui/LibraryPanel.h"
#include "../ui/WaveformView.h"
#include "../ui/LivingFieldView.h"
#include "../ui/AutoMixPanel.h"
#include "../engine/AutoMixCore.h"
#include "../ui/SettingsPanel.h"
#include "../ui/PanelHost.h"
#include "../util/AppPaths.h"

namespace choom
{
class MainComponent : public juce::Component, public juce::DragAndDropContainer, private juce::AudioIODeviceCallback, private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isDown) override;
    bool saveState();
    std::function<juce::String()> getWindowState; std::function<void (const juce::String&)> setWindowState;
    void restoreWindow();

private:
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override {}
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int nOut, int n, const juce::AudioIODeviceCallbackContext&) override;
    void timerCallback() override;
    void loadToDeck (int deck, const juce::File& f);
    void toggleRecord();
    void openSettings();
    void showShortcuts();
    void setFieldMode (bool enabled);
    void startAutoMix (const juce::String& crate, const juce::StringArray& sequence, int outBars, int inBars);
    void tickAutoMix();
    void autoMixHoldOrResume();
    void autoMixTakeover (const juce::String& changedParam = {});
    void autoMixNext();
    void autoMixStop();
    void autoMixPrimeNext();
    void autoMixStartIncoming();
    void autoMixBeginTransition();
    void autoMixReleaseToManual (int activeDeck, bool preserveTransition, const juce::String& changedParam = {});
    void loadState();
    void persist() { stateRevision.fetch_add (1, std::memory_order_release); }
    struct SilentClock : public juce::HighResolutionTimer
    {
        AudioEngine* e = nullptr; juce::AudioBuffer<float> buf { 4, 480 };
        void hiResTimerCallback() override { float* p[4] = { buf.getWritePointer (0), buf.getWritePointer (1), buf.getWritePointer (2), buf.getWritePointer (3) }; e->processBlock (p, 4, 480); }
    };

    ui::ChoomLookAndFeel laf;
    juce::AudioFormatManager formats;
    AudioEngine engine;
    juce::ThreadPool pool { 2 };
    Library library { appDataDir() };
    std::unique_ptr<DeckController> decks[kNumDecks];
    ActionRegistry actions;
    MidiMapper midi { actions };
    ShortcutMap shortcuts { actions };
    std::unique_ptr<ControlSurface> surface;
    std::unique_ptr<PhoneControllerServer> phoneController;
    juce::AudioDeviceManager deviceManager;
    SilentClock silent;

    std::unique_ptr<ui::DeckPanel> deckPanels[kNumDecks];
    std::unique_ptr<ui::WaveformView> waves[kNumDecks];
    std::unique_ptr<ui::OverviewView> overviews[kNumDecks];
    std::unique_ptr<ui::LivingFieldView> livingField;
    bool fieldMode = false;
    bool workspaceLayoutRestored = false;
    std::unique_ptr<ui::MixerPanel> mixer;
    std::unique_ptr<ui::FxPanel> fxPanel;
    std::unique_ptr<ui::LibraryPanel> libraryPanel;
    std::unique_ptr<ui::AutoMixPanel> autoMixPanel;
    // Hosts own presentation only; the audio/UI content objects above remain MainComponent-owned.
    std::unique_ptr<ui::PanelHost> panelHosts[10];
    AutoMixStateMachine autoMixState;
    AutoMixTransitionDefinition autoMixDefinition;
    juce::StringArray autoMixSequence;
    int autoMixTrackIndex = -1, autoMixTargetIndex = -1;
    int autoMixActiveDeck = 0, autoMixOutgoingDeck = 0, autoMixIncomingDeck = 1;
    bool autoMixInitialLoad = false, autoMixHeld = false, autoMixTransitionStarted = false;
    bool autoMixIncomingStarted = false, autoMixNextRequested = false, autoMixTempoMatched = false;
    bool autoMixLateWindowRecovery = false;
    std::uint32_t autoMixPrerollStartMs = 0;
    int autoMixAlignmentStableTicks = 0;
    float autoMixOriginalPitch[kNumDecks] = { 0.0f, 0.0f };
    float autoMixOriginalRange[kNumDecks] = { 0.0f, 0.0f };
    // A queued Play command is asynchronous. Only treat a stopped deck as a
    // manual pause after playback has actually been observed for that load.
    bool autoMixPlaybackObserved[kNumDecks] = { false, false };
    bool autoMixControlSnapshotValid = false;
    std::vector<float> autoMixControlSnapshot;
    juce::Label statusLabel, recTime, midiLabel, toast;
    juce::TextButton fieldBtn { "FIELD" }, recBtn { "REC" }, settingsBtn { "SETTINGS" }, keysBtn { "KEYS" }, folderBtn { "..." };
    juce::StringArray midiDevices;
    juce::File recDir { juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("CHOOM Recordings") };
    std::atomic<juce::uint64> stateRevision { 0 };
    juce::uint64 savedStateRevision = 0; // message-thread only
    int stateTicks = 0, toastTicks = 0;
    juce::int64 shownRecordingDropouts = 0; std::unique_ptr<juce::FileChooser> chooser;
    juce::Component::SafePointer<juce::DialogWindow> settingsWin;
    juce::String pendingWindowState;
    std::unique_ptr<juce::FileOutputStream> debugLog; int debugTick = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
}
