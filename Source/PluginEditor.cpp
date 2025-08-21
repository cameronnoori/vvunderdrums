#include "PluginEditor.h"
#include "PluginProcessor.h"
#include <memory> // for std::shared_ptr

//==============================================================================

VvunderdrumsAudioProcessorEditor::VvunderdrumsAudioProcessorEditor (VvunderdrumsAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setSize (880, 420);

    // 4x4 pads and meters
    for (int i = 0; i < 16; ++i)
    {
        auto* b = padButtons.add (new juce::TextButton());
        b->setButtonText (juce::String::formatted ("Pad%02d", i));
        b->addListener (this);
        addAndMakeVisible (b);

        auto* m = padMeters.add (new SmallMeter ([this, i]{ return audioProcessor.getPadMeter (i); }));
        addAndMakeVisible (m);
    }

    // Right panel: master + load
    addAndMakeVisible (loadButton);
    loadButton.onClick = [this]
    {
        auto chooser = std::make_shared<juce::FileChooser>("Select Kit Folder");
        auto flags = juce::FileBrowserComponent::openMode
                   | juce::FileBrowserComponent::canSelectDirectories;

        chooser->launchAsync (flags, [this, chooser](const juce::FileChooser& fc)
        {
            auto folder = fc.getResult();
            if (folder.isDirectory())
            {
                audioProcessor.loadKitFromFolder (folder); // suspends/unsuspends internally
                repaint();
            }
        });
    };

    masterGain.setSliderStyle (juce::Slider::LinearHorizontal);
    masterGain.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 20);
    addAndMakeVisible (masterGain);
    masterGainAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>
        (audioProcessor.getAPVTS(), "masterGain", masterGain);

    // Selected pad controls
    selectedLabel.setText ("Pad 00", juce::dontSendNotification);
    addAndMakeVisible (selectedLabel);

    addAndMakeVisible (muteToggle);

    auto setupKnob = [this](juce::Slider& s)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
        addAndMakeVisible (s);
    };
    setupKnob (padGain); padGain.setName ("Gain (dB)");
    setupKnob (padPan);  padPan.setName ("Pan");
    setupKnob (padTune); padTune.setName ("Tune");
    setupKnob (padA);    padA.setName ("A");
    setupKnob (padD);    padD.setName ("D");
    setupKnob (padS);    padS.setName ("S");
    setupKnob (padR);    padR.setName ("R");

    // Attach default selected pad 0
    aGain = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>
        (audioProcessor.getAPVTS(), paramId (selectedPad, "gain"), padGain);
    aPan  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>
        (audioProcessor.getAPVTS(), paramId (selectedPad, "pan"),  padPan);
    aTune = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>
        (audioProcessor.getAPVTS(), paramId (selectedPad, "tune"), padTune);
    aA    = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>
        (audioProcessor.getAPVTS(), paramId (selectedPad, "attack"), padA);
    aD    = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>
        (audioProcessor.getAPVTS(), paramId (selectedPad, "decay"),  padD);
    aS    = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>
        (audioProcessor.getAPVTS(), paramId (selectedPad, "sustain"),padS);
    aR    = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>
        (audioProcessor.getAPVTS(), paramId (selectedPad, "release"),padR);
    aMute = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>
        (audioProcessor.getAPVTS(), paramId (selectedPad, "mute"),   muteToggle);

    startTimerHz (4);
}

VvunderdrumsAudioProcessorEditor::~VvunderdrumsAudioProcessorEditor() = default;

void VvunderdrumsAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::darkslategrey);
    g.setColour (juce::Colours::white);
    g.setFont (16.0f);

    // Title
    g.drawFittedText ("VVunderdrums — 16 Pads (RR + Velocity Layers)", 12, 8, 520, 20, juce::Justification::left, 1);
}

