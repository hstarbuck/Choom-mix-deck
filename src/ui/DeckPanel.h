#pragma once
#include "Controls.h"
#include "JogWheel.h"
#include "../app/DeckController.h"

namespace choom::ui
{
/** Press-and-hold button (CUE, REV, BRAKE, hot-cue style) that reports down/up. */
class HoldButton : public juce::TextButton
{
public:
    std::function<void (bool)> onHold;
    void mouseDown (const juce::MouseEvent& e) override { setState (buttonDown); setToggleState (true, juce::dontSendNotification); if (onHold) onHold (true); juce::TextButton::mouseDown (e); }
    void mouseUp (const juce::MouseEvent& e) override { setToggleState (false, juce::dontSendNotification); if (onHold) onHold (false); juce::TextButton::mouseUp (e); }
    void clicked() override {}
};

class HotCuePad : public juce::Component
{
public:
    HotCuePad (DeckController& d, int i) : dc (d), idx (i) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    DeckController& dc; const int idx; bool held = false;
};

class SettingKnob : public juce::Component
{
public:
    SettingKnob (const juce::String& cap, double lo, double hi, double def, juce::Colour accent, std::function<void (double)> set, std::function<juce::String (double)> fmt);
    void resized() override { s.setBounds (getLocalBounds().withTrimmedBottom (13)); }
    void paint (juce::Graphics& g) override { drawCaption (g, getLocalBounds().removeFromBottom (13), caption); }
    juce::Slider s;
private:
    juce::String caption;
};

class DeckPanel : public juce::Component, public juce::DragAndDropTarget, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    DeckPanel (DeckController& d, AudioEngine& e);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override { if (bpmLabel.getBounds().contains (e.getPosition())) dc.tapTempo(); }   // tap the BPM readout to tap tempo
    // drag & drop
    bool isInterestedInDragSource (const SourceDetails& s) override { return s.description.toString().startsWith ("choom-track:"); }
    void itemDropped (const SourceDetails& s) override { dc.loadFile (juce::File (s.description.toString().fromFirstOccurrenceOf ("choom-track:", false, false))); hover = false; repaint(); }
    void itemDragEnter (const SourceDetails&) override { hover = true; repaint(); }
    void itemDragExit (const SourceDetails&) override { hover = false; repaint(); }
    bool isInterestedInFileDrag (const juce::StringArray& f) override { return f.size() > 0 && Library::isAudioFile (juce::File (f[0])); }
    void filesDropped (const juce::StringArray& f, int, int) override { dc.loadFile (juce::File (f[0])); hover = false; repaint(); }
    JogWheel jogWheel;
private:
    void timerCallback() override;
    void refreshTexts();
    DeckController& dc; DeckEngine& eng; AudioEngine& audio; const int idx;
    juce::Colour accent;
    juce::Label title, artist, keyLabel, bpmLabel, elapsed, remaining, pitchText, status;
    HoldButton cueBtn, revBtn, brakeBtn;
    juce::TextButton playBtn { "PLAY" }, syncBtn { "SYNC" }, quantBtn { "QUANT" }, rangeBtn { "+/-10%" };
    std::unique_ptr<ParamSlider> pitch;
    std::vector<std::unique_ptr<HotCuePad>> pads;
    juce::TextButton loopBtns[6], loopIn { "IN" }, loopOut { "OUT" }, reloop { "RELOOP" }, loopHalf { "1/2X" }, loopDouble { "2X" };
    juce::TextButton memSet { "MEM" }, memPrev { "<" }, memNext { ">" }, gridL { "<" }, gridR { ">" }, bpmHalf { "/2" }, bpmDouble { "x2" }, gridSet { "GRID" }, bendDown { "-" }, bendUp { "+" };
    std::unique_ptr<SettingKnob> sensKnob, inertiaKnob, brakeKnob;
    juce::TextButton vinylBtn { "VINYL" };
    juce::Rectangle<int> sectionHot, sectionLoop, sectionJog, sectionInfo;
    bool hover = false;
};
}
