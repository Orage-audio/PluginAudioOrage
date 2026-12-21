#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "OrageTheme.h"
#include "../../../shared/OrageUpdateChecker.h"

//==============================================================================
// Interactive Studio Guide Overlay (Orage Design System)
//==============================================================================
class Vox2DGuideOverlay : public juce::Component
{
public:
    explicit Vox2DGuideOverlay (OrageLookAndFeel& lnf)
    {
        tabModulesBtn.setButtonText ("1. I 9 MODULI, AUTO-TUNE & FX");
        tabModulesBtn.setLookAndFeel (&lnf);
        tabModulesBtn.onClick = [this] { activeTab = 0; updateTabVisuals(); repaint(); };
        addAndMakeVisible (tabModulesBtn);

        tabAlignBtn.setButtonText ("2. GUIDA ALLINEA (VOCALIGN)");
        tabAlignBtn.setLookAndFeel (&lnf);
        tabAlignBtn.onClick = [this] { activeTab = 1; updateTabVisuals(); repaint(); };
        addAndMakeVisible (tabAlignBtn);

        closeBtn.setButtonText ("CHIUDI");
        closeBtn.getProperties().set ("primary", true);
        closeBtn.setLookAndFeel (&lnf);
        closeBtn.onClick = [this] { setVisible (false); };
        addAndMakeVisible (closeBtn);

        updateTabVisuals();
    }

    ~Vox2DGuideOverlay() override
    {
        tabModulesBtn.setLookAndFeel (nullptr);
        tabAlignBtn.setLookAndFeel (nullptr);
        closeBtn.setLookAndFeel (nullptr);
    }

    void updateTabVisuals()
    {
        tabModulesBtn.setToggleState (activeTab == 0, juce::dontSendNotification);
        tabAlignBtn.setToggleState   (activeTab == 1, juce::dontSendNotification);
    }

