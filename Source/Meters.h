#pragma once
#include <JuceHeader.h>

class SimplePeakMeter
{
public:
    void push (float v) noexcept { level = juce::jmax (level.load(), v); }
    // call periodically (e.g., each block) to decay
    void tick (float decay = 0.85f) noexcept
    {
        level = level * decay;
        if (level < 0.0001f) level = 0.0f;
    }
    float get() const noexcept { return level.load(); }

private:
    std::atomic<float> level { 0.0f };
};
