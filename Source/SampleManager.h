#pragma once
#include <JuceHeader.h>

// Velocity layer enum
enum class VelLayer { low = 0, mid, high };

// In-memory sample
struct LoadedSample
{
    juce::AudioBuffer<float> audio;  // mono or stereo preserved
    double sampleRate = 44100.0;
    juce::String fileUri;            // for state restore
    int numChannels() const { return audio.getNumChannels(); }
    int numFrames()   const { return audio.getNumSamples();  }
};
using LoadedSamplePtr = std::shared_ptr<LoadedSample>;

// Per-layer list + round-robin trackers
struct LayerBank
{
    juce::Array<LoadedSamplePtr> samples;
    int rrIndex = -1;
    int lastIndex = -1;

    bool empty() const { return samples.isEmpty(); }

    // Non-repeating RR: advance; if size==1, return 0
    int nextIndex()
    {
        auto n = samples.size();
        if (n <= 1) { lastIndex = 0; rrIndex = 0; return 0; }
        rrIndex = (rrIndex + 1) % n;
        if (rrIndex == lastIndex)
            rrIndex = (rrIndex + 1) % n;
        lastIndex = rrIndex;
        return rrIndex;
    }
};

// Per-pad container
struct PadKit
{
    juce::String name;
    LayerBank low, mid, high;
};

// Complete kit (16 pads)
struct KitData
{
    juce::String rootFolder;
    std::array<PadKit, 16> pads;
};

// Loads kits from disk into memory. No audio-thread use.
class SampleManager
{
public:
    SampleManager();

    // Scan and load a kit folder (Kits/MyKit/Pad00_.../low|mid|high/*.wav|aif)
    // Returns populated KitData on success.
    std::unique_ptr<KitData> loadKitFromFolder (const juce::File& kitFolder);

    // Rehydrate from saved state (URIs)
    std::unique_ptr<KitData> loadKitFromState (const juce::ValueTree& kitState);

    // Build a kit state ValueTree (URIs + names)
    static juce::ValueTree createKitStateTree (const KitData& kit);

private:
    juce::AudioFormatManager formatManager;

    void loadLayerFolder (const juce::File& layerDir, LayerBank& out);
    LoadedSamplePtr readFileToBuffer (const juce::File& f);

    static bool isPadDir (const juce::File& f, int& outPadIndex, juce::String& outName);
    static VelLayer guessLayerFromName (const juce::String& name);
    static juce::File maybeChild (const juce::File& parent, const juce::String& child);
};