void VvunderdrumsAudioProcessorEditor::resized()
{
    auto r = getLocalBounds().reduced (10);

    // Left: pads grid 4x4 (buttons) with small meters at right edge of each
    auto left = r.removeFromLeft ((int) (r.getWidth() * 0.62f));
    auto grid = left.reduced (10);
    const int cols = 4, rows = 4;
    const int cellW = grid.getWidth() / cols;
    const int cellH = grid.getHeight() / rows;

    for (int i = 0; i < 16; ++i)
    {
        const int cx = i % cols, cy = i / cols;
        juce::Rectangle<int> cell = { grid.getX() + cx * cellW, grid.getY() + cy * cellH, cellW, cellH };

        auto btnArea = cell.reduced (8);
        auto meterArea = btnArea.removeFromRight (8);
        padMeters[i]->setBounds (meterArea);
        padButtons[i]->setBounds (btnArea);
    }

    // Right panel
    auto right = r.removeFromRight (r.getWidth()); // leftover
    right.removeFromTop (30); // spacer
    loadButton.setBounds (right.removeFromTop (28).removeFromLeft (140));
    auto mgRow = right.removeFromTop (40);
    masterGain.setBounds (mgRow.withTrimmedLeft (0).withTrimmedRight (40));

    // Selected pad controls
    auto pane = right.reduced (10);
    selectedLabel.setBounds (pane.removeFromTop (20));
    muteToggle.setBounds (pane.removeFromTop (24));

    auto knobs = pane.removeFromTop (pane.getHeight());
    auto colW = knobs.getWidth() / 7;
    padGain.setBounds (knobs.removeFromLeft (colW).reduced (6));
    padPan .setBounds (knobs.removeFromLeft (colW).reduced (6));
    padTune.setBounds (knobs.removeFromLeft (colW).reduced (6));
    padA   .setBounds (knobs.removeFromLeft (colW).reduced (6));
    padD   .setBounds (knobs.removeFromLeft (colW).reduced (6));
    padS   .setBounds (knobs.removeFromLeft (colW).reduced (6));
    padR   .setBounds (knobs.removeFromLeft (colW).reduced (6));
}

void VvunderdrumsAudioProcessorEditor::buttonClicked (juce::Button* b)
{
    // Pad button: click -> select + audition
    for (int i = 0; i < padButtons.size(); ++i)
    {
        if (b == padButtons[i])
        {
            selectedPad = i;

            const auto nm  = audioProcessor.getPadNames()[i];
            const auto idx = juce::String::formatted ("%02d — ", i);
            selectedLabel.setText ("Pad " + idx + nm, juce::dontSendNotification);

            // Rebind attachments to selected pad
            aGain.reset(); aPan.reset(); aTune.reset(); aA.reset(); aD.reset(); aS.reset(); aR.reset(); aMute.reset();
            aGain = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>
                (audioProcessor.getAPVTS(), paramId (selectedPad, "gain"), padGain);
            aPan  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>
                (audioProcessor.getAPVTS(), paramId (selectedPad, "pan"),  padPan);
            aTune = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>
                (audioProcessor.getAPVTS(), paramId (selectedPad, "tune"), padTune);
            aA    = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>
                (audioProcessor.getAPVTS(), paramId (selectedPad, "attack"), padA);
            aD    = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>
                (audioProcessor.getAPVTS(), paramId (selectedPad, "decay"),  padD);
            aS    = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>
                (audioProcessor.getAPVTS(), paramId (selectedPad, "sustain"),padS);
            aR    = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>
                (audioProcessor.getAPVTS(), paramId (selectedPad, "release"),padR);
            aMute = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>
                (audioProcessor.getAPVTS(), paramId (selectedPad, "mute"),   muteToggle);

            // Audition at fixed velocity 100
            audioProcessor.enqueuePadTrigger (i, 100);
            break;
        }
    }
}

void VvunderdrumsAudioProcessorEditor::timerCallback()
{
    // Update pad labels (kit names)
    auto names = audioProcessor.getPadNames();
    for (int i = 0; i < padButtons.size(); ++i)
        padButtons[i]->setButtonText (names[i].isNotEmpty() ? names[i] : juce::String::formatted ("Pad%02d", i));
    repaint();
}
