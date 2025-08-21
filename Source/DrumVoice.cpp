#include "DrumVoice.h"

std::atomic<uint64_t> DrumVoice::startCounterGen { 0 };

void DrumVoice::updatePanGains (float pan)
{
    // Equal-power pan: pan [-1..+1] -> theta [0..pi/2]
    const float t = juce::jlimit (-1.0f, 1.0f, pan);
    const float theta = juce::jmap (t, -1.0f, 1.0f, 0.0f, juce::MathConstants<float>::halfPi);
    panL = std::cos (theta);
    panR = std::sin (theta);
}

void DrumVoice::start (LoadedSamplePtr s, double hostSampleRate, int startOffsetInBlock, const VoiceParams& vp)
{
    sample = std::move (s);
    params = vp;
    hostRate = hostSampleRate;
    startOffset = juce::jmax (0, startOffsetInBlock);
    pos = 0.0;
    started = false;
    active = (sample != nullptr && sample->numFrames() > 0 && ! params.muted);

    // Resample increment = pitch * (sourceRate / hostRate)
    const double pitch = std::pow (2.0, (double) params.tuneSemitones / 12.0);
    inc = pitch * (sample->sampleRate / hostRate);

    // ADSR
    adsrParams.attack  = juce::jmax (0.0001f, params.attackMs  * 0.001f);
    adsrParams.decay   = juce::jmax (0.0001f, params.decayMs   * 0.001f);
    adsrParams.sustain = juce::jlimit (0.0f, 1.0f, params.sustain);
    adsrParams.release = juce::jmax (0.0001f, params.releaseMs * 0.001f);

    adsr.setSampleRate (hostRate);
    adsr.setParameters (adsrParams);

    updatePanGains (params.pan);

    globalStartCounter = ++startCounterGen;
}

float DrumVoice::render (juce::AudioBuffer<float>& out, int startSample, int numSamples)
{
    if (! active || sample == nullptr) return 0.0f;

    int nChOut = out.getNumChannels();
    const int nChSrc = sample->numChannels();
    const float* sL = sample->audio.getReadPointer (0);
    const float* sR = (nChSrc > 1 ? sample->audio.getReadPointer (1) : nullptr);

    float peak = 0.0f;

    // Defer start if offset > 0
    int offset = startOffset;
    if (! started)
    {
        if (offset >= numSamples)
        {
            startOffset -= numSamples;
            return 0.0f;
        }
        started = true;
        adsr.noteOn();
    }

    const int tinyFade = juce::jmax (1, params.tinyFadeSamples);

    for (int i = 0; i < numSamples; ++i)
    {
        // Out of bounds?
        const int si = (int) pos;
        if (si >= sample->numFrames())
        {
            adsr.noteOff();
            if (! adsr.isActive())
            {
                active = false;
                break;
            }
        }

        // Read with linear interpolation (mono or stereo)
        float inL = 0.0f, inR = 0.0f;
        if (si + 1 < sample->numFrames())
        {
            const float frac = (float) (pos - (double) si);
            const float aL = sL[si], bL = sL[si + 1];
            inL = lerp (aL, bL, frac);

            if (nChSrc > 1)
            {
                const float aR = sR[si], bR = sR[si + 1];
                inR = lerp (aR, bR, frac);
            }
            else inR = inL;
        }
        else
        {
            // Last sample: duplicate or zero
            inL = sL[juce::jmin (si, sample->numFrames() - 1)];
            inR = (nChSrc > 1 ? sR[juce::jmin (si, sample->numFrames() - 1)] : inL);
        }

        // Tiny click-free fade-in/out guard
        const int lifeSample = (int) ((started ? 0 : offset) + i);
        float fadeMul = 1.0f;
        if (lifeSample < tinyFade) fadeMul = (float) lifeSample / (float) tinyFade;

        const float env = adsr.getNextSample() * fadeMul;
        const float g = params.gainLinear * env;

        const float l = inL * g * panL;
        const float r = inR * g * panR;

        for (int ch = 0; ch < nChOut; ++ch)
        {
            float v = (ch == 0 ? l : r);
            out.addSample (ch, startSample + i, v);
            peak = juce::jmax (peak, std::abs (v));
        }

        pos += inc;
        if (! adsr.isActive() && (int) pos >= sample->numFrames())
        {
            active = false;
            break;
        }
    }

    return peak;
}
