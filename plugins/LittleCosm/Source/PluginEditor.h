#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "../../../shared/OrageUpdateChecker.h"

//==============================================================================
// Custom Boutique Vintage Hardware LookAndFeel (Soundtoys / Little AlterBoy Style)
//==============================================================================
class SoundtoysStyleLookAndFeel : public juce::LookAndFeel_V4
{
public:
    SoundtoysStyleLookAndFeel()
    {
        setColour (juce::ComboBox::backgroundColourId,              juce::Colour (0xFF14151B));
        setColour (juce::ComboBox::textColourId,                    juce::Colour (0xFFF3F4F6));
        setColour (juce::ComboBox::outlineColourId,                 juce::Colour (0xFF2F3240));
        setColour (juce::PopupMenu::backgroundColourId,             juce::Colour (0xFF16171E));
        setColour (juce::PopupMenu::textColourId,                   juce::Colour (0xFFF3F4F6));
        setColour (juce::PopupMenu::highlightedBackgroundColourId,  juce::Colour (0xFFD97706));
        setColour (juce::PopupMenu::highlightedTextColourId,        juce::Colour (0xFF0E0F14));
        setColour (juce::TooltipWindow::backgroundColourId,         juce::Colour (0xF5101117));
        setColour (juce::TooltipWindow::textColourId,               juce::Colour (0xFFF5F2EB));
        setColour (juce::TooltipWindow::outlineColourId,            juce::Colour (0xFFD97706));
    }

