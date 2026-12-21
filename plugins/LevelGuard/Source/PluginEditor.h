#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "OrageTheme.h"
#include "../../../shared/OrageUpdateChecker.h"

//==============================================================================
// Interactive Guide & Controls Reference Overlay (Compact Orage Style)
//==============================================================================
class LevelGuardGuideOverlay : public juce::Component
{
public:
    explicit LevelGuardGuideOverlay (OrageLookAndFeel& lnf)
    {
        tabControlsBtn.setButtonText ("1. COSA FA OGNI TASTO");
        tabControlsBtn.setLookAndFeel (&lnf);
        tabControlsBtn.onClick = [this] { activeTab = 0; updateTabVisuals(); repaint(); };
        addAndMakeVisible (tabControlsBtn);

        tabWorkflowBtn.setButtonText ("2. GUIDA JAM LIVE");
        tabWorkflowBtn.setLookAndFeel (&lnf);
        tabWorkflowBtn.onClick = [this] { activeTab = 1; updateTabVisuals(); repaint(); };
        addAndMakeVisible (tabWorkflowBtn);

        closeBtn.setButtonText ("CHIUDI (X)");
        closeBtn.getProperties().set ("primary", true);
        closeBtn.setLookAndFeel (&lnf);
        closeBtn.onClick = [this] { setVisible (false); };
        addAndMakeVisible (closeBtn);

        updateTabVisuals();
    }

    ~LevelGuardGuideOverlay() override
    {
        tabControlsBtn.setLookAndFeel (nullptr);
        tabWorkflowBtn.setLookAndFeel (nullptr);
        closeBtn.setLookAndFeel (nullptr);
    }

    void updateTabVisuals()
    {
        tabControlsBtn.setToggleState (activeTab == 0, juce::dontSendNotification);
        tabWorkflowBtn.setToggleState (activeTab == 1, juce::dontSendNotification);
    }

    void paint (juce::Graphics& g) override
    {
        using namespace OrageTheme;
        g.fillAll (juce::Colour (0xEC090A0E));
        auto b = getLocalBounds().reduced (18);

        g.setColour (juce::Colour (0xFF15171C));
        g.fillRoundedRectangle (b.toFloat(), 7.0f);
        g.setColour (AMBER_LED.withAlpha (0.80f));
        g.drawRoundedRectangle (b.toFloat(), 7.0f, 1.3f);

        drawJewelLed (g, static_cast<float> (b.getX() + 20), static_cast<float> (b.getY() + 22),
                      4.2f, AMBER_LED, AMBER_LED_BRIGHT, AMBER_LED_GLOW);

        g.setColour (TEXT_BRIGHT);
        g.setFont (getOrageLogoFont (19.0f));
        g.drawText ("Orage", b.getX() + 32, b.getY() + 10, 75, 22, juce::Justification::centredLeft);

        g.setColour (AMBER_LED);
        g.setFont (montserratSemiBold (11.5f, 0.05f));
        g.drawText ("GUIDA RAPIDA AI TASTI E MANOPOLE",
                    b.getX() + 105, b.getY() + 11, 260, 22, juce::Justification::centredLeft);

        auto textBounds = b.reduced (20).withTrimmedTop (36);
        g.setColour (juce::Colour (0xFFE2E6ED));
        g.setFont (montserratSemiBold (11.0f, 0.01f));

        if (activeTab == 0)
        {
            const juce::String controlsText =
                "BARRA SUPERIORE & PULSANTI:\n"
                "  - PRESET & [<] [>] : Carica configurazioni pronte per Minilogue, Crave, cambi preset e synth bus.\n"
                "  - SYNTH PROFILE : Adatta la curva dell'orecchio al Korg Minilogue (accordi/2-4 poli) o Behringer Crave (Ladder 24dB).\n"
                "  - FISSA ORA / FISSA VOLUME ORA (LOCK) : Premi mentre suoni! Legge il volume percepito degli ultimi 2.5 secondi\n"
                "    e posiziona automaticamente la Soglia Max esattamente al tuo volume attuale.\n"
                "  - BYPASS : Disattiva temporaneamente il controllo per confrontare il suono originale.\n\n"
                "LE 6 MANOPOLE IN BASSO (E DISPLAY OLED):\n"
                "  1. SOGLIA MAX (CEILING) : Il tetto invalicabile (trascinabile anche sul grafico). Sotto = 100% libero; Sopra = bloccato.\n"
                "  2. INPUT GAIN : Alza o abbassa il volume d'ingresso del synth prima della soglia.\n"
                "  3. FILTER TAMER : Quando spalanchi Cutoff e Risonanza, attenua solo lo strillo medio-alto (1-5kHz) salvando i bassi.\n"
                "  4. CLAMP SPEED : Velocita con cui il plugin blocca i salti di volume quando apri il filtro o cambi preset.\n"
                "  5. ANALOG WARMTH : Ammorbidisce i picchi sulla soglia con una saturazione calda analogica anti-clip.\n"
                "  6. OUTPUT TRIM : Regola il volume finale di uscita nel mix di Ableton Live.";
            g.drawFittedText (controlsText, textBounds, juce::Justification::topLeft, 20);
        }
        else
        {
            const juce::String workflowText =
                "PERCHE LEVELGUARD TI SALVA IL GAIN STAGE IN JAM:\n"
                "Quando apri il filtro sul Minilogue o sul Crave, l'energia esplode tra 1 kHz e 5 kHz dove l'orecchio umano e\n"
                "fino a 15 dB piu sensibile. Un limiter normale guarda solo i picchi elettrici; un vocal rider normale invece\n"
                "ti rialza il volume quando chiudi il filtro!\n\n"
                "LA REGOLA D'ORO DI LEVELGUARD (SOLO TETTO IN SALITA):\n"
                "  - Quando suoni piano o chiudi il filtro sotto la linea ambra: 0.0 dB di intervento (sei libero di scendere a zero!).\n"
                "  - Quando apri il filtro al massimo o cambi preset: la curva bianca resta inchiodata sulla linea ambra!\n\n"
                "I 3 PASSI PER SUONARE SENZA PENSIERI:\n"
                "  1. Seleziona 'Korg Minilogue' o 'Behringer Crave' nel menu SYNTH PROFILE.\n"
                "  2. Suona al volume che ti piace nel mix e clicca 'FISSA VOLUME ORA (LOCK)'.\n"
                "  3. Jamma liberamente: apri pure Cutoff e Risonanza al massimo senza mai guardare i meter!";
            g.drawFittedText (workflowText, textBounds, juce::Justification::topLeft, 20);
        }
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (18);
        tabControlsBtn.setBounds (b.getRight() - 392, b.getY() + 10, 148, 22);
        tabWorkflowBtn.setBounds (b.getRight() - 240, b.getY() + 10, 134, 22);
        closeBtn.setBounds       (b.getRight() - 102, b.getY() + 10, 88,  22);
    }

private:
    int activeTab = 0;
    juce::TextButton tabControlsBtn;
    juce::TextButton tabWorkflowBtn;
    juce::TextButton closeBtn;
};

