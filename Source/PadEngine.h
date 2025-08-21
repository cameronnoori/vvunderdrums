#pragma once
#include <JuceHeader.h>
#include "SampleManager.h"
#include "DrumVoice.h"
#include "Meters.h"

// Lightweight, audio-thread rendering owner for voices & pad state
class PadEngine
{
public:
    PadEngine() = default;

    void prepare (double sr, int blockSize);
    void reset();

    void setKit (std::unique_ptr<KitData> newKit); // call while processing is suspended
    const KitData* getKit() const { return kit.get(); }

    // Trigger from MIDI or GUI (sample-accurate offset)
    void noteOn (int padIndex, int velocity, int sampleOffset, const VoiceParams& params);
    void noteOff (int padIndex); // currently unused for one-shots

    // Render & meters
    void render (juce::AudioBuffer<float>& out, int start, int num);
    float getPadMeter (int pad) const { return padMeters[(size_t) pad].get(); }
    float getMasterMeter() const { return masterMeter.get(); }
    const juce::StringArray& getPadNames() const { return padNames; }

    // Per-pad limits
    void setPadMaxVoices (int pad, int maxVoices) { maxVoicesPerPad[(size_t) pad] = juce::jmax (1, maxVoices); }

private:
    std::unique_ptr<KitData> kit;
    double sampleRate = 44100.0;
    juce::OwnedArray<DrumVoice> voices; // active voices
    juce::StringArray padNames;

    std::array<int, 16> maxVoicesPerPad { { 4,4,4,4, 4,4,4,4, 4,4,4,4, 4,4,4,4 } };

    std::array<SimplePeakMeter, 16> padMeters;
    SimplePeakMeter masterMeter;

    LoadedSamplePtr selectSample (int padIndex, int velocity, VelLayer& outLayer);
    void voiceStealIfNeeded (int padIndex); // newest wins -> stop oldest
};