    // 1. Sleek, Premium Soundtoys Dark Machined Rotary Knob
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, const float rotaryStartAngle,
                           const float rotaryEndAngle, juce::Slider& slider) override
    {
        const float w = static_cast<float> (width);
        const float h = static_cast<float> (height);
        // Safe radius to guarantee ZERO clipping of shadows, arcs, or rim highlights
        const float radius = juce::jmin (w, h) * 0.39f;
        const float centreX = static_cast<float> (x) + w * 0.5f;
        const float centreY = static_cast<float> (y) + h * 0.5f;
        const float rx = centreX - radius;
        const float ry = centreY - radius;
        const float rw = radius * 2.0f;

        const float toAngle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
        const juce::Colour accent = slider.findColour (juce::Slider::rotarySliderFillColourId);

        // A. Soft Ambient Drop Shadow under the knob
        g.setColour (juce::Colour (0x50000000));
        g.fillEllipse (rx - 1.0f, ry + 2.5f, rw + 2.0f, rw + 2.0f);
        g.setColour (juce::Colour (0x28000000));
        g.fillEllipse (rx - 3.0f, ry + 4.5f, rw + 6.0f, rw + 6.0f);

        // B. Correctly Aligned Arc Geometry (Starts at 12 o'clock, perfectly synchronizing with ivory notch)
        const float trackR = radius * 1.16f;
        const float arcStart = rotaryStartAngle;
        const float arcEnd   = toAngle;
        const float arcMax   = rotaryEndAngle;

        // Background Dark Recessed Track Ring
        juce::Path bgTrack;
        bgTrack.addCentredArc (centreX, centreY, trackR, trackR, 0.0f, arcStart, arcMax, true);
        g.setColour (juce::Colour (0xFF08090C));
        g.strokePath (bgTrack, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Graduation tick dots at MIN, 12 o'clock, and MAX
        juce::Point<float> centre (centreX, centreY);
        auto drawTickDot = [&g, centre, trackR] (float angleRad, bool isMajor)
        {
            auto pt = centre.getPointOnCircumference (trackR + (isMajor ? 4.0f : 3.0f), angleRad);
            float sz = isMajor ? 2.4f : 1.8f;
            g.setColour (isMajor ? juce::Colour (0xFFD1D5DB) : juce::Colour (0x559CA3AF));
            g.fillEllipse (pt.x - sz * 0.5f, pt.y - sz * 0.5f, sz, sz);
        };
        drawTickDot (arcStart, true);
        drawTickDot (0.0f, true); // 12 o'clock center
        drawTickDot (arcMax, true);

        // Illuminated Value Arc
        if (std::abs (toAngle - rotaryStartAngle) > 0.015f)
        {
            juce::Path valueArc;
            valueArc.addCentredArc (centreX, centreY, trackR, trackR, 0.0f, arcStart, arcEnd, true);

            // Soft bloom glow
            g.setColour (accent.withAlpha (0.35f));
            g.strokePath (valueArc, juce::PathStrokeType (4.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // Sharp core neon arc
            g.setColour (accent);
            g.strokePath (valueArc, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // C. Heavy Machined Metal Knob Bezel / Outer Skirt
        juce::ColourGradient skirtGrad (juce::Colour (0xFF3A3D48), centreX - radius * 0.5f, centreY - radius * 0.5f,
                                        juce::Colour (0xFF121318), centreX + radius * 0.5f, centreY + radius * 0.5f, true);
        skirtGrad.addColour (0.45, juce::Colour (0xFF22242C));
        g.setGradientFill (skirtGrad);
        g.fillEllipse (rx, ry, rw, rw);

        // Highlight ring on rim
        g.setColour (juce::Colour (0x38FFFFFF));
        g.drawEllipse (rx + 0.6f, ry + 0.6f, rw - 1.2f, rw - 1.2f, 0.9f);
        g.setColour (juce::Colour (0xFF090A0D));
        g.drawEllipse (rx, ry, rw, rw, 1.2f);

        // D. Concave Inner Face with Concentric Lathe Finish
        const float capR = radius * 0.77f;
        const float capX = centreX - capR;
        const float capY = centreY - capR;
        const float capW = capR * 2.0f;

        // Dark recessed groove step
        g.setColour (juce::Colour (0xFF07080A));
        g.drawEllipse (capX, capY, capW, capW, 1.3f);

        // Brushed Faceplate gradient
        juce::ColourGradient faceGrad (juce::Colour (0xFF2A2D36), centreX - capR * 0.35f, centreY - capR * 0.35f,
                                       juce::Colour (0xFF13141A), centreX + capR * 0.35f, centreY + capR * 0.35f, true);
        g.setGradientFill (faceGrad);
        g.fillEllipse (capX, capY, capW, capW);

        // Faint concentric lathe lines
        g.setColour (juce::Colour (0x10FFFFFF));
        g.drawEllipse (centreX - capR * 0.60f, centreY - capR * 0.60f, capR * 1.20f, capR * 1.20f, 0.7f);
        g.drawEllipse (centreX - capR * 0.32f, centreY - capR * 0.32f, capR * 0.64f, capR * 0.64f, 0.7f);

        // E. Authentic Soundtoys Crisp Ivory Pointer Notch
        juce::Path pointer;
        const float pw = juce::jmax (2.2f, radius * 0.082f);
        const float pStart = radius * 0.18f;
        const float pLen = radius * 0.65f;
        pointer.addRoundedRectangle (-pw * 0.5f, -pStart - pLen, pw, pLen, pw * 0.4f);
        pointer.applyTransform (juce::AffineTransform::rotation (toAngle).translated (centreX, centreY));

        // Subtle pointer drop shadow
        g.setColour (juce::Colour (0x66000000));
        juce::Path shadowP (pointer);
        shadowP.applyTransform (juce::AffineTransform::translation (0.8f, 1.0f));
        g.fillPath (shadowP);

        // Crisp high-contrast ivory fill
        g.setColour (juce::Colour (0xFFFFFDF5));
        g.fillPath (pointer);
    }

    // 2. Tactile Studio Pushbutton Look
    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour& /*backgroundColour*/,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
        const float corner = 4.0f;

        // Shadow
        g.setColour (juce::Colour (0x33000000));
        g.fillRoundedRectangle (bounds.translated (0.0f, 1.2f), corner);

        juce::Colour base = shouldDrawButtonAsDown ? juce::Colour (0xFF14151B)
                          : shouldDrawButtonAsHighlighted ? juce::Colour (0xFF262934)
                          : juce::Colour (0xFF1B1D25);

        juce::ColourGradient grad (base.brighter (shouldDrawButtonAsDown ? 0.04f : 0.12f), bounds.getX(), bounds.getY(),
                                   base.darker (0.20f), bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (bounds, corner);

        juce::Colour borderCol = shouldDrawButtonAsHighlighted ? juce::Colour (0xFFD97706) : juce::Colour (0xFF353846);
        g.setColour (borderCol);
        g.drawRoundedRectangle (bounds, corner, 1.0f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& button,
                         bool shouldDrawButtonAsHighlighted, bool /*shouldDrawButtonAsDown*/) override
    {
        g.setFont (juce::Font (11.0f, juce::Font::bold));
        g.setColour (shouldDrawButtonAsHighlighted ? juce::Colour (0xFFFFFFFF) : juce::Colour (0xFFE2E4EC));
        g.drawText (button.getButtonText(), button.getLocalBounds(), juce::Justification::centred, true);
    }

    // 3. Recessed Dark Acrylic ComboBox Look
    void drawComboBox (juce::Graphics& g, int width, int height, bool /*isButtonDown*/,
                       int /*buttonX*/, int /*buttonY*/, int /*buttonW*/, int /*buttonH*/,
                       juce::ComboBox& box) override
    {
        auto bounds = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (width), static_cast<float> (height)).reduced (0.5f);
        const float corner = 4.0f;

        g.setColour (juce::Colour (0xFF0E0F14));
        g.fillRoundedRectangle (bounds, corner);

        g.setColour (box.hasKeyboardFocus (true) ? juce::Colour (0xFFD97706) : juce::Colour (0xFF2D303D));
        g.drawRoundedRectangle (bounds, corner, 1.0f);

        // Elegant Down Arrow
        juce::Path arrow;
        float ax = bounds.getRight() - 14.0f;
        float ay = bounds.getCentreY() - 2.0f;
        arrow.startNewSubPath (ax - 4.0f, ay);
        arrow.lineTo (ax + 4.0f, ay);
        arrow.lineTo (ax, ay + 4.0f);
        arrow.closeSubPath();

        g.setColour (juce::Colour (0xFFD97706));
        g.fillPath (arrow);
    }

    // 4. Vintage Master Footswitches / Rocker Switches
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                           bool shouldDrawButtonAsHighlighted, bool /*shouldDrawButtonAsDown*/) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced (1.0f);
        const bool isOn = button.getToggleState();
        const bool isBypass = button.getButtonText().containsIgnoreCase ("BYPASS");

        g.setColour (juce::Colour (0xFF101116));
        g.fillRoundedRectangle (bounds, 5.0f);

        juce::Colour activeColor = isBypass ? juce::Colour (0xFFFF3B30) : juce::Colour (0xFF00E5FF);
        g.setColour (isOn ? activeColor : (shouldDrawButtonAsHighlighted ? juce::Colour (0xFF4A4E60) : juce::Colour (0xFF272A36)));
        g.drawRoundedRectangle (bounds, 5.0f, isOn ? 1.5f : 1.0f);

        // LED Jewel Indicator
        auto ledRect = juce::Rectangle<float> (bounds.getX() + 8.0f, bounds.getCentreY() - 4.5f, 9.0f, 9.0f);
        if (isOn)
        {
            g.setColour (activeColor);
            g.fillEllipse (ledRect);
            g.setColour (activeColor.withAlpha (0.4f));
            g.drawEllipse (ledRect.expanded (2.0f), 1.2f);
        }
        else
        {
            g.setColour (juce::Colour (0xFF20222A));
            g.fillEllipse (ledRect);
        }

        g.setFont (juce::Font (11.0f, juce::Font::bold));
        g.setColour (isOn ? juce::Colour (0xFFFFFFFF) : juce::Colour (0xFF9CA3AF));
        g.drawText (button.getButtonText(), bounds.getX() + 23.0f, bounds.getY(), bounds.getWidth() - 25.0f, bounds.getHeight(), juce::Justification::centredLeft);
    }
};

//==============================================================================
// Interactive User Manual Overlay
//==============================================================================
class ChromaGuideOverlayComponent : public juce::Component
{
public:
    ChromaGuideOverlayComponent()
    {
        closeBtn.setButtonText ("CHIUDI GUIDA [X]");
        closeBtn.onClick = [this] { setVisible (false); };
        addAndMakeVisible (closeBtn);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xF00B0C12));
        auto r = getLocalBounds().reduced (32, 24);
        g.setColour (juce::Colour (0xFF181922));
        g.fillRoundedRectangle (r.toFloat(), 10.0f);
        g.setColour (juce::Colour (0xFFD97706));
        g.drawRoundedRectangle (r.toFloat(), 10.0f, 2.0f);

        g.setColour (juce::Colour (0xFFF3F4F6));
        g.setFont (juce::Font (18.0f, juce::Font::bold));
        g.drawText ("PLF LITTLE COSM — MANUALE UTENTE UFFICIALE (SOUNDTOYS VINTAGE EDITION)",
                    r.getX() + 20, r.getY() + 16, r.getWidth() - 40, 26, juce::Justification::left);

        g.setColour (juce::Colour (0xFFE5E7EB));
        g.setFont (juce::Font (13.0f));

        juce::String text =
            "BENVENUTO IN PLF LITTLE COSM (PLF Antigravity Audio)\n\n"
            "PLF Little Cosm e un processore di colorazione analogica, saturazione a valvole, modulazione a nastro\n"
            "e riverbero tridimensionale, ispirato all'architettura flessibile e creativa dei migliori outboard hardware.\n\n"
            "I 4 MOTORI ANALOGICI RIORDINABILI:\n"
            "- [A] CHARACTER : Drive valvolare, Sweeten armonico, Fuzz al germanio, Howl risonante e Swell dinamico.\n"
            "- [B] MOVEMENT  : Doubler/Flanger analogico, Vibrato a nastro con Wow & Flutter, Phaser vintage a 4 stadi, Tremolo ottico e Pitch.\n"
            "- [C] DIFFUSION : Delay a cascata stereo, Reels magnetic tape echo, Space reverb tridimensionale, Collage e Reverse nastro.\n"
            "- [D] TEXTURE   : Filtro Cytomic TPT LPF/HPF risonante, Squash optical comp, Cassette Lo-Fi con usura, Broken radio e Interfere.\n\n"
            "CARATTERISTICHE UNICHE:\n"
            "* PRESET 00. INIT: Suona 100% trasparente e privo di effetti per iniziare da zero senza alterazioni.\n"
            "* CAPTURE LOOPER: Congela all'istante l'audio per creare pad e droni d'atmosfera infiniti sotto le tue parti soliste.\n"
            "* TAP TEMPO: Sincronizzazione al clock DAW o battuta manuale.\n"
            "* FINESTRA COMPLETAMENTE RIDIMENSIONABILE: Trascina comodamente l'angolo per ingrandire o rimpicciolire l'interfaccia a piacere.";

        g.drawFittedText (text, r.getX() + 20, r.getY() + 52, r.getWidth() - 40, r.getHeight() - 110, juce::Justification::topLeft, true);
    }

    void resized() override
    {
        closeBtn.setBounds (getWidth() - 200, getHeight() - 56, 160, 32);
    }

private:
    juce::TextButton closeBtn;
};

