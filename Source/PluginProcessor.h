#pragma once
#include <JuceHeader.h>
#include "SampleManager.h"
#include "PadEngine.h"
#include "Meters.h"

//==============================================================================

class VvunderdrumsAudioProcessor  : public juce::AudioProcessor
{
public:
    VvunderdrumsAudioProcessor();
    ~VvunderdrumsAudioProcessor() override;

    // AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    // Editor
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    // Info
    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    // Programs
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    // State
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ==== New API for editor ====
    juce::AudioProcessorValueTreeState& getAPVTS() { return apvts; }
    const juce::StringArray& getPadNames() const { return engine.getPadNames(); }
    float getPadMeter (int p) const { return engine.getPadMeter (p); }
    float getMasterMeter() const { return engine.getMasterMeter(); }

    // Trigger from GUI
    void enqueuePadTrigger (int padIndex, int velocity = 100);

    // Kit loading
    bool loadKitFromFolder (const juce::File& folder);
    bool loadKitFromState  (const juce::ValueTree& state);

private:
    // ===== Parameters =====
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // ===== Engine =====
    PadEngine engine;
    SampleManager sampleManager;

    // FIFO for GUI triggers -> audio thread
    struct Trigger { int pad = 0; int vel = 100; };
    juce::AbstractFifo triggerFifo { 128 };
    std::array<Trigger, 128> triggerBuffer;

    double currentSampleRate = 44100.0;

    // Helpers
    int noteToPad (int midiNote) const { return juce::jlimit (0, 15, midiNote - 36); }
    VoiceParams collectVoiceParams (int padIndex) const;
    float dbToLinear (float dB) const { return juce::Decibels::decibelsToGain (dB); }

    // State helpers
    juce::ValueTree buildEngineStateTree() const;
    void restoreFromEngineStateTree (const juce::ValueTree&);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VvunderdrumsAudioProcessor)
};
