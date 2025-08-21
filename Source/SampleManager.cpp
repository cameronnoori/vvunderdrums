#include "SampleManager.h"

// ======= helpers =======
static bool hasAudioExtension (const juce::File& f)
{
    auto ext = f.getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".aif" || ext == ".aiff";
}

//==============================================================================

SampleManager::SampleManager()
{
    formatManager.registerBasicFormats(); // WAV/AIFF/FLAC/OGG as available
}

std::unique_ptr<KitData> SampleManager::loadKitFromFolder (const juce::File& kitFolder)
{
    if (! kitFolder.isDirectory())
        return {};

    auto kit = std::make_unique<KitData>();
    kit->rootFolder = kitFolder.getFullPathName();

    // Set default names
    for (int i = 0; i < 16; ++i)
        kit->pads[(size_t) i].name = juce::String::formatted ("Pad%02d", i);

    // Expect subfolders Pad00_*/Pad01_*/... with low/mid/high subfolders
    juce::Array<juce::File> subs;
    kitFolder.findChildFiles (subs, juce::File::findDirectories, false);

    for (auto& padDir : subs)
    {
        int padIndex = -1;
        juce::String padName;
        if (! isPadDir (padDir, padIndex, padName))
            continue;

        if (padIndex < 0 || padIndex > 15)
            continue;

        auto& pad = kit->pads[(size_t) padIndex];
        if (padName.isNotEmpty()) pad.name = padName;

        // Load three layer folders if present
        auto lowDir  = maybeChild (padDir, "low");
        auto midDir  = maybeChild (padDir, "mid");
        auto highDir = maybeChild (padDir, "high");

        if (lowDir .isDirectory())  loadLayerFolder (lowDir,  pad.low);
        if (midDir .isDirectory())  loadLayerFolder (midDir,  pad.mid);
        if (highDir.isDirectory())  loadLayerFolder (highDir, pad.high);
    }

    return kit;
}

std::unique_ptr<KitData> SampleManager::loadKitFromState (const juce::ValueTree& kitState)
{
    auto kit = std::make_unique<KitData>();
    kit->rootFolder = kitState.getProperty ("kitFolder").toString();

    auto padsTree = kitState.getChildWithName ("Pads");
    if (! padsTree.isValid())
        return kit;

    for (int i = 0; i < 16; ++i)
    {
        auto padTree = padsTree.getChildWithName (juce::String::formatted ("Pad%02d", i));
        if (! padTree.isValid())
            continue;

        auto& pad = kit->pads[(size_t) i];
        pad.name = padTree.getProperty ("name").toString();

        auto loadList = [this] (const juce::ValueTree& vt, LayerBank& out)
        {
            if (! vt.isValid()) return;
            const auto filesVar = vt.getProperty ("files");
            if (filesVar.isVoid()) return;

            if (auto* arr = filesVar.getArray())
            {
                for (const auto& v : *arr)
                {
                    auto uri = v.toString();
                    juce::File f (juce::URL (uri).getLocalFile());
                    if (f.existsAsFile() && hasAudioExtension (f))
                        if (auto s = readFileToBuffer (f))
                            out.samples.add (s);
                }
            }
        };

        loadList (padTree.getChildWithName ("low"),  pad.low);
        loadList (padTree.getChildWithName ("mid"),  pad.mid);
        loadList (padTree.getChildWithName ("high"), pad.high);
    }

    return kit;
}

juce::ValueTree SampleManager::createKitStateTree (const KitData& kit)
{
    juce::ValueTree root ("EngineState");
    root.setProperty ("kitFolder", kit.rootFolder, nullptr);

    juce::ValueTree pads ("Pads");

    for (int i = 0; i < 16; ++i)
    {
        const auto& pk = kit.pads[(size_t) i];
        juce::ValueTree padVT (juce::String::formatted ("Pad%02d", i));
        padVT.setProperty ("name", pk.name, nullptr);

        auto writeLayer = [] (const LayerBank& lb, const char* nm)
        {
            juce::ValueTree l (nm);
            juce::Array<juce::var> files;
            for (auto& sp : lb.samples)
                files.add (juce::URL (juce::File (sp->fileUri)).toString (false));
            l.setProperty ("files", files, nullptr);
            return l;
        };

        padVT.addChild (writeLayer (pk.low,  "low"),  -1, nullptr);
        padVT.addChild (writeLayer (pk.mid,  "mid"),  -1, nullptr);
        padVT.addChild (writeLayer (pk.high, "high"), -1, nullptr);

        pads.addChild (padVT, -1, nullptr);
    }

    root.addChild (pads, -1, nullptr);
    return root;
}

void SampleManager::loadLayerFolder (const juce::File& layerDir, LayerBank& out)
{
    juce::Array<juce::File> files;
    layerDir.findChildFiles (files, juce::File::findFiles, false);
    files.sort(); // alphabetical: 01.wav, 02.wav, ...

    for (auto& f : files)
    {
        if (! hasAudioExtension (f))
            continue;

        if (auto s = readFileToBuffer (f))
            out.samples.add (s);
    }
}

LoadedSamplePtr SampleManager::readFileToBuffer (const juce::File& f)
{
    std::unique_ptr<juce::AudioFormatReader> r (formatManager.createReaderFor (f));
    if (r == nullptr)
        return {};

    const int nCh   = (int) r->numChannels;
    const int nSamp = (int) r->lengthInSamples;
    if (nCh <= 0 || nSamp <= 0)
        return {};

    auto s = std::make_shared<LoadedSample>();
    s->audio.setSize (juce::jlimit (1, 2, nCh), nSamp);
    r->read (&s->audio, 0, nSamp, 0, true, true);
    s->sampleRate = r->sampleRate;
    s->fileUri    = f.getFullPathName();
    return s;
}

bool SampleManager::isPadDir (const juce::File& f, int& outPadIndex, juce::String& outName)
{
    outPadIndex = -1; outName = {};
    auto nm = f.getFileName();

    // Accept forms like "Pad00", "Pad00_Kick", "pad07_snare"
    if (nm.length() < 5) return false;
    auto prefix = nm.substring (0, 3).toLowerCase();
    if (prefix != "pad") return false;

    auto numText = nm.substring (3, 5);
    if (! numText.containsOnly ("0123456789")) return false;

    outPadIndex = numText.getIntValue();
    if (outPadIndex < 0 || outPadIndex > 15) return false;

    // Optional label after '_' becomes the pad name
    int underscore = nm.indexOfChar ('_');
    if (underscore >= 0 && underscore + 1 < nm.length())
        outName = nm.substring (underscore + 1);
    else
        outName = juce::String::formatted ("Pad%02d", outPadIndex);

    return true;
}

VelLayer SampleManager::guessLayerFromName (const juce::String& name)
{
    auto low  = name.containsIgnoreCase ("low");
    auto mid  = name.containsIgnoreCase ("mid");
    auto high = name.containsIgnoreCase ("high");
    if (high) return VelLayer::high;
    if (mid)  return VelLayer::mid;
    return VelLayer::low;
}

juce::File SampleManager::maybeChild (const juce::File& parent, const juce::String& child)
{
    return parent.getChildFile (child);
}
