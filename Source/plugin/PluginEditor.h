#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "Themes.h"

// A performance pad. Momentary: held while the mouse is down. With Latch on, a click toggles it.
class Pad : public juce::Component
{
public:
    std::function<void (bool)> onChange;
    juce::String label, sub;
    bool lit = false, waiting = false, isRoll = false;

    void setTheme (const Theme* th) { t = th; repaint(); }
    void setLatch (bool l) { latch = l; if (! l && held) release(); }
    bool isHeld() const { return held; }
    void release() { if (held) { held = false; if (onChange) onChange (false); repaint(); } }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    const Theme* t = nullptr;
    bool latch = false, held = false;
};

// All controls live in a fixed-size content component that is scaled to the window size.
// Left: the porthole, a drum that spins with the playback head (backwards on Reverse, slow on Half)
// and shows the last five seconds of input wrapped around it, the region being mangled lit up.
// Right: the eight trigger pads, the timing and stretch controls; along the bottom the roll,
// crush, filter and output sections.
class RinseCycleContent : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 1000, H = 640;

    explicit RinseCycleContent (RinseCycleProcessor&);
    ~RinseCycleContent() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        int param = 0;
        juce::String label;
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
    };
    struct Section { juce::String title; juce::Rectangle<int> bounds; };

    Knob* addKnob (int param, const char* label);
    void setupBox (juce::ComboBox&, int param, std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>&);
    void placeKnobs (std::initializer_list<Knob*>, juce::Rectangle<int> area, int size);
    void applyTheme (int index);
    void showPresetMenu();
    void savePresetDialog();
    void timerCallback() override;

    void drawBackground (juce::Graphics&);
    void drawSection (juce::Graphics&, const Section&);
    void drawPorthole (juce::Graphics&, juce::Rectangle<float>);
    void drawBeatLights (juce::Graphics&, juce::Rectangle<float>);
    void drawMeters (juce::Graphics&, juce::Rectangle<float>);

    RinseCycleProcessor& proc;
    RinseLookAndFeel lnf;
    std::vector<std::unique_ptr<Knob>> knobs;
    Knob *autoK, *speedK, *grainK, *decayK, *gateK, *pitchK, *bitsK, *rateK, *crushMixK, *freqK, *qK, *mixK, *outK;

    std::array<Pad, 8> pads;
    juce::ComboBox segBox, quantBox, themeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> segAttach, quantAttach;
    juce::ToggleButton filterButton, bypassButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> filterAttach, bypassAttach;
    juce::TextButton latchButton { "LATCH" };
    juce::TextButton presetButton, prevButton { "<" }, nextButton { ">" }, saveButton { "SAVE" };

    std::vector<Section> sections;
    juce::Rectangle<float> drumArea, beatArea, meterArea;
    juce::Image background;

    double drumAngle = 0;
    float inMeter = 0, outMeter = 0;
    int shownAction = 0;
    juce::String shownPreset;
    std::unique_ptr<juce::AlertWindow> saveWindow;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RinseCycleContent)
};

class RinseCycleEditor : public juce::AudioProcessorEditor
{
public:
    explicit RinseCycleEditor (RinseCycleProcessor&);
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }

private:
    RinseCycleProcessor& proc;
    RinseCycleContent content;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RinseCycleEditor)
};
