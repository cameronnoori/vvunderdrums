#pragma once
#include <JuceHeader.h>
#include "SampleManager.h"

// Per-voice parameters (captured at trigger time)
struct VoiceParams
{
    float gainLinear = 1.0f; // includes pad gain
    float pan = 0.0f;        // -1..+1
    float tuneSemitones = 0.0f; // -12..+12
    float attackMs = 2.0f, decayMs = 60.0f, sustain = 0.75f, releaseMs = 60.0f;
    int   padIndex = -1;
    bool  muted = false;
    int   tinyFadeSamples = 8; // 5–10 samples
};

class DrumVoice
{
public:
    DrumVoice() = default;

    void start (LoadedSamplePtr sample,
                double hostSampleRate,
                int startOffsetInBlock,     // sample-accurate start
                const VoiceParams& params);

    // Renders into buffer; returns peak magnitude seen in this call
    float render (juce::AudioBuffer<float>& out, int startSample, int numSamples);

    bool isActive() const { return active; }
    int  getPadIndex() const { return params.padIndex; }
    uint64_t getStartCounter() const { return globalStartCounter; }

private:
    LoadedSamplePtr sample;
    VoiceParams params;
    juce::ADSR adsr;
    juce::ADSR::Parameters adsrParams;

    double hostRate = 44100.0;
    double pos = 0.0;      // fractional source index
    double inc = 1.0;      // resample increment
    bool   active = false;
    bool   started = false;
    int    startOffset = 0;

    float panL = 1.0f, panR = 1.0f;

    static std::atomic<uint64_t> startCounterGen;
    uint64_t globalStartCounter = 0;

    void updatePanGains (float pan);
    inline float lerp (float a, float b, float t) const { return a + t * (b - a); }
};
