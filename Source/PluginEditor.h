#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

// Simple vertical meter component
class SmallMeter : public juce::Component, private juce::Timer
{
public:
    SmallMeter (std::function<float()> src) : source (std::move (src)) { startTimerHz (30); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.fillAll (juce::Colours::black.withAlpha (0.6f));
        const float v = juce::jlimit (0.0f, 1.0f, level);
        auto h = r.getHeight() * v;
        g.setColour (juce::Colours::lime);
        g.fillRect (r.removeFromBottom (h));
    }
private:
    std::function<float()> source;
    float level = 0.0f;
    void timerCallback() override { level = source ? source() : 0.0f; repaint(); }
};

//==============================================================================

class VvunderdrumsAudioProcessorEditor  : public juce::AudioProcessorEditor,
                                          private juce::Button::Listener,
                                          private juce::Timer
{
public:
    VvunderdrumsAudioProcessorEditor (VvunderdrumsAudioProcessor&);
    ~VvunderdrumsAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    VvunderdrumsAudioProcessor& audioProcessor;

    // 4x4 pad grid
    juce::OwnedArray<juce::TextButton> padButtons;
    juce::OwnedArray<SmallMeter>       padMeters;

    // Right panel
    juce::TextButton loadButton { "Load Kit" };
    juce::Slider masterGain;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> masterGainAttach;

    // Per-pad parameter controls
    int selectedPad = 0;
    juce::Label selectedLabel;
    juce::ToggleButton muteToggle { "Mute" };
    juce::Slider padGain, padPan, padTune, padA, padD, padS, padR;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> aGain, aPan, aTune, aA, aD, aS, aR;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> aMute;

    // Helpers
    juce::String paramId (int pad, const juce::String& k) const
    { return juce::String::formatted ("p%02d_%s", pad, k.toRawUTF8()); }

    void buttonClicked (juce::Button* b) override;
    void timerCallback() override; // refresh pad labels when kit changes

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VvunderdrumsAudioProcessorEditor)
};
