#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "OrageTheme.h"

//==============================================================================
// DrumStripComponent: Modular Horizontal Drum Sequencer Lane
// Styled after the Orage Evolver / DaMA PulseForge Hardware Aesthetics
//==============================================================================
class DrumStripComponent : public juce::Component,
                           public juce::SettableTooltipClient
{
public:
    class SnapshotButton : public juce::TextButton, private juce::Timer
    {
    public:
        std::function<void()> onTriggerSave;
        std::function<void()> onTriggerRecall;
        std::function<bool()> checkHasSnapshot;

        SnapshotButton()
        {
            setTooltip ("Click: Recall saved pattern (or Save if empty)\nHold 1 sec / Shift+Click / Right-Click: Save / Overwrite memory snapshot");
        }

        ~SnapshotButton() override { stopTimer(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            pressTime = juce::Time::getMillisecondCounter();
            heldTriggered = false;
            juce::TextButton::mouseDown (e);
            startTimer (60);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            stopTimer();
            juce::TextButton::mouseUp (e);

            if (heldTriggered)
                return;

            if (e.mods.isShiftDown() || e.mods.isRightButtonDown() || e.mods.isAltDown())
            {
                if (onTriggerSave) onTriggerSave();
            }
            else
            {
                if (checkHasSnapshot && checkHasSnapshot())
                {
                    if (onTriggerRecall) onTriggerRecall();
                }
                else
                {
                    if (onTriggerSave) onTriggerSave();
                }
            }
        }

    private:
        void timerCallback() override
        {
            if (isMouseButtonDown() && !heldTriggered)
            {
                if (juce::Time::getMillisecondCounter() - pressTime >= 850)
                {
                    heldTriggered = true;
                    stopTimer();
                    if (onTriggerSave) onTriggerSave();
                }
            }
            else
            {
                stopTimer();
            }
        }

        uint32_t pressTime = 0;
        bool heldTriggered = false;
    };

    DrumStripComponent (DrumForgeAudioProcessor& proc, int tIndex,
                        const juce::String& defaultName,
                        OrageLookAndFeel& lookAndFeel)
        : processor (proc), trackIndex (tIndex), trackName (defaultName),
          customLnF (lookAndFeel)
    {
        setTooltip ("Drum Lane: Left-click step to toggle ON/OFF. Drag up/down or Scroll on a step to change Articulation (Main, Rim/OpenHat, Clap/Pedal, Ghost/Foley). Right-click step for full menu.");
        const juce::String prefix = "t" + juce::String (trackIndex) + "_";

        // 1. Mute Button
        muteBtn.setButtonText ("MUTE");
        muteBtn.setClickingTogglesState (true);
        muteBtn.setLookAndFeel (&customLnF);
        muteBtn.onClick = [this]()
        {
            processor.setTrackMuted (trackIndex, muteBtn.getToggleState());
        };
        addAndMakeVisible (muteBtn);

        // 2. Action Buttons (GENERATE, SAVE/RECALL, DRAG LANE, EXP +)
        genBtn.setButtonText ("GENERATE");
        genBtn.getProperties().set ("primary", true);
        genBtn.setLookAndFeel (&customLnF);
        genBtn.setTooltip ("Generate a new pattern for this drum lane inspired by the selected Artist");
        genBtn.onClick = [this]()
        {
            processor.triggerGenerateTrack (trackIndex, true);
            repaint();
        };
        addAndMakeVisible (genBtn);

        snapBtn.setButtonText (processor.hasTrackSnapshot (trackIndex) ? "RECALL [S]" : "SAVE");
        snapBtn.setLookAndFeel (&customLnF);
        snapBtn.onTriggerSave = [this]()
        {
            processor.triggerSaveTrackSnapshot (trackIndex);
            updateSnapshotButtonState();
            repaint();
        };
        snapBtn.onTriggerRecall = [this]()
        {
            processor.triggerRecallTrackSnapshot (trackIndex);
            updateSnapshotButtonState();
            repaint();
        };
        snapBtn.checkHasSnapshot = [this]()
        {
            return processor.hasTrackSnapshot (trackIndex);
        };
        addAndMakeVisible (snapBtn);

        dragLaneBtn.setButtonText ("DRAG LANE");
        dragLaneBtn.setLookAndFeel (&customLnF);
        dragLaneBtn.setTooltip ("Drag & Drop this single Drum Lane as an 8-Bar MIDI Clip into Ableton Live");
        dragLaneBtn.onClick = [this]()
        {
            if (onRequestDragLaneMidi)
                onRequestDragLaneMidi (trackIndex);
        };
        addAndMakeVisible (dragLaneBtn);

        expandBtn.setButtonText ("EXP +");
        expandBtn.setTooltip ("Toggle Expanded Drum Modifiers (Accent, Flam, Ratchet Rolls, Articulation, Velocity)");
        expandBtn.setClickingTogglesState (true);
        expandBtn.setLookAndFeel (&customLnF);
        expandBtn.onClick = [this]()
        {
            isExpanded = expandBtn.getToggleState();
            expandBtn.setButtonText (isExpanded ? "EXP -" : "EXP +");
            if (onExpandToggled)
                onExpandToggled();
        };
        addAndMakeVisible (expandBtn);

        // 3. Dropdowns (Artist Style, Drum Role, Steps, Hardware MIDI Output)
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
        artistBox.addItemList (artists, 1);
        artistBox.setLookAndFeel (&customLnF);
        artistBox.onChange = [this]()
        {
            const int id = artistBox.getSelectedId() - 1;
            if (id >= 0)
            {
                processor.setTrackArtist (trackIndex, static_cast<DrumForge::ArtistStyle> (id));
                processor.triggerGenerateTrack (trackIndex, false);
                repaint();
            }
        };
        addAndMakeVisible (artistBox);

        const juce::StringArray roles {
            "Kick & Sub", "Snare & Rim", "Hats & Ride", "Perc & Foley"
        };
        roleBox.addItemList (roles, 1);
        roleBox.setLookAndFeel (&customLnF);
        roleBox.onChange = [this]()
        {
            const int id = roleBox.getSelectedId() - 1;
            if (id >= 0)
            {
                processor.setTrackRole (trackIndex, static_cast<DrumForge::DrumRole> (id));
                processor.triggerGenerateTrack (trackIndex, false);
                repaint();
            }
        };
        addAndMakeVisible (roleBox);

        const juce::StringArray stepOptions { "4", "8", "16", "32" };
        stepsBox.addItemList (stepOptions, 1);
        stepsBox.setLookAndFeel (&customLnF);
        stepsBox.onChange = [this]()
        {
            const int id = stepsBox.getSelectedId();
            int n = 16;
            if (id == 1) n = 4;
            else if (id == 2) n = 8;
            else if (id == 3) n = 16;
            else if (id == 4) n = 32;

            processor.setTrackNumSteps (trackIndex, n);
            processor.triggerGenerateTrack (trackIndex, false);
            repaint();
        };
        addAndMakeVisible (stepsBox);

        outputBox.setLookAndFeel (&customLnF);
        outputBox.onChange = [this]()
        {
            const int id = outputBox.getSelectedId();
            juce::String selectedTarget = "DAW Only";
            if (id == 1)
                selectedTarget = "DAW Only";
            else if (id == 2)
                selectedTarget = "All USB Synths";
            else if (id >= 3)
                selectedTarget = outputBox.getText();

            processor.setTrackTargetHardwareMidi (trackIndex, selectedTarget);

            // Convenience for Korg Volca Sample 2 (via USB or MIDI-DIN):
            // When routing Lane 1 to a hardware MIDI port while in Volca mode (or selecting a "volca" device),
            // automatically route any other lanes still on "DAW Only" so the full 4-lane kit plays immediately!
            const auto mapMode = (processor.apvts.getRawParameterValue ("drumMapMode") != nullptr)
                ? static_cast<DrumForge::DrumMapMode> (
                      juce::jlimit (0, static_cast<int> (DrumForge::DrumMapMode::Count) - 1,
                                    static_cast<int> (processor.apvts.getRawParameterValue ("drumMapMode")->load())))
                : DrumForge::DrumMapMode::AbletonDrumRack;

            if (trackIndex == 0 && selectedTarget != "DAW Only"
                && (DrumForge::isVolcaMapMode (mapMode) || selectedTarget.containsIgnoreCase ("volca")))
            {
                bool routedOthers = false;
                for (int t = 1; t < DrumForge::kNumTracks; ++t)
                {
                    if (processor.getTrackTargetHardwareMidi (t) == "DAW Only")
                    {
                        processor.setTrackTargetHardwareMidi (t, selectedTarget);
                        routedOthers = true;
                    }
                }
                if (routedOthers && onOutputDevicesChanged)
                    onOutputDevicesChanged();
            }
        };
        addAndMakeVisible (outputBox);
        updateOutputDeviceList();

        // 4. 6 Tactile Knobs
        setupKnob (complexitySlider, "COMPLEXITY");
        complexitySlider.onValueChange = [this]()
        {
            processor.updateTrackComplexity (trackIndex, static_cast<float> (complexitySlider.getValue()));
            repaint();
        };
        setupKnob (swingSlider,      "SWING");
        setupKnob (humanizeSlider,   "HUMAN");
        setupKnob (baseNoteSlider,   "MIDI NOTE");
        setupKnob (chanSlider,       "MIDI CH");
        setupKnob (tempoRatioSlider, "RATIO");

        // 5. APVTS Attachments
        using SliderAttachment   = juce::AudioProcessorValueTreeState::SliderAttachment;
        using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
        using ButtonAttachment   = juce::AudioProcessorValueTreeState::ButtonAttachment;

        complexityAttach = std::make_unique<SliderAttachment>   (processor.apvts, prefix + "complexity",  complexitySlider);
        swingAttach      = std::make_unique<SliderAttachment>   (processor.apvts, prefix + "swing",       swingSlider);
        humanizeAttach   = std::make_unique<SliderAttachment>   (processor.apvts, prefix + "humanize",    humanizeSlider);
        baseNoteAttach   = std::make_unique<SliderAttachment>   (processor.apvts, prefix + "baseNote",    baseNoteSlider);
        chanAttach       = std::make_unique<SliderAttachment>   (processor.apvts, prefix + "midiChannel", chanSlider);
        tempoRatioAttach = std::make_unique<SliderAttachment>   (processor.apvts, prefix + "tempoRatio",  tempoRatioSlider);
        artistAttach     = std::make_unique<ComboBoxAttachment> (processor.apvts, prefix + "artist",      artistBox);
        roleAttach       = std::make_unique<ComboBoxAttachment> (processor.apvts, prefix + "role",        roleBox);
        stepsAttach      = std::make_unique<ComboBoxAttachment> (processor.apvts, prefix + "numSteps",    stepsBox);
        muteAttach       = std::make_unique<ButtonAttachment>   (processor.apvts, prefix + "muted",       muteBtn);

        // Display MIDI Note name (e.g. "C1:36") or Volca Sample 2 Part ("Part 1") in the knob badge!
        baseNoteSlider.textFromValueFunction = [this](double val)
        {
            const int n = static_cast<int> (std::round (val));
            const auto mapMode = (processor.apvts.getRawParameterValue ("drumMapMode") != nullptr)
                ? static_cast<DrumForge::DrumMapMode> (
                      juce::jlimit (0, static_cast<int> (DrumForge::DrumMapMode::Count) - 1,
                                    static_cast<int> (processor.apvts.getRawParameterValue ("drumMapMode")->load())))
                : DrumForge::DrumMapMode::AbletonDrumRack;

            if (DrumForge::isVolcaMapMode (mapMode))
            {
                const auto role = processor.getTrack (trackIndex).role;
                const int part = DrumForge::computeVolcaPartNumber (role, 0, n);
                return "Part " + juce::String (part);
            }
            return DrumForge::getMidiNoteName (n) + ":" + juce::String (n);
        };
        tempoRatioSlider.textFromValueFunction = [](double val)
        {
            return DrumForge::getTempoRatioName (static_cast<int> (std::round (val)));
        };
    }

    ~DrumStripComponent() override
    {
        muteBtn.setLookAndFeel (nullptr);
        genBtn.setLookAndFeel (nullptr);
        snapBtn.setLookAndFeel (nullptr);
        dragLaneBtn.setLookAndFeel (nullptr);
        expandBtn.setLookAndFeel (nullptr);
        artistBox.setLookAndFeel (nullptr);
        roleBox.setLookAndFeel (nullptr);
        stepsBox.setLookAndFeel (nullptr);
        outputBox.setLookAndFeel (nullptr);
        complexitySlider.setLookAndFeel (nullptr);
        swingSlider.setLookAndFeel (nullptr);
        humanizeSlider.setLookAndFeel (nullptr);
        baseNoteSlider.setLookAndFeel (nullptr);
        chanSlider.setLookAndFeel (nullptr);
        tempoRatioSlider.setLookAndFeel (nullptr);
    }

    std::function<void()> onExpandToggled;
    std::function<void(int)> onRequestDragLaneMidi;
    std::function<void()> onOutputDevicesChanged;

    int getStripHeight() const noexcept { return isExpanded ? 216 : 128; }

    void updateOutputDeviceList()
    {
        if (outputBox.isPopupActive())
            return;

        const juce::String currentTarget = processor.getTrackTargetHardwareMidi (trackIndex);
        outputBox.clear (juce::dontSendNotification);
        outputBox.addItem ("DAW Only", 1);
        outputBox.addItem ("All USB Synths", 2);

        auto hwDevices = processor.getAvailableHardwareMidiOuts();
        int selectedId = 1;
        if (currentTarget == "All USB Synths")
            selectedId = 2;

        for (int i = 0; i < hwDevices.size(); ++i)
        {
            const int itemId = 3 + i;
            outputBox.addItem (hwDevices[i], itemId);
            if (hwDevices[i] == currentTarget)
                selectedId = itemId;
        }

        outputBox.setSelectedId (selectedId, juce::dontSendNotification);
    }

    void updatePlayheadAndState()
    {
        const int curStep = processor.getTrackPlayStep (trackIndex);
        const int curBar  = processor.getCurrentTransportBar();
        const uint32_t curRev = processor.getPatternRevision();
        if (curStep != lastDrawnStep || curBar != lastDrawnBar
            || processor.isTransportRunning() != wasPlaying || curRev != lastDrawnRevision)
        {
            lastDrawnStep = curStep;
            lastDrawnBar  = curBar;
            wasPlaying    = processor.isTransportRunning();
            lastDrawnRevision = curRev;
            repaint();
        }
        updateSnapshotButtonState();
    }

    void updateSnapshotButtonState()
    {
        const bool hasSnap = processor.hasTrackSnapshot (trackIndex);
        const juce::String desiredText = hasSnap ? "RECALL [S]" : "SAVE";
        if (snapBtn.getButtonText() != desiredText)
        {
            snapBtn.setButtonText (desiredText);
            snapBtn.getProperties().set ("hasSnapshot", hasSnap);
            snapBtn.repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        using namespace OrageTheme;
        const auto bounds = getLocalBounds().toFloat();
        auto cardArea = bounds.reduced (2.0f);

        // 1. Soft drop shadow beneath strip
        g.setColour (juce::Colours::black.withAlpha (0.28f));
        g.fillRoundedRectangle (cardArea.translated (0.0f, 2.5f), 8.0f);

        // 2. Anodized Brushed Aluminum Gradient with Subtle Role Metallic Tint
        juce::Colour topAlum, midAlum, botAlum, bevelCol;

        if (trackIndex == 0) // Lane 1: KICK & SUB — Warm Satin Amber/Bronze Aluminum
        {
            topAlum  = juce::Colour (0xFFF6ECE0);
            midAlum  = juce::Colour (0xFFEBDECE);
            botAlum  = juce::Colour (0xFFD9C9B8);
            bevelCol = juce::Colour (0xFFBBA894);
        }
        else if (trackIndex == 1) // Lane 2: SNARE & RIM — Cool Satin Cobalt/Cyan Aluminum
        {
            topAlum  = juce::Colour (0xFFE5EEF5);
            midAlum  = juce::Colour (0xFFD3E2EC);
            botAlum  = juce::Colour (0xFFBFD2DE);
            bevelCol = juce::Colour (0xFF92A7B5);
        }
        else if (trackIndex == 2) // Lane 3: HATS & RIDE — Fresh Satin Sage/Emerald Aluminum
        {
            topAlum  = juce::Colour (0xFFE6EFE8);
            midAlum  = juce::Colour (0xFFD4E3D8);
            botAlum  = juce::Colour (0xFFC1D4C7);
            bevelCol = juce::Colour (0xFF92A999);
        }
        else // Lane 4: PERC & FOLEY — Rich Satin Amethyst/Rose Aluminum
        {
            topAlum  = juce::Colour (0xFFF2E8F5);
            midAlum  = juce::Colour (0xFFE3D5E8);
            botAlum  = juce::Colour (0xFFD0C0D8);
            bevelCol = juce::Colour (0xFFA995B2);
        }

        juce::ColourGradient cardGrad (topAlum, 0.0f, cardArea.getY(),
                                       botAlum, 0.0f, cardArea.getBottom(), false);
        cardGrad.addColour (0.45, midAlum);
        g.setGradientFill (cardGrad);
        g.fillRoundedRectangle (cardArea, 6.0f);

        g.setColour (bevelCol);
        g.drawRoundedRectangle (cardArea, 6.0f, 1.0f);

        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.drawHorizontalLine (static_cast<int> (cardArea.getY() + 0.5f), cardArea.getX() + 6.0f, cardArea.getRight() - 6.0f);

        // 3. Left Lane Badge Plate with Evolver Jewel LED
        auto badgeArea = juce::Rectangle<float> (cardArea.getX() + 10.0f, cardArea.getY() + 16.0f, 154.0f, 22.0f);
        g.setColour (juce::Colour (0xFF101114));
        g.fillRoundedRectangle (badgeArea, 3.0f);
        g.setColour (juce::Colour (0xFF3A3D44));
        g.drawRoundedRectangle (badgeArea, 3.0f, 1.0f);

        const float pipX = badgeArea.getX() + 11.0f;
        const float pipY = badgeArea.getCentreY();
        if (trackIndex == 0)
            drawJewelLed (g, pipX, pipY, 3.5f, AMBER_LED, AMBER_LED_BRIGHT, AMBER_LED_GLOW);
        else if (trackIndex == 1)
            drawJewelLed (g, pipX, pipY, 3.5f, BLUE_LED, BLUE_LED_BRIGHT, BLUE_LED_GLOW);
        else if (trackIndex == 2)
            drawJewelLed (g, pipX, pipY, 3.5f, juce::Colour (0xFF10B981), juce::Colour (0xFF6EE7B7), juce::Colour (0x5510B981));
        else
            drawJewelLed (g, pipX, pipY, 3.5f, juce::Colour (0xFFA855F7), juce::Colour (0xFFD8B4FE), juce::Colour (0x55A855F7));

        g.setColour (TEXT_BRIGHT);
        g.setFont (font (10.0f, true, 0.08f));
        g.drawText (trackName, static_cast<int> (badgeArea.getX() + 21.0f), static_cast<int> (badgeArea.getY()),
                    static_cast<int> (badgeArea.getWidth() - 24.0f), static_cast<int> (badgeArea.getHeight()),
                    juce::Justification::centredLeft, true);

        // 4. Row 1 Dropdown Silkscreen Labels
        g.setColour (TEXT_LABEL);
        g.setFont (montserratSemiBold (9.5f, 0.06f));
        g.drawText ("ARTIST STYLE", artistBox.getX(), static_cast<int> (cardArea.getY() + 2.0f), artistBox.getWidth(), 13, juce::Justification::centredLeft);
        g.drawText ("DRUM ROLE",    roleBox.getX(),   static_cast<int> (cardArea.getY() + 2.0f), roleBox.getWidth(),   13, juce::Justification::centredLeft);
        g.drawText ("STEPS",        stepsBox.getX(),  static_cast<int> (cardArea.getY() + 2.0f), stepsBox.getWidth(),  13, juce::Justification::centredLeft);
        g.drawText ("MIDI OUTPUT",  outputBox.getX(), static_cast<int> (cardArea.getY() + 2.0f), outputBox.getWidth(), 13, juce::Justification::centredLeft);

        // 5. Row 2: Knobs Macro Bay & Step Matrix Socket Bay
        const float frameY = cardArea.getY() + 42.0f;
        const float frameH = 78.0f;

        auto knobBay = juce::Rectangle<float> (cardArea.getX() + 10.0f, frameY, 376.0f, frameH);
        g.setColour (juce::Colour (0xFF000000).withAlpha (0.45f));
        g.drawRoundedRectangle (knobBay, 5.0f, 1.0f);

        const auto curMapMode = (processor.apvts.getRawParameterValue ("drumMapMode") != nullptr)
            ? static_cast<DrumForge::DrumMapMode> (
                  juce::jlimit (0, static_cast<int> (DrumForge::DrumMapMode::Count) - 1,
                                static_cast<int> (processor.apvts.getRawParameterValue ("drumMapMode")->load())))
            : DrumForge::DrumMapMode::AbletonDrumRack;
        const bool isVolca = DrumForge::isVolcaMapMode (curMapMode);

        const char* knobTitles[] = {
            "COMPLEXITY", "SWING", "HUMAN",
            isVolca ? "VOLCA PART" : "MIDI NOTE",
            "MIDI CH", "RATIO"
        };
        g.setColour (TEXT_DARK);
        int tkx = 16;
        for (int i = 0; i < 6; ++i)
        {
            const float fontSize = (i == 0 || i == 3) ? 9.0f : 9.8f;
            g.setFont (montserratSemiBold (fontSize, 0.04f));
            g.drawText (knobTitles[i], tkx - 2, static_cast<int> (frameY + 2.0f), 62, 12, juce::Justification::centred);
            tkx += 58 + 5;
        }

        auto matrixBay = juce::Rectangle<float> (cardArea.getX() + 392.0f, frameY, cardArea.getWidth() - 402.0f, frameH);
        g.setColour (juce::Colour (0xFF14161A));
        g.fillRoundedRectangle (matrixBay, 5.0f);
        g.setColour (juce::Colour (0xFF2E323A));
        g.drawRoundedRectangle (matrixBay, 5.0f, 1.0f);

        paintStepMatrix (g, cardArea);
    }

    void resized() override
    {
        const int w = getWidth();

        // Row 1: Header controls (topY = 18, btnH = 22)
        const int topY = 18;
        const int btnH = 22;
        int x = 170;

        muteBtn.setBounds (x, topY, 46, btnH);
        x += 52;

        artistBox.setBounds (x, topY, 178, btnH);
        x += 184;

        roleBox.setBounds (x, topY, 116, btnH);
        x += 122;

        stepsBox.setBounds (x, topY, 52, btnH);
        x += 58;

        outputBox.setBounds (x, topY, 120, btnH);
        x += 126;

        genBtn.setBounds (x, topY, 84, btnH);
        x += 90;

        snapBtn.setBounds (x, topY, 80, btnH);
        x += 86;

        dragLaneBtn.setBounds (x, topY, 84, btnH);

        expandBtn.setBounds (w - 86, topY, 72, btnH);

        // Row 2: 6 Tactile Knobs
        const int knobY = 56;
        const int knobW = 58;
        const int knobGap = 5;
        int kx = 16;

        juce::Slider* knobs[] = {
            &complexitySlider, &swingSlider, &humanizeSlider,
            &baseNoteSlider, &chanSlider, &tempoRatioSlider
        };

        for (int i = 0; i < 6; ++i)
        {
            knobs[i]->setBounds (kx, knobY, knobW, 62);
            kx += knobW + knobGap;
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (handleExpModifierClick (e.getPosition()))
            return;

        handleStepClick (e.getPosition(), e.mods.isRightButtonDown());
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (draggedVelStepIndex >= 0)
        {
            const int dy = dragStartVelY - e.y;
            const int newVel = juce::jlimit (1, 127, initialDragVel + dy * 2);
            applyStepEdit (draggedVelStepIndex, [newVel](DrumForge::DrumStepData& st)
            {
                st.velocity = newVel;
            });
            return;
        }

        if (draggedStepIndex >= 0)
        {
            const int dy = dragStartY - e.y;
            const int artDelta = dy / 14;
            if (artDelta != lastDragArtDelta)
            {
                lastDragArtDelta = artDelta;
                const int newArt = ((initialDragArt + artDelta) % 4 + 4) % 4;
                applyStepEdit (draggedStepIndex, [newArt](DrumForge::DrumStepData& st)
                {
                    st.articulation = newArt;
                });
            }
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        draggedStepIndex = -1;
        draggedVelStepIndex = -1;
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        const int s = getStepAtPoint (e.getPosition());
        if (s >= 0)
        {
            const int delta = (wheel.deltaY > 0.0f) ? 1 : ((wheel.deltaY < 0.0f) ? -1 : 0);
            if (delta != 0)
            {
                applyStepEdit (s, [delta](DrumForge::DrumStepData& st)
                {
                    st.articulation = ((st.articulation + delta) % 4 + 4) % 4;
                });
            }
        }
    }

private:
    DrumForgeAudioProcessor& processor;
    int trackIndex = 0;
    juce::String trackName;
    OrageLookAndFeel& customLnF;

    bool isExpanded = false;
    int lastDrawnStep = -1;
    int lastDrawnBar  = -1;
    bool wasPlaying   = false;
    uint32_t lastDrawnRevision = 0;

    int draggedStepIndex = -1;
    int dragStartY = 0;
    int initialDragArt = 0;
    int lastDragArtDelta = 0;

    int draggedVelStepIndex = -1;
    int dragStartVelY = 0;
    int initialDragVel = 100;

    juce::TextButton muteBtn;
    juce::TextButton genBtn;
    SnapshotButton   snapBtn;
    juce::TextButton dragLaneBtn;
    juce::TextButton expandBtn;
    juce::ComboBox   artistBox;
    juce::ComboBox   roleBox;
    juce::ComboBox   stepsBox;
    juce::ComboBox   outputBox;

    juce::Slider complexitySlider, swingSlider, humanizeSlider, baseNoteSlider, chanSlider, tempoRatioSlider;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>   complexityAttach, swingAttach, humanizeAttach, baseNoteAttach, chanAttach, tempoRatioAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> artistAttach, roleAttach, stepsAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>   muteAttach;

    void setupKnob (juce::Slider& s, const juce::String&)
    {
        s.setLookAndFeel (&customLnF);
        s.setSliderStyle (juce::Slider::RotaryVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.onDragEnd = [this]()
        {
            processor.updatePlaybackSnapshot();
            repaint();
        };
        addAndMakeVisible (s);
    }

    int getNumSteps() const noexcept
    {
        return processor.getTrackNumSteps (trackIndex);
    }

    // Helper: Read the currently visible step (respecting 8-Bar Evolve when running!)
    const DrumForge::DrumStepData& getDisplayedStep (const DrumForge::DrumTrackData& track, int stepIdx) const
    {
        const bool evolveOn = (processor.apvts.getRawParameterValue ("evolve8Bar") != nullptr)
                            ? (processor.apvts.getRawParameterValue ("evolve8Bar")->load() > 0.5f)
                            : true;
        if (evolveOn && getNumSteps() == 16 && processor.isTransportRunning())
        {
            const int bar = ((processor.getCurrentTransportBar() % 8) + 8) % 8;
            return track.pattern.phraseSteps[static_cast<size_t>(bar * 16 + (stepIdx % 16))];
        }
        return track.pattern.steps[static_cast<size_t>(stepIdx % DrumForge::kMaxSteps)];
    }

    // Helper: Apply a manual user step edit to both steps[] and phraseSteps[] across the 8 bars
    template <typename EditFn>
    void applyStepEdit (int stepIdx, EditFn&& fn)
    {
        if (stepIdx < 0 || stepIdx >= DrumForge::kMaxSteps)
            return;

        const juce::ScopedLock sl (processor.patternLock);
        auto& pat = processor.getTrack (trackIndex).pattern;
        fn (pat.steps[static_cast<size_t>(stepIdx)]);

        // Also propagate to the 8-bar phrase so manual user edits persist when 8-BAR EVOLVE is on
        if (stepIdx < 16)
        {
            for (int bar = 0; bar < 8; ++bar)
                fn (pat.phraseSteps[static_cast<size_t>(bar * 16 + stepIdx)]);
        }
        else if (stepIdx < 32)
        {
            for (int bar = 1; bar < 8; bar += 2)
                fn (pat.phraseSteps[static_cast<size_t>(bar * 16 + (stepIdx - 16))]);
        }

        processor.updatePlaybackSnapshot();
        repaint();
    }

    juce::Rectangle<float> getStepPadBounds (int stepIdx, juce::Rectangle<float> cardArea) const
    {
        const int nSteps = juce::jlimit (4, 32, getNumSteps());
        const float matrixX = cardArea.getX() + 398.0f;
        const float matrixY = cardArea.getY() + 56.0f;
        const float availW  = cardArea.getRight() - 14.0f - matrixX;
        const float padH    = 58.0f;

        const float padGap = (nSteps > 16) ? 2.0f : 3.5f;
        const float beatExtraGap = (nSteps > 16) ? 3.0f : 5.0f;
        const int numBeatGroups = juce::jmax (0, (nSteps / 4) - 1);
        const float totalGaps = (static_cast<float> (nSteps - 1) * padGap) + (static_cast<float> (numBeatGroups) * beatExtraGap);
        const float padW = juce::jmax (16.0f, (availW - totalGaps) / static_cast<float> (nSteps));

        const int beatGroups = stepIdx / 4;
        const float x = matrixX + static_cast<float> (stepIdx) * (padW + padGap) + static_cast<float> (beatGroups) * beatExtraGap;
        return { x, matrixY, padW, padH };
    }

    int getStepAtPoint (juce::Point<int> pt) const
    {
        const auto cardArea = getLocalBounds().toFloat().reduced (2.0f);
        const int nSteps = juce::jlimit (4, 32, getNumSteps());
        for (int i = 0; i < nSteps; ++i)
        {
            if (getStepPadBounds (i, cardArea).contains (pt.toFloat()))
                return i;
        }
        return -1;
    }

    bool handleExpModifierClick (juce::Point<int> pt)
    {
        if (!isExpanded)
            return false;

        const auto cardArea = getLocalBounds().toFloat().reduced (2.0f);
        const float expY = cardArea.getY() + 120.0f;
        if (pt.y < expY || pt.y > expY + 86.0f)
            return false;

        const int nSteps = juce::jlimit (4, 32, getNumSteps());
        for (int i = 0; i < nSteps; ++i)
        {
            auto pad = getStepPadBounds (i, cardArea);
            if (pt.x >= pad.getX() && pt.x <= pad.getRight())
            {
                if (pt.y >= expY && pt.y < expY + 16.0f)
                {
                    applyStepEdit (i, [](DrumForge::DrumStepData& st) { st.accent = !st.accent; });
                }
                else if (pt.y >= expY + 17.0f && pt.y < expY + 33.0f)
                {
                    applyStepEdit (i, [](DrumForge::DrumStepData& st) { st.flam = !st.flam; });
                }
                else if (pt.y >= expY + 34.0f && pt.y < expY + 50.0f)
                {
                    applyStepEdit (i, [](DrumForge::DrumStepData& st) { st.ratchet = (st.ratchet % 4) + 1; });
                }
                else if (pt.y >= expY + 51.0f && pt.y < expY + 67.0f)
                {
                    applyStepEdit (i, [](DrumForge::DrumStepData& st) { st.articulation = (st.articulation + 1) % 4; });
                }
                else if (pt.y >= expY + 68.0f && pt.y < expY + 86.0f)
                {
                    draggedVelStepIndex = i;
                    dragStartVelY = pt.y;
                    initialDragVel = getDisplayedStep (processor.getTrack (trackIndex), i).velocity;
                }
                return true;
            }
        }
        return false;
    }

    void handleStepClick (juce::Point<int> pt, bool isRightClick)
    {
        const int s = getStepAtPoint (pt);
        if (s < 0 || s >= DrumForge::kMaxSteps)
            return;

        const auto& track = processor.getTrack (trackIndex);
        const auto curStep = getDisplayedStep (track, s);

        if (isRightClick)
        {
            juce::PopupMenu menu;
            for (int a = 0; a < 4; ++a)
            {
                menu.addItem (1 + a, "Articulation: " + DrumForge::getArticulationFullName (track.role, a),
                              true, curStep.articulation == a);
            }
            menu.addSeparator();
            menu.addItem (10, "Toggle Accent (+Punch)", true, curStep.accent);
            menu.addItem (11, "Toggle Flam (Drummer Grace Note)", true, curStep.flam);
            menu.addSeparator();
            menu.addItem (12, "Roll / Ratchet: 1x (Single)", true, curStep.ratchet == 1);
            menu.addItem (13, "Roll / Ratchet: 2x (Double)", true, curStep.ratchet == 2);
            menu.addItem (14, "Roll / Ratchet: 3x (Triplet Roll)", true, curStep.ratchet == 3);
            menu.addItem (15, "Roll / Ratchet: 4x (32nd Burst)", true, curStep.ratchet == 4);

            menu.showMenuAsync (juce::PopupMenu::Options(), [this, s] (int result)
            {
                if (result == 0) return;
                applyStepEdit (s, [result](DrumForge::DrumStepData& st)
                {
                    st.active = true;
                    if (result >= 1 && result <= 4) st.articulation = result - 1;
                    else if (result == 10) st.accent = !st.accent;
                    else if (result == 11) st.flam = !st.flam;
                    else if (result >= 12 && result <= 15) st.ratchet = result - 11;
                });
            });
            return;
        }

        // Left-click: toggle active ON/OFF
        const bool newActive = !curStep.active;
        applyStepEdit (s, [newActive](DrumForge::DrumStepData& st)
        {
            st.active = newActive;
        });

        draggedStepIndex = s;
        dragStartY = pt.y;
        initialDragArt = curStep.articulation;
        lastDragArtDelta = 0;
    }

    void paintStepMatrix (juce::Graphics& g, juce::Rectangle<float> cardArea)
    {
        using namespace OrageTheme;
        const auto& track = processor.getTrack (trackIndex);
        const int curPlayStep = processor.getTrackPlayStep (trackIndex);
        const bool isPlaying  = processor.isTransportRunning();
        const int nSteps      = juce::jlimit (4, 32, getNumSteps());

        const auto mapMode = (processor.apvts.getRawParameterValue ("drumMapMode") != nullptr)
            ? static_cast<DrumForge::DrumMapMode> (
                  juce::jlimit (0, static_cast<int> (DrumForge::DrumMapMode::Count) - 1,
                                static_cast<int> (processor.apvts.getRawParameterValue ("drumMapMode")->load())))
            : DrumForge::DrumMapMode::AbletonDrumRack;

        const juce::String pfx = "t" + juce::String (trackIndex) + "_";
        const int laneBaseNote = (processor.apvts.getRawParameterValue (pfx + "baseNote") != nullptr)
            ? static_cast<int> (std::round (processor.apvts.getRawParameterValue (pfx + "baseNote")->load()))
            : track.baseMidiNote;

        for (int i = 0; i < nSteps; ++i)
        {
            auto pad = getStepPadBounds (i, cardArea);
            const auto& step = getDisplayedStep (track, i);
            const bool isPlayhead = isPlaying && (curPlayStep == i);

            // 1. Recessed Pad Socket
            g.setColour (juce::Colour (0xFF0E0F11));
            g.fillRoundedRectangle (pad, 4.0f);
            g.setColour (juce::Colour (0xFF26282D));
            g.drawRoundedRectangle (pad.reduced (0.5f), 4.0f, 1.0f);

            // 2. Step Pad Body
            if (step.active)
            {
                auto innerPill = pad.reduced (1.5f);
                const bool isGhostHit = (track.role == DrumForge::DrumRole::KickSub && step.articulation == 2)
                                     || (track.role == DrumForge::DrumRole::SnareRim && step.articulation == 3)
                                     || (step.velocity < 65);

                juce::Colour topCol = step.accent ? PAD_ACTIVE_ACCENT : (isGhostHit ? juce::Colour (0xFFD8DEE8) : PAD_ACTIVE);
                juce::Colour botCol = step.accent ? juce::Colour (0xFFEDE3D0) : (isGhostHit ? juce::Colour (0xFFBDC5D2) : juce::Colour (0xFFDFE2E6));

                juce::ColourGradient pillGrad (topCol, innerPill.getX(), innerPill.getY(),
                                               botCol, innerPill.getRight(), innerPill.getBottom(), false);
                g.setGradientFill (pillGrad);
                g.fillRoundedRectangle (innerPill, 3.5f);

                g.setColour (juce::Colours::white.withAlpha (0.60f));
                g.drawHorizontalLine (static_cast<int> (innerPill.getY() + 0.5f), innerPill.getX() + 2.0f, innerPill.getRight() - 2.0f);

                // Articulation Badge + Note Name (or Korg Volca Sample 2 Part 1..10!)
                const juce::String artBadge = DrumForge::getArticulationBadge (track.role, step.articulation);
                const int midiNote = DrumForge::computeDrumMidiNote (track.role, step.articulation, laneBaseNote, mapMode);
                juce::String noteStr;
                if (DrumForge::isVolcaMultiChannelMode (mapMode))
                {
                    const int part = DrumForge::computeVolcaPartNumber (track.role, step.articulation, laneBaseNote);
                    noteStr = "P" + juce::String (part);
                }
                else if (mapMode == DrumForge::DrumMapMode::VolcaSample2Single)
                {
                    const int part = DrumForge::computeVolcaPartNumber (track.role, step.articulation, laneBaseNote);
                    noteStr = (nSteps > 16) ? ("P" + juce::String (part)) : ("P" + juce::String (part) + ":" + juce::String (midiNote));
                }
                else
                {
                    noteStr = DrumForge::getMidiNoteName (midiNote);
                }

                g.setColour (TEXT_DARK);
                const float badgeFontSz = (nSteps > 16) ? 7.8f : 10.0f;
                g.setFont (montserratSemiBold (badgeFontSz, 0.01f));
                g.drawText (artBadge, innerPill.withHeight (innerPill.getHeight() * 0.58f).translated (0.0f, 4.0f),
                            juce::Justification::centred, false);

                g.setColour (TEXT_DARK.withAlpha (0.72f));
                g.setFont (montserratSemiBold ((nSteps > 16) ? 7.2f : 8.5f, 0.02f));
                g.drawText (noteStr, innerPill.withTop (innerPill.getY() + innerPill.getHeight() * 0.52f).withTrimmedBottom (4.0f),
                            juce::Justification::centred, false);

                // Bottom velocity bar inside pad
                const float velFrac = juce::jlimit (0.1f, 1.0f, static_cast<float> (step.velocity) / 127.0f);
                auto velBar = juce::Rectangle<float> (innerPill.getX() + 2.5f, innerPill.getBottom() - 3.5f,
                                                      (innerPill.getWidth() - 5.0f) * velFrac, 2.2f);
                g.setColour (step.accent ? AMBER_LED.darker (0.15f) : juce::Colour (0xFF1E2430));
                g.fillRoundedRectangle (velBar, 1.0f);

                // Accent Jewel Pip
                if (step.accent)
                {
                    g.setColour (AMBER_LED_GLOW);
                    g.fillEllipse (innerPill.getRight() - 7.5f, innerPill.getY() + 1.5f, 6.0f, 6.0f);
                    g.setColour (AMBER_LED);
                    g.fillEllipse (innerPill.getRight() - 6.0f, innerPill.getY() + 3.0f, 3.5f, 3.5f);
                }

                // Flam marker 'F'
                if (step.flam)
                {
                    g.setColour (TEXT_DARK.withAlpha (0.88f));
                    g.setFont (font (7.5f, true, 0.0f));
                    g.drawText ("FL", static_cast<int> (innerPill.getX() + 1.5f), static_cast<int> (innerPill.getY() + 1.0f), 13, 9, juce::Justification::centredLeft);
                }

                // Ratchet marker 'x2', 'x3', 'x4'
                if (step.ratchet > 1)
                {
                    g.setColour (TEXT_DARK.withAlpha (0.90f));
                    g.setFont (font (7.5f, true, 0.0f));
                    g.drawText ("x" + juce::String (step.ratchet),
                                static_cast<int> (innerPill.getRight() - 14.0f),
                                static_cast<int> (innerPill.getBottom() - 13.0f), 13, 9,
                                juce::Justification::centredRight);
                }
            }
            else
            {
                auto innerPill = pad.reduced (1.5f);
                g.setColour ((i % 4 == 0) ? PAD_OFF.brighter (0.06f) : PAD_OFF);
                g.fillRoundedRectangle (innerPill, 3.5f);

                g.setColour (juce::Colours::white.withAlpha ((i % 4 == 0) ? 0.28f : 0.14f));
                g.setFont (font (10.5f, false, 0.0f));
                g.drawText ("-", pad, juce::Justification::centred, false);
            }

            // 3. Step Number Label at Top
            g.setColour (isPlayhead ? AMBER_LED : ((i % 4 == 0) ? juce::Colours::white : juce::Colour (0xFFC8D0DC)));
            g.setFont (montserratSemiBold (10.5f, 0.04f));
            g.drawText (juce::String (i + 1), static_cast<int> (pad.getX()), static_cast<int> (pad.getY() - 14.0f),
                        static_cast<int> (pad.getWidth()), 13, juce::Justification::centred);

            // 4. Real-Time Playhead LED & Border
            if (isPlayhead)
            {
                g.setColour (AMBER_LED);
                g.drawRoundedRectangle (pad.expanded (1.0f), 5.0f, 1.8f);

                g.setColour (AMBER_LED_GLOW);
                g.fillEllipse (pad.getCentreX() - 4.0f, pad.getBottom() + 0.5f, 8.0f, 8.0f);
                g.setColour (AMBER_LED);
                g.fillEllipse (pad.getCentreX() - 2.5f, pad.getBottom() + 2.0f, 5.0f, 5.0f);
            }
        }

        // 5. If Expanded: Paint 5-Row Interactive Drum Modifier Matrix (ACCENT, FLAM, ROLL, ARTIC, VELOCITY)
        if (isExpanded)
        {
            const float expY = cardArea.getY() + 120.0f;
            const float labelX = cardArea.getX() + 324.0f;
            const float labelW = 66.0f;

            g.setFont (font (8.5f, true, 0.06f));
            g.setColour (TEXT_DARK);
            g.drawText ("ACCENT",   static_cast<int> (labelX), static_cast<int> (expY + 1.0f),  static_cast<int> (labelW), 14, juce::Justification::centredRight);
            g.drawText ("FLAM",     static_cast<int> (labelX), static_cast<int> (expY + 18.0f), static_cast<int> (labelW), 14, juce::Justification::centredRight);
            g.drawText ("ROLL",     static_cast<int> (labelX), static_cast<int> (expY + 35.0f), static_cast<int> (labelW), 14, juce::Justification::centredRight);
            g.drawText ("ARTIC",    static_cast<int> (labelX), static_cast<int> (expY + 52.0f), static_cast<int> (labelW), 14, juce::Justification::centredRight);
            g.drawText ("VELOCITY", static_cast<int> (labelX), static_cast<int> (expY + 69.0f), static_cast<int> (labelW), 14, juce::Justification::centredRight);

            for (int i = 0; i < nSteps; ++i)
            {
                auto pad = getStepPadBounds (i, cardArea);
                const auto& step = getDisplayedStep (track, i);

                auto rAcc = juce::Rectangle<float> (pad.getX(), expY,         pad.getWidth(), 14.0f);
                auto rFlm = juce::Rectangle<float> (pad.getX(), expY + 17.0f, pad.getWidth(), 14.0f);
                auto rRat = juce::Rectangle<float> (pad.getX(), expY + 34.0f, pad.getWidth(), 14.0f);
                auto rArt = juce::Rectangle<float> (pad.getX(), expY + 51.0f, pad.getWidth(), 14.0f);
                auto rVel = juce::Rectangle<float> (pad.getX(), expY + 68.0f, pad.getWidth(), 14.0f);

                // Row 1: ACCENT
                if (step.accent)
                {
                    g.setColour (AMBER_LED);
                    g.fillRoundedRectangle (rAcc, 3.0f);
                    g.setColour (TEXT_DARK);
                    g.setFont (font (8.0f, true));
                    g.drawText ("ACC", rAcc, juce::Justification::centred, false);
                }
                else
                {
                    g.setColour (juce::Colours::black.withAlpha (0.42f));
                    g.fillRoundedRectangle (rAcc, 3.0f);
                    g.setColour (juce::Colours::white.withAlpha (0.28f));
                    g.setFont (font (8.0f, false));
                    g.drawText ("-", rAcc, juce::Justification::centred, false);
                }

                // Row 2: FLAM
                if (step.flam)
                {
                    g.setColour (juce::Colour (0xFFE2E5EA));
                    g.fillRoundedRectangle (rFlm, 3.0f);
                    g.setColour (TEXT_DARK);
                    g.setFont (font (8.0f, true));
                    g.drawText ("FLM", rFlm, juce::Justification::centred, false);
                }
                else
                {
                    g.setColour (juce::Colours::black.withAlpha (0.42f));
                    g.fillRoundedRectangle (rFlm, 3.0f);
                    g.setColour (juce::Colours::white.withAlpha (0.28f));
                    g.setFont (font (8.0f, false));
                    g.drawText ("-", rFlm, juce::Justification::centred, false);
                }

                // Row 3: RATCHET / ROLL
                if (step.ratchet > 1)
                {
                    g.setColour (juce::Colour (0xFFFFF0D0));
                    g.fillRoundedRectangle (rRat, 3.0f);
                    g.setColour (TEXT_DARK);
                    g.setFont (font (8.0f, true));
                    g.drawText ("x" + juce::String (step.ratchet), rRat, juce::Justification::centred, false);
                }
                else
                {
                    g.setColour (juce::Colours::black.withAlpha (0.42f));
                    g.fillRoundedRectangle (rRat, 3.0f);
                    g.setColour (juce::Colours::white.withAlpha (0.28f));
                    g.setFont (font (8.0f, false));
                    g.drawText ("1x", rRat, juce::Justification::centred, false);
                }

                // Row 4: ARTICULATION
                g.setColour (step.articulation > 0 ? juce::Colour (0xFFD0E4F5) : juce::Colours::black.withAlpha (0.42f));
                g.fillRoundedRectangle (rArt, 3.0f);
                g.setColour (step.articulation > 0 ? TEXT_DARK : juce::Colours::white.withAlpha (0.65f));
                g.setFont (font (7.5f, true));
                g.drawText (DrumForge::getArticulationBadge (track.role, step.articulation), rArt, juce::Justification::centred, false);

                // Row 5: VELOCITY
                g.setColour (juce::Colours::black.withAlpha (0.48f));
                g.fillRoundedRectangle (rVel, 3.0f);
                if (step.active)
                {
                    const float velRatio = static_cast<float> (juce::jlimit (1, 127, step.velocity)) / 127.0f;
                    g.setColour (AMBER_LED.withAlpha (0.85f));
                    g.fillRoundedRectangle (rVel.withWidth (rVel.getWidth() * velRatio), 3.0f);

                    g.setColour (juce::Colours::white);
                    g.setFont (font (7.5f, true));
                    g.drawText (juce::String (step.velocity), rVel, juce::Justification::centred, false);
                }
            }
        }
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrumStripComponent)
};