    void paint (juce::Graphics& g) override
    {
        using namespace OrageTheme;
        g.fillAll (juce::Colour (0xF0000000));
        auto b = getLocalBounds().reduced (24);

        g.setColour (BG_CARDSTOCK);
        g.fillRoundedRectangle (b.toFloat(), 8.0f);
        g.setColour (HAIRLINE_STRONG);
        g.drawRoundedRectangle (b.toFloat(), 8.0f, 1.0f);

        g.setColour (TEXT_WHITE);
        g.setFont (getOrageLogoFont (22.0f));
        g.drawText ("Orage", b.getX() + 20, b.getY() + 14, 74, 24, juce::Justification::centredLeft);

        g.setColour (AMBER_ACCENT);
        g.setFont (getOrageLogoFont (20.0f));
        g.drawText ("VOX", b.getX() + 92, b.getY() + 15, 56, 22, juce::Justification::centredLeft);

        g.setColour (TEXT_SECONDARY);
        g.setFont (montserratSemiBold (11.0f, 0.08f));
        g.drawText ("GUIDA RAPIDA STUDIO (9 MODULI)", b.getX() + 154, b.getY() + 17, 260, 18, juce::Justification::centredLeft);

        g.setColour (HAIRLINE);
        g.drawHorizontalLine (b.getY() + 50, static_cast<float> (b.getX() + 16), static_cast<float> (b.getRight() - 16));

        auto textBounds = b.reduced (24).withTrimmedTop (56);
        g.setColour (TEXT_PRIMARY);
        g.setFont (montserratRegular (12.2f, 0.01f));

        if (activeTab == 0)
        {
            const juce::String txt =
                "SUITE VOCALE MODULARE A 9 BLOCCHI INDIPENDENTI (0.0 ms LATENZA LIVE):\n"
                "1. ALLINEA (VocAlign DTW + WSOLA): Cattura Guida + Doppia e riallinea sillabe e fase (si salva nel progetto!).\n"
                "2. INTONAZIONE (Auto-Tune Trasparente / Robot): Scegli KEY + MAGGIORE o MINORE.\n"
                "   - Con ROBOT SPENTO: correzione piena e trasparente (zero perdita di corpo, consonanti pulite).\n"
                "   - DOLCEZZA NOTE (a sinistra): controlla la morbidezza del passaggio tra una nota e l'altra e salva il vibrato.\n"
                "   - Con ROBOT ACCESO: passa in modalita Hard-Tune 0 ms aggressiva e sintesi robotica.\n"
                "3. FORMANTE: Timbro gola Profondo (-100%) o Chiaro (+100%) senza alterare l'intonazione.\n"
                "4. FILTRO: Filtro Radio / Telefono / Megafono (trascinabile nella vista Filtro).\n"
                "5. SATURAZIONE: Calore analogico valvola & nastro con Auto-Gain.\n"
                "6. ARMONIE: Fino a 3 voci armoniche coerenti con la scala (Duetto, Coro, Ottave, Quinte).\n"
                "7. STEREO: Micro-Pitch Doubler pulito per allargare la voce sui lati.\n"
                "8. DELAY VOCALE (Sync BPM Ableton + Ducking): Tape Slap, 1/8 Sync, 1/4 Ballad, Ping-Pong.\n"
                "9. RIVERBERO VOCALE (Abbey Road EQ + Ducking): Studio Room, Vintage Plate (EMT 140), Warm Chamber, Concert Hall.";
            g.drawFittedText (txt, textBounds, juce::Justification::topLeft, 24);
        }
        else
        {
            const juce::String txt =
                "COME ALLINEARE LE VOCI COME VOCALIGN (CON SALVATAGGIO AUTOMATICO NEL PROGETTO):\n\n"
                "1. Carica Orage VOX (Vox2D) sulla traccia della DOPPIA VOCE o del CORO.\n"
                "2. Nel pannello del plugin in Ableton Live, apri il menu 'Sidechain' e scegli la tua\n"
                "   VOCE PRINCIPALE (Lead Vocal) come traccia guida.\n"
                "3. Posiziona il cursore di Ableton prima della frase da allineare, clicca 'CATTURA'\n"
                "   nel display centrale e premi PLAY in Ableton.\n"
                "4. Lascia suonare la frase (fino a 45 secondi) e premi STOP (o lascia finire il loop):\n"
                "   il motore DTW + WSOLA allinea sillabe e fase disegnando Guida (Ambra) e Doppia (Verde).\n"
                "5. Premi di nuovo PLAY: ascolti la doppia voce gia allineata a 0.0 ms di latenza!\n"
                "6. SALVATAGGIO PROGETTO: Quando salvi il progetto in Ableton Live (.als), la cattura\n"
                "   viene compressa e salvata automaticamente dentro il progetto. Alla riapertura si ricarica\n"
                "   e si riallinea da sola senza dover ricatturare nulla!";
            g.drawFittedText (txt, textBounds, juce::Justification::topLeft, 24);
        }
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (24);
        closeBtn.setBounds      (b.getRight() - 96,  b.getY() + 14, 80,  26);
        tabAlignBtn.setBounds   (b.getRight() - 304, b.getY() + 14, 200, 26);
        tabModulesBtn.setBounds (b.getRight() - 512, b.getY() + 14, 200, 26);
    }

private:
    int activeTab = 0;
    juce::TextButton tabModulesBtn;
    juce::TextButton tabAlignBtn;
    juce::TextButton closeBtn;
};