//==============================================================================
// Main Soundtoys-Style Plugin Editor
//==============================================================================
class ChromaCosmAudioProcessorEditor : public juce::AudioProcessorEditor,
                                       private juce::Timer
{
public:
    explicit ChromaCosmAudioProcessorEditor (ChromaCosmAudioProcessor&);
    ~ChromaCosmAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& event) override;
    void mouseMove (const juce::MouseEvent& event) override;

    // Structured Knob Geometry: strictly avoids overlapping text, knobs, or LED displays
    struct KnobStation
    {
        juce::Rectangle<int> sliderBounds;
        juce::Rectangle<float> titleBounds;
        juce::Rectangle<float> scaleBounds;
        juce::Rectangle<float> ledBounds;
    };

    static KnobStation computeKnobStation (float x, float y, float w, float knobSize, float scale);

private:
    void timerCallback() override;
    void setupKnob (juce::Slider& s, const juce::String& paramID, juce::Colour accentColour, const juce::String& desc);
    void registerControlDescription (juce::Component& comp, const juce::String& title, const juce::String& desc);
    void updateHoverBannerFromPoint (juce::Point<int> pt);
    juce::Rectangle<int> getBannerRepaintBounds() const;
    juce::Rectangle<int> getScopeRepaintBounds() const;
    uint64_t computeUiParamSignature() const;

    void refreshPresetList();
    void updatePresetDisplayName();
    void showPromptWindow (const juce::String& title, const juce::String& prompt, const juce::String& initialText,
                           std::function<void (const juce::String&)> onConfirm);
    void showSaveMenu();
    void onSaveNewClicked();
    void onRenameClicked();
    void onImportClicked();
    void onExportClicked();

    ChromaCosmAudioProcessor& audioProcessor;
    SoundtoysStyleLookAndFeel lookAndFeel;
    std::unique_ptr<juce::TooltipWindow> tooltipWindow;

    // Attachments
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboAttachments;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAttachments;

    // Streamlined High-End Top Bar Controls
    juce::ComboBox presetBox;
    juce::TextButton prevPresetBtn { "<" }, nextPresetBtn { ">" };
    juce::TextButton presetMenuBtn { "PRESET MENU" };
    juce::ComboBox chromaOrderBox;
    juce::ComboBox chromaCalibBox;
    juce::TextButton tapTempoBtn { "TAP" };
    juce::TextButton openGuideBtn { "? GUIDA" };

    std::shared_ptr<juce::FileChooser> activeFileChooser;
    bool isLoadingPreset = false;
    bool lastObservedModified = false;
    uint64_t lastUiParamSig = 0;
    float lastInMeter = 0.0f;
    float lastOutMeter = 0.0f;

    // Strip A: CHARACTER (Yellow / Mustard)
    juce::Slider charAmtKnob, charTiltKnob, charVolKnob;
    // Strip B: MOVEMENT (Petrol Teal)
    juce::Slider moveRateKnob, moveAmtKnob, moveDriftKnob;
    // Strip C: DIFFUSION (Crimson Red)
    juce::Slider diffTimeKnob, diffAmtKnob, diffDriftKnob;
    // Strip D: TEXTURE (Olive Slate)
    juce::Slider textTiltKnob, textAmtKnob, textVolKnob;

    // Master Controls
    juce::Slider chromaMixKnob, globalTiltKnob, chromaLevelKnob;
    juce::ToggleButton chromaCaptureBtn { "CAPTURE" };
    juce::ToggleButton chromaBypassBtn  { "BYPASS" };

    // Interactive clickable boxes for algorithm choices
    struct ModeHitBox
    {
        juce::Rectangle<int> bounds;
        juce::String paramID;
        int choiceIndex;
        juce::String label;
        juce::String hoverTitle;
        juce::String hoverDesc;
    };
    std::vector<ModeHitBox> interactiveBoxes;

    struct CompHoverInfo
    {
        juce::Component* comp = nullptr;
        juce::String title;
        juce::String desc;
    };
    std::vector<CompHoverInfo> compDescriptions;

    juce::String currentHoverTitle = "PLF LITTLE COSM";
    juce::String currentHoverText  = "Soundtoys Hardware Style: clicca sui pulsanti retroilluminati per scegliere gli algoritmi e muovi i pomelli per scolpire il suono.";

    ChromaGuideOverlayComponent guideOverlay;
    OrageUpdate::OrageUpdateBadge updateBadge { "littlecosm", "1.1.1", "PLF Little Cosm.vst3" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChromaCosmAudioProcessorEditor)
};
