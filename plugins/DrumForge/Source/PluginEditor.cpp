#include "PluginProcessor.h"
#include "PluginEditor.h"

DrumForgeAudioProcessorEditor::DrumForgeAudioProcessorEditor (DrumForgeAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setLookAndFeel (&customLookAndFeel);

    // 1. Global Header Dropdowns
    const juce::StringArray artists {
        "Masego (TrapHouseJazz)",
        "FKJ (Neo-Soul Live Loop)",
        "Bonobo (Organic Downtempo)",
        "Kiasmos (Hypnotic Pulse)",
        "Fisher (Tech House)",
        "Burial (Untrue 2-Step)",
        "Classic 909 (Chicago House)",
        "UK Garage (Club 2-Step)"
    };
    masterArtistBox.addItemList (artists, 1);
    masterArtistBox.setLookAndFeel (&customLookAndFeel);
    masterArtistBox.setTooltip ("Select Master Artist DNA to inspire all 4 Drum Lanes (Kick, Snare/Rim, Hats, Perc/Foley)");
    addAndMakeVisible (masterArtistBox);

    const juce::StringArray mapModes {
        "Ableton Drum Rack",
        "General MIDI Kit",
        "4-Pad Direct Note",
        "Volca Sample 2 (Multi)",
        "Volca Sample 2 (Single)"
    };
    drumMapBox.addItemList (mapModes, 1);
    drumMapBox.setLookAndFeel (&customLookAndFeel);
    drumMapBox.setTooltip ("MIDI Drum Map: Ableton 16-Pad, General MIDI, 4-Pad Direct, Korg Volca Sample 2 Multi-Ch (Ch 1..10 + CC7 Velocity) or Single-Ch (Notes 48..57)");
    addAndMakeVisible (drumMapBox);

    // 2. Global Header Action Buttons
    fullKitGenBtn.getProperties().set ("primary", true);
    fullKitGenBtn.setLookAndFeel (&customLookAndFeel);
    fullKitGenBtn.setTooltip ("Generate a complete, cohesive 4-Lane Artist Drum Kit Groove with locked Swing & Pocket");
    fullKitGenBtn.onClick = [this]()
    {
        audioProcessor.triggerGenerateFullKit (true);
        for (auto& s : strips)
            if (s != nullptr) s->repaint();
        repaint();
    };
    addAndMakeVisible (fullKitGenBtn);

    fillBtn.setLookAndFeel (&customLookAndFeel);
    fillBtn.setTooltip ("Inject an immediate Artist Signature Drum Fill / Turnaround across the 4 lanes");
    fillBtn.onClick = [this]()
    {
        audioProcessor.triggerArtistFill();
        for (auto& s : strips)
            if (s != nullptr) s->repaint();
        repaint();
    };
    addAndMakeVisible (fillBtn);

    evolve8BarBtn.setClickingTogglesState (true);
    evolve8BarBtn.setLookAndFeel (&customLookAndFeel);
    evolve8BarBtn.setTooltip ("Automatically evolve the groove across an 8-Bar phrase with Bar-4 turnaround & Bar-8 Artist Fill");
    addAndMakeVisible (evolve8BarBtn);

    runBtn.setClickingTogglesState (true);
    runBtn.setLookAndFeel (&customLookAndFeel);
    runBtn.setTooltip ("Free-Run internal clock so you can audition grooves even when Ableton transport is stopped");
    addAndMakeVisible (runBtn);

    previewBtn.setClickingTogglesState (true);
    previewBtn.setLookAndFeel (&customLookAndFeel);
    previewBtn.setTooltip ("Enable built-in 12-Voice Analog/Physical-Modeling Drum Synth for instant audio preview");
    addAndMakeVisible (previewBtn);

    dragMidiBtn.setLookAndFeel (&customLookAndFeel);
    dragMidiBtn.setTooltip ("Drag & Drop the entire 4-Lane 8-Bar Evolving Drum Groove as a MIDI Clip onto an Ableton Drum Rack!");
    dragMidiBtn.onClick = [this]()
    {
        auto tempFile = audioProcessor.exportKitToTempMidiFile (-1);
        if (tempFile.existsAsFile())
        {
            juce::StringArray files;
            files.add (tempFile.getFullPathName());
            performExternalDragDropOfFiles (files, true);
        }
    };
    addAndMakeVisible (dragMidiBtn);

    // 3. Global APVTS Attachments
    masterArtistAttach = std::make_unique<ComboAttachment>  (audioProcessor.apvts, "masterArtist", masterArtistBox);
    drumMapAttach      = std::make_unique<ComboAttachment>  (audioProcessor.apvts, "drumMapMode",  drumMapBox);
    evolve8BarAttach   = std::make_unique<ButtonAttachment> (audioProcessor.apvts, "evolve8Bar",   evolve8BarBtn);
    runAttach          = std::make_unique<ButtonAttachment> (audioProcessor.apvts, "autoPlay",     runBtn);
    previewAttach      = std::make_unique<ButtonAttachment> (audioProcessor.apvts, "previewDrums", previewBtn);

    // Trigger full kit generation when user changes Master Artist dropdown
    masterArtistBox.onChange = [this]()
    {
        if (isVisible())
        {
            audioProcessor.triggerGenerateFullKit (true);
            for (auto& s : strips)
                if (s != nullptr) s->repaint();
            repaint();
        }
    };

    drumMapBox.onChange = [this]()
    {
        audioProcessor.updatePlaybackSnapshot();
        const int modeIdx = drumMapBox.getSelectedId() - 1;
        if (modeIdx == static_cast<int> (DrumForge::DrumMapMode::VolcaSample2Multi)
            || modeIdx == static_cast<int> (DrumForge::DrumMapMode::VolcaSample2Single))
        {
            if (audioProcessor.autoRouteVolcaUsbIfDetected())
            {
                for (auto& s : strips)
                    if (s != nullptr) s->updateOutputDeviceList();
            }
        }
        for (auto& s : strips)
            if (s != nullptr) s->repaint();
        repaint();
    };

    // 4. The 4 Dedicated Horizontal Drum Sequence Lanes
    static const char* kStripTitles[DrumForge::kNumTracks] = {
        "LANE 1 : KICK & SUB",
        "LANE 2 : SNARE & RIM",
        "LANE 3 : HATS & RIDE",
        "LANE 4 : PERC & FOLEY"
    };

    for (int i = 0; i < DrumForge::kNumTracks; ++i)
    {
        strips[static_cast<size_t>(i)] = std::make_unique<DrumStripComponent> (
            audioProcessor, i, kStripTitles[i], customLookAndFeel);

        strips[static_cast<size_t>(i)]->onExpandToggled = [this]()
        {
            recalculateWindowHeight();
        };

        strips[static_cast<size_t>(i)]->onRequestDragLaneMidi = [this](int laneIdx)
        {
            auto tempFile = audioProcessor.exportKitToTempMidiFile (laneIdx);
            if (tempFile.existsAsFile())
            {
                juce::StringArray files;
                files.add (tempFile.getFullPathName());
                performExternalDragDropOfFiles (files, true);
            }
        };

        strips[static_cast<size_t>(i)]->onOutputDevicesChanged = [this]()
        {
            for (auto& s : strips)
                if (s != nullptr) s->updateOutputDeviceList();
        };

        addAndMakeVisible (*strips[static_cast<size_t>(i)]);
    }

    audioProcessor.hardwareSerial.onConnectionStatusChanged = [this](bool, const juce::String&)
    {
        juce::MessageManager::callAsync ([this]() { repaint(); });
    };

    addChildComponent (updateBadge);
    setSize (1180, 642);
    startTimerHz (60);
}