//==============================================================================
// Main Editor Window — Resizable 1180x620 Orage Industrial Analog Restraint UI
//==============================================================================
class Vox2DAudioProcessorEditor : public juce::AudioProcessorEditor,
                                  private juce::Timer
{
public:
    explicit Vox2DAudioProcessorEditor (Vox2DAudioProcessor&);
    ~Vox2DAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp   (const juce::MouseEvent& e) override;
    void mouseMove (const juce::MouseEvent& e) override;

private:
    void timerCallback() override;
    void renderCachedChassis (int width, int height);
    void setupKnob (juce::Slider& slider, const juce::String& paramID,
                    const juce::String& title, const juce::String& shortRole, const juce::String& description,
                    bool isBipolar = false, int accentTag = 0);
    void setupModToggle (juce::TextButton& btn, const juce::String& paramID,
                         const juce::String& title, const juce::String& role, const juce::String& desc,
                         int ledTag = 0);
    void registerHoverInfo (juce::Component& comp, const juce::String& title, const juce::String& role, const juce::String& desc);
    void updateFilterDriveFromOled (juce::Point<int> pt);
    void syncScaleTabStates();
    bool isShowingAlignView() const noexcept;

    Vox2DAudioProcessor& audioProcessor;
    OrageLookAndFeel customLookAndFeel;
    std::unique_ptr<juce::TooltipWindow> tooltipWindow;
    juce::Image cachedBackground;

    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboAttachments;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAttachments;

    // Zone 1: Header Bar Controls
    juce::ComboBox presetBox;
    juce::TextButton prevPresetBtn { "<" }, nextPresetBtn { ">" };
    juce::ComboBox rootBox;
    juce::TextButton scaleMajBtn   { "MAGGIORE" };
    juce::TextButton scaleMinBtn   { "MINORE" };
    juce::TextButton scaleChromBtn { "CROM." };
    juce::TextButton scaleMidiBtn  { "MIDI" };
    juce::TextButton guideBtn      { "? GUIDA" };
    juce::TextButton bypassBtn     { "BYPASS" };

    // Zone 2: Display Controls
    juce::Slider humanizeSlider; // Dolcezza cambio note
    juce::TextButton captureAlignBtn { "CATTURA" };
    juce::TextButton clearAlignBtn   { "PULISCI" };
    juce::TextButton viewFilterBtn   { "FILTRO" };
    juce::TextButton viewAlignBtn    { "ALLINEA" };
    juce::TextButton morphBtn        { "APRI RITORNELLO" };

    // Zone 3: 9 Modular Strips (Each with ON/OFF Toggle + Knob + Sub-Control)
    juce::TextButton modAlignBtn   { "ALLINEA" };
    juce::TextButton modTuneBtn    { "INTONAZ." };
    juce::TextButton modFormantBtn { "FORMANTE" };
    juce::TextButton modFilterBtn  { "FILTRO" };
    juce::TextButton modDriveBtn   { "SATURAZ." };
    juce::TextButton modHarmonyBtn { "ARMONIE" };
    juce::TextButton modSpaceBtn   { "STEREO" };
    juce::TextButton modDelayBtn   { "DELAY" };
    juce::TextButton modReverbBtn  { "REVERB" };

    juce::Slider alignKnob;
    juce::Slider tuneKnob;
    juce::Slider formantKnob;
    juce::Slider megaphoneKnob;
    juce::Slider driveKnob;
    juce::Slider harmonyKnob;
    juce::Slider spaceKnob;
    juce::Slider delayKnob;
    juce::Slider reverbKnob;

    juce::TextButton autoPhaseBtn { "AUTO FASE" };
    juce::TextButton robotBtn     { "ROBOT" };
    juce::ComboBox   voicingBox;
    juce::ComboBox   delayTypeBox;
    juce::ComboBox   reverbTypeBox;

    // Interaction Guards & View State
    bool isDraggingSpectrum = false;
    bool preferAlignView    = false;

    // Layout Regions
    juce::Rectangle<int> headerBounds;
    juce::Rectangle<int> displayDeckBounds;
    juce::Rectangle<int> pitchPanelBounds;
    juce::Rectangle<int> centerOledBounds;
    juce::Rectangle<int> spectrumGraphBounds;
    juce::Rectangle<int> meterPanelBounds;
    juce::Rectangle<int> modulesDeckBounds;
    juce::Rectangle<int> infoFooterBounds;

    struct HoverDesc
    {
        juce::Component* comp;
        juce::String title;
        juce::String role;
        juce::String text;
    };
    std::vector<HoverDesc> hoverDescriptions;

    juce::String infoHeader { "ORAGE VOX PRONTO  -  Suite Vocale Modulare a 9 Moduli (Auto-Tune, VocAlign, Delay & Reverb)" };
    juce::String infoBody   { "Auto-Tune trasparente con DOLCEZZA NOTE, Riverberi Room/Plate/Chamber/Hall, Delay BPM-Sync e Cattura VocAlign salvata nel progetto." };

    Vox2DGuideOverlay guideOverlay;
    OrageUpdate::OrageUpdateBadge updateBadge { "vox2d", "1.4.1", "Vox2D.vst3" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Vox2DAudioProcessorEditor)
};
