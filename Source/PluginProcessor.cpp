#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================

VvunderdrumsAudioProcessor::VvunderdrumsAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
     : AudioProcessor (BusesProperties()
                     #if ! JucePlugin_IsMidiEffect
                      #if ! JucePlugin_IsSynth
                       .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      #endif
                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                     #endif
                       ),
       apvts (*this, nullptr, "PARAMS", createParameterLayout())
#endif
{
}

VvunderdrumsAudioProcessor::~VvunderdrumsAudioProcessor() = default;

//==============================================================================

const juce::String VvunderdrumsAudioProcessor::getName() const { return JucePlugin_Name; }

bool VvunderdrumsAudioProcessor::acceptsMidi() const { return true; }
bool VvunderdrumsAudioProcessor::producesMidi() const { return false; }
bool VvunderdrumsAudioProcessor::isMidiEffect() const { return false; }
double VvunderdrumsAudioProcessor::getTailLengthSeconds() const { return 0.0; }

int VvunderdrumsAudioProcessor::getNumPrograms() { return 1; }
int VvunderdrumsAudioProcessor::getCurrentProgram() { return 0; }
void VvunderdrumsAudioProcessor::setCurrentProgram (int) {}
const juce::String VvunderdrumsAudioProcessor::getProgramName (int) { return {}; }
void VvunderdrumsAudioProcessor::changeProgramName (int, const juce::String&) {}

//==============================================================================

void VvunderdrumsAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    engine.prepare (sampleRate, samplesPerBlock);
}

void VvunderdrumsAudioProcessor::releaseResources()
{
    engine.reset();
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool VvunderdrumsAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
  #if JucePlugin_IsMidiEffect
    juce::ignoreUnused (layouts);
    return true;
  #else
    auto main = layouts.getMainOutputChannelSet();
    if (main != juce::AudioChannelSet::mono() && main != juce::AudioChannelSet::stereo())
        return false;
   #if ! JucePlugin_IsSynth
    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;
   #endif
    return true;
  #endif
}
#endif

void VvunderdrumsAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const auto totalNumOutputChannels = getTotalNumOutputChannels();

   #if ! JucePlugin_IsSynth
    for (auto i = getTotalNumInputChannels(); i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, buffer.getNumSamples());
   #else
    for (int ch = 0; ch < totalNumOutputChannels; ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());
   #endif

    // --- Drain GUI triggers (single-slot FIFO is fine for clicks) ---
    int start1, size1, start2, size2;
    triggerFifo.prepareToRead (1, start1, size1, start2, size2);
    if (size1 > 0)
    {
        auto t = triggerBuffer[(size_t) start1];
        triggerFifo.finishedRead (size1);
        engine.noteOn (t.pad, t.vel, 0, collectVoiceParams (t.pad));
    }
    if (size2 > 0)
    {
        auto t = triggerBuffer[(size_t) start2];
        triggerFifo.finishedRead (size2);
        engine.noteOn (t.pad, t.vel, 0, collectVoiceParams (t.pad));
    }

    // --- Parse MIDI (sample-accurate start) ---
    for (const auto metadata : midi)
    {
        const auto msg = metadata.getMessage();
        if (msg.isNoteOn())
        {
            const int note = msg.getNoteNumber();
            if (note >= 36 && note <= 51)
            {
                const int pad = noteToPad (note);
                engine.noteOn (pad, (int) msg.getVelocity(), metadata.samplePosition, collectVoiceParams (pad));
            }
        }
    }

    // --- Render voices ---
    engine.render (buffer, 0, buffer.getNumSamples());

    // --- Master gain ---
    const float masterDb  = apvts.getRawParameterValue ("masterGain")->load();
    const float masterLin = juce::Decibels::decibelsToGain (masterDb);
    buffer.applyGain (masterLin);
}

//==============================================================================

bool VvunderdrumsAudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* VvunderdrumsAudioProcessor::createEditor()
{
    return new VvunderdrumsAudioProcessorEditor (*this);
}

//==============================================================================

void VvunderdrumsAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree root ("EngineState");
    root.addChild (apvts.copyState(), -1, nullptr);

    if (auto* kit = engine.getKit())
    {
        auto kitTree = SampleManager::createKitStateTree (*kit);
        root.addChild (kitTree.getChildWithName ("Pads"), -1, nullptr);
        root.setProperty ("kitFolder", kit->rootFolder, nullptr);
    }

    std::unique_ptr<juce::XmlElement> xml (root.createXml());
    copyXmlToBinary (*xml, destData);
}

void VvunderdrumsAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (! xml) return;

    juce::ValueTree root = juce::ValueTree::fromXml (*xml);
    if (! root.isValid()) return;

    auto paramsTree = root.getChildWithName (apvts.state.getType());
    if (paramsTree.isValid())
        apvts.replaceState (paramsTree);

    juce::ValueTree kitVT ("EngineState");
    kitVT.setProperty ("kitFolder", root.getProperty ("kitFolder"), nullptr);
    auto padsTree = root.getChildWithName ("Pads");
    if (padsTree.isValid())
        kitVT.addChild (padsTree.createCopy(), -1, nullptr);

    loadKitFromState (kitVT);
}

//==============================================================================

void VvunderdrumsAudioProcessor::enqueuePadTrigger (int padIndex, int velocity)
{
    int start1, size1, start2, size2;
    triggerFifo.prepareToWrite (1, start1, size1, start2, size2);
    if (size1 > 0)
    {
        triggerBuffer[(size_t) start1] = Trigger { padIndex, velocity };
        triggerFifo.finishedWrite (size1);
        return;
    }
    if (size2 > 0)
    {
        triggerBuffer[(size_t) start2] = Trigger { padIndex, velocity };
        triggerFifo.finishedWrite (size2);
        return;
    }
    // drop if full
}

VoiceParams VvunderdrumsAudioProcessor::collectVoiceParams (int padIndex) const
{
    auto id = [padIndex](const juce::String& key){ return juce::String::formatted ("p%02d_%s", padIndex, key.toRawUTF8()); };

    VoiceParams vp;
    const float padGainDb = apvts.getRawParameterValue (id("gain"))->load();
    vp.gainLinear    = juce::Decibels::decibelsToGain (padGainDb);
    vp.pan           = apvts.getRawParameterValue (id("pan"))->load();
    vp.tuneSemitones = apvts.getRawParameterValue (id("tune"))->load();
    vp.attackMs      = apvts.getRawParameterValue (id("attack"))->load();
    vp.decayMs       = apvts.getRawParameterValue (id("decay"))->load();
    vp.sustain       = apvts.getRawParameterValue (id("sustain"))->load();
    vp.releaseMs     = apvts.getRawParameterValue (id("release"))->load();
    vp.muted         = apvts.getRawParameterValue (id("mute"))->load() > 0.5f;
    return vp;
}

bool VvunderdrumsAudioProcessor::loadKitFromFolder (const juce::File& folder)
{
    if (! folder.isDirectory()) return false;
    suspendProcessing (true);
    auto kit = sampleManager.loadKitFromFolder (folder);
    engine.setKit (std::move (kit));
    suspendProcessing (false);
    return true;
}

bool VvunderdrumsAudioProcessor::loadKitFromState (const juce::ValueTree& state)
{
    suspendProcessing (true);
    auto kit = sampleManager.loadKitFromState (state);
    engine.setKit (std::move (kit));
    suspendProcessing (false);
    return true;
}

//==============================================================================
// Parameter layout

static auto mkFloat (const juce::String& id, const juce::String& name,
                     float min, float max, float def, float step = 0.01f)
{
    return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID (id, 1), name,
                juce::NormalisableRange<float> (min, max, step, 1.0f), def);
}
static auto mkBool (const juce::String& id, const juce::String& name, bool def)
{
    return std::make_unique<juce::AudioParameterBool> (juce::ParameterID (id, 1), name, def);
}

juce::AudioProcessorValueTreeState::ParameterLayout VvunderdrumsAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (mkFloat ("masterGain", "Master Gain (dB)", -24.0f, 12.0f, 0.0f, 0.01f));

    for (int p = 0; p < 16; ++p)
    {
        auto id = [p](const juce::String& key){ return juce::String::formatted ("p%02d_%s", p, key.toRawUTF8()); };

        params.push_back (mkFloat (id("gain"),   "Pad Gain (dB)", -24.0f, 12.0f, 0.0f));
        params.push_back (mkFloat (id("pan"),    "Pad Pan", -1.0f, 1.0f, 0.0f));
        params.push_back (mkFloat (id("tune"),   "Pad Tune (st)", -12.0f, 12.0f, 0.0f));
        params.push_back (mkBool  (id("mute"),   "Pad Mute", false));

        params.push_back (mkFloat (id("attack"),  "Attack (ms)", 0.1f, 2000.0f, 2.0f));
        params.push_back (mkFloat (id("decay"),   "Decay (ms)",  1.0f, 5000.0f, 60.0f));
        params.push_back (mkFloat (id("sustain"), "Sustain",     0.0f, 1.0f,    0.75f));
        params.push_back (mkFloat (id("release"), "Release (ms)",1.0f, 5000.0f, 60.0f));
    }

    return { params.begin(), params.end() };
}

//==============================================================================
// JUCE factory (required by all plugin wrappers: VST3, AU, Standalone)

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VvunderdrumsAudioProcessor();
}