DrumForgeAudioProcessorEditor::~DrumForgeAudioProcessorEditor()
{
    audioProcessor.hardwareSerial.onConnectionStatusChanged = nullptr;
    stopTimer();
    setLookAndFeel (nullptr);
}

void DrumForgeAudioProcessorEditor::recalculateWindowHeight()
{
    int h = 76;
    for (auto& s : strips)
        h += (s != nullptr ? s->getStripHeight() : 128) + 7;
    h += 26; // footer
    setSize (getWidth(), h);
}

void DrumForgeAudioProcessorEditor::renderCachedShadows (int width, int height)
{
    using namespace OrageTheme;
    cachedBackground = juce::Image (juce::Image::ARGB, width, height, true);
    juce::Graphics g (cachedBackground);

    g.fillAll (BG_CHASSIS_DARK);

    auto cardArea = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (width), static_cast<float> (height)).reduced (6.0f);

    g.setColour (SHADOW_SOFT);
    g.fillRoundedRectangle (cardArea.translated (0.0f, 4.0f), 10.0f);

    juce::ColourGradient alGrad (ALUMINUM_LIGHT, 0.0f, cardArea.getY(),
                                 ALUMINUM_DARK,  0.0f, cardArea.getBottom(), false);
    alGrad.addColour (0.45, ALUMINUM_BASE);
    g.setGradientFill (alGrad);
    g.fillRoundedRectangle (cardArea, 8.0f);

    g.setColour (ALUMINUM_BEVEL);
    g.drawRoundedRectangle (cardArea, 8.0f, 1.2f);

    g.setColour (ALUMINUM_SPECULAR.withAlpha (0.75f));
    g.drawHorizontalLine (static_cast<int> (cardArea.getY() + 0.5f), cardArea.getX() + 8.0f, cardArea.getRight() - 8.0f);

    auto headR = juce::Rectangle<float> (16.0f, 10.0f, static_cast<float> (width - 32), 60.0f);
    g.setColour (PANEL_LINE.withAlpha (0.40f));
    g.drawRoundedRectangle (headR, 6.0f, 1.0f);

    auto headWell = headR.reduced (1.0f);
    g.setColour (ALUMINUM_BASE.darker (0.02f));
    g.fillRoundedRectangle (headWell, 5.0f);
}

void DrumForgeAudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace OrageTheme;

    if (cachedBackground.isValid())
        g.drawImageAt (cachedBackground, 0, 0);

    // 1. Brand Logo & Subtitle
    g.setColour (TEXT_DARK);
    g.setFont (getOrageLogoFont (25.0f));
    g.drawText ("DrumForge", 26, 13, 142, 26, juce::Justification::centredLeft, false);

    g.setColour (TEXT_LABEL);
    g.setFont (montserratItalic (10.0f));
    g.drawText ("4-Lane Artist Drum Generator", 28, 41, 142, 16, juce::Justification::centredLeft, false);

    // 2. Global Dropdown Labels
    g.setColour (TEXT_LABEL);
    g.setFont (montserratSemiBold (9.5f, 0.06f));
    g.drawText ("MASTER ARTIST DNA", masterArtistBox.getX(), 11, masterArtistBox.getWidth(), 15, juce::Justification::centredLeft);
    g.drawText ("MIDI DRUM MAP",     drumMapBox.getX(),      11, drumMapBox.getWidth(),      15, juce::Justification::centredLeft);

    // 3. Top Right: Warm Amber Power Jewel Lamp
    const float ledX = static_cast<float> (getWidth() - 38);
    const float ledY = 31.0f;
    const float ledR = 5.0f;
    drawJewelLed (g, ledX, ledY, ledR, AMBER_LED, AMBER_LED_BRIGHT, AMBER_LED_GLOW);

    g.setColour (TEXT_LABEL);
    g.setFont (montserratItalic (9.0f));
    g.drawText ("power", static_cast<int> (ledX - 24.0f), static_cast<int> (ledY + 8.0f), 48, 14, juce::Justification::centred);

    // 4. Footer Telemetry & Artist Groove Description
    const int footerY = getHeight() - 23;
    const double bpm = audioProcessor.getCurrentHostBpm();
    const bool isPlaying = audioProcessor.isTransportRunning();
    const int curBar = audioProcessor.getCurrentTransportBar() + 1;

    int masterIdx = 0;
    if (auto* pMaster = audioProcessor.apvts.getRawParameterValue ("masterArtist"))
        masterIdx = juce::jlimit (0, 7, static_cast<int> (pMaster->load()));
    const auto activeStyle = static_cast<DrumForge::ArtistStyle> (masterIdx);

    juce::String status = "Orage DrumForge v1.1 | Bar " + juce::String (curBar) + "/8 | "
                        + juce::String (bpm, 1) + " BPM (" + (isPlaying ? "RUNNING" : "STOPPED") + ") | "
                        + DrumForge::getArtistDescription (activeStyle);

    g.setColour (TEXT_LABEL);
    g.setFont (montserratSemiBold (9.5f, 0.02f));
    g.drawText (status, 18, footerY, getWidth() - 250, 18, juce::Justification::centredLeft, true);

    g.setColour (TEXT_LABEL);
    g.setFont (montserratSemiBold (9.5f, 0.03f));
    g.drawText ("LAST HIT: " + audioProcessor.getLastTriggeredDrumLabel(),
                getWidth() - 225, footerY, 207, 18, juce::Justification::centredRight, false);
}

void DrumForgeAudioProcessorEditor::resized()
{
    const int w = getWidth();
    const int h = getHeight();

    renderCachedShadows (w, h);

    // 1. Global Header Layout (headY = 28, headH = 23) — Verified Zero-Overlap Coordinates
    const int headY = 28;
    const int headH = 23;

    int x = 172;
    masterArtistBox.setBounds (x, headY, 164, headH);
    x += 169;

    drumMapBox.setBounds (x, headY, 168, headH);
    x += 173;

    fullKitGenBtn.setBounds (x, headY, 116, headH);
    x += 121;

    fillBtn.setBounds (x, headY, 90, headH);
    x += 95;

    evolve8BarBtn.setBounds (x, headY, 98, headH);
    x += 103;

    runBtn.setBounds (x, headY, 76, headH);
    x += 81;

    previewBtn.setBounds (x, headY, 96, headH);
    x += 101;

    dragMidiBtn.setBounds (x, headY, 104, headH);
    updateBadge.setBounds (w - 300, h - 22, 132, 19);

    // 2. 4 Horizontal Drum Strips
    int curY = 76;
    for (int i = 0; i < DrumForge::kNumTracks; ++i)
    {
        if (strips[static_cast<size_t>(i)] != nullptr)
        {
            const int stripH = strips[static_cast<size_t>(i)]->getStripHeight();
            strips[static_cast<size_t>(i)]->setBounds (16, curY, w - 32, stripH);
            curY += stripH + 7;
        }
    }
}

void DrumForgeAudioProcessorEditor::timerCallback()
{
    for (auto& s : strips)
    {
        if (s != nullptr)
            s->updatePlayheadAndState();
    }

    if (++deviceCheckCounter >= 60)
    {
        deviceCheckCounter = 0;
        for (auto& s : strips)
        {
            if (s != nullptr)
                s->updateOutputDeviceList();
        }
    }

    repaint (16, getHeight() - 25, getWidth() - 32, 24);
}
