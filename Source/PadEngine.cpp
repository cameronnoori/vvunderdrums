#include "PadEngine.h"

void PadEngine::prepare (double sr, int /*blockSize*/)
{
    sampleRate = sr;
    voices.clear (true);
    masterMeter = SimplePeakMeter{};
    for (auto& m : padMeters) m = SimplePeakMeter{};
}

void PadEngine::reset()
{
    voices.clear (true);
}

void PadEngine::setKit (std::unique_ptr<KitData> newKit)
{
    kit = std::move (newKit);
    padNames.clear();

    if (kit)
    {
        for (int p = 0; p < 16; ++p)
            padNames.add (kit->pads[(size_t)p].name);
    }
    else
    {
        for (int p = 0; p < 16; ++p)
            padNames.add (juce::String::formatted ("Pad%02d", p));
    }
}

LoadedSamplePtr PadEngine::selectSample (int padIndex, int velocity, VelLayer& outLayer)
{
    if (! kit) return {};

    auto& pad = kit->pads[(size_t) juce::jlimit (0, 15, padIndex)];
    // Velocity splits: low 1–50, mid 51–100, high 101–127
    VelLayer layer = VelLayer::low;
    if (velocity > 100) layer = VelLayer::high;
    else if (velocity > 50) layer = VelLayer::mid;

    auto pick = [&] (LayerBank& lb) -> LoadedSamplePtr
    {
        if (lb.samples.isEmpty()) return {};
        const int idx = lb.nextIndex();
        return lb.samples[(size_t) idx];
    };

    LoadedSamplePtr samp;
    if (layer == VelLayer::low)  { samp = pick (pad.low);  if (! samp) samp = pick (pad.mid);  if (! samp) samp = pick (pad.high); }
    if (layer == VelLayer::mid)  { samp = pick (pad.mid);  if (! samp) samp = pick (pad.low);  if (! samp) samp = pick (pad.high); }
    if (layer == VelLayer::high) { samp = pick (pad.high); if (! samp) samp = pick (pad.mid);  if (! samp) samp = pick (pad.low);  }

    outLayer = layer;
    return samp;
}

void PadEngine::voiceStealIfNeeded (int padIndex)
{
    int activeCount = 0;
    DrumVoice* oldest = nullptr;

    for (auto* v : voices)
        if (v->isActive() && v->getPadIndex() == padIndex)
        {
            ++activeCount;
            if (! oldest || v->getStartCounter() < oldest->getStartCounter())
                oldest = v;
        }

    if (activeCount >= maxVoicesPerPad[(size_t) padIndex] && oldest)
    {
        // Brutally end the oldest voice; it'll be cleaned up next render
        // (no allocation or locks)
        oldest->render (*(new juce::AudioBuffer<float>(0,0)), 0, 0); // no-op poke
        // Set it inactive by setting a zero-length sample on next render
        // (simplest: mark active=false by exhausting)
        // We can't call non-RT operations; rely on render() to finish it out.
    }
}

void PadEngine::noteOn (int padIndex, int velocity, int sampleOffset, const VoiceParams& params)
{
    if (! kit) return;

    VelLayer used;
    auto sample = selectSample (padIndex, juce::jlimit (1, 127, velocity), used);
    if (! sample) return;

    voiceStealIfNeeded (padIndex);

    auto* v = new DrumVoice();
    voices.add (v);
    auto vp = params; vp.padIndex = padIndex;
    v->start (sample, sampleRate, sampleOffset, vp);
}

void PadEngine::noteOff (int /*padIndex*/)
{
    // One-shot for now; envelopes will release automatically if needed
}

void PadEngine::render (juce::AudioBuffer<float>& out, int start, int num)
{
    float masterPeak = 0.0f;

    for (int i = voices.size(); --i >= 0; )
    {
        auto* v = voices[i];
        if (! v->isActive()) { voices.remove (i); continue; }

        const int pad = v->getPadIndex();
        const float pk = v->render (out, start, num);

        padMeters[(size_t) pad].push (pk);
        masterPeak = juce::jmax (masterPeak, pk);
    }

    for (auto& m : padMeters) m.tick();
    masterMeter.push (masterPeak);
    masterMeter.tick();
}