//==============================================================================
// Main Editor Window — Compact 780x430 Orage Evolver Rack Design
//==============================================================================
class LevelGuardAudioProcessorEditor : public juce::AudioProcessorEditor,
                                       private juce::Timer
{
public:
    explicit LevelGuardAudioProcessorEditor (LevelGuardAudioProcessor&);
    ~LevelGuardAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseMove (const juce::MouseEvent& e) override;

private:
    void timerCallback() override;
    void renderCachedChassis (int width, int height);
    void setupKnob (juce::Slider& slider, const juce::String& paramID,
                    const juce::String& title, const juce::String& shortRole, const juce::String& description);
    void registerHoverInfo (juce::Component& comp, const juce::String& title, const juce::String& role, const juce::String& desc);
    void updateCeilingFromGraphY (int mouseY);

    LevelGuardAudioProcessor& audioProcessor;
    OrageLookAndFeel customLookAndFeel;
    std::unique_ptr<juce::TooltipWindow> tooltipWindow;
    juce::Image cachedBackground;

    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboAttachments;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAttachments;

    // Header Controls
    juce::ComboBox presetBox;
    juce::TextButton prevPresetBtn { "<" }, nextPresetBtn { ">" };
    juce::ComboBox profileBox;
    juce::TextButton topLockBtn { "FISSA ORA" };
    juce::TextButton guideBtn { "? INFO" };
    juce::TextButton bypassBtn { "BYPASS" };

    // Bay Action Button
    juce::TextButton bayLockBtn { "FISSA VOLUME ORA (LOCK)" };
    int lockFeedbackCounter = 0;
    juce::String lockStatusMsg;

    // 6 Compact Evolver Fluted Pointer Knobs
    juce::Slider ceilingKnob;
    juce::Slider inputGainKnob;
    juce::Slider filterTamerKnob;
    juce::Slider speedKnob;
    juce::Slider warmthKnob;
    juce::Slider outputTrimKnob;

    juce::Rectangle<int> graphBounds;
    juce::Rectangle<int> meterBayBounds;

    struct HoverDesc
    {
        juce::Component* comp = nullptr;
        juce::String title;
        juce::String role;
        juce::String text;
    };
    std::vector<HoverDesc> hoverDescriptions;
    juce::String infoHeader = "GUIDA INTERATTIVA ATTIVA (Passa il mouse su qualsiasi tasto o manopola)";
    juce::String infoBody   = "Premi 'FISSA VOLUME ORA' mentre suoni per bloccare la soglia al volume attuale, o clicca '? INFO' per l'elenco completo dei tasti.";

    LevelGuardGuideOverlay guideOverlay;
    OrageUpdate::OrageUpdateBadge updateBadge { "levelguard", "1.2.1", "LevelGuard.vst3" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LevelGuardAudioProcessorEditor)
};
