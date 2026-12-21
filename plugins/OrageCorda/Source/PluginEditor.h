#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "../../../shared/OrageTheme.h"
#include "../../../shared/OrageUpdateChecker.h"

//==============================================================================
// Interactive Studio Guide Overlay (Orage Design System)
//==============================================================================
class OrageCordaGuideOverlay : public juce::Component
{
public:
    explicit OrageCordaGuideOverlay (OrageLookAndFeel& lnf)
    {
        tabChannelBtn.setButtonText ("1. SEZIONI ACUSTICA / ELETTRICA");
        tabChannelBtn.setLookAndFeel (&lnf);
        tabChannelBtn.onClick = [this] { activeTab = 0; updateTabs(); repaint(); };
        addAndMakeVisible (tabChannelBtn);

        tabWarpBtn.setButtonText ("2. GUIDA TIMING & HUMAN WARP");
        tabWarpBtn.setLookAndFeel (&lnf);
        tabWarpBtn.onClick = [this] { activeTab = 1; updateTabs(); repaint(); };
        addAndMakeVisible (tabWarpBtn);

        closeBtn.setButtonText ("CHIUDI");
        closeBtn.getProperties().set ("primary", true);
        closeBtn.setLookAndFeel (&lnf);
        closeBtn.onClick = [this] { setVisible (false); };
        addAndMakeVisible (closeBtn);

        updateTabs();
    }

    ~OrageCordaGuideOverlay() override
    {
        tabChannelBtn.setLookAndFeel (nullptr);
        tabWarpBtn.setLookAndFeel (nullptr);
        closeBtn.setLookAndFeel (nullptr);
    }

    void updateTabs()
    {
        tabChannelBtn.setToggleState (activeTab == 0, juce::dontSendNotification);
        tabWarpBtn.setToggleState    (activeTab == 1, juce::dontSendNotification);
    }

    void paint (juce::Graphics& g) override
    {
        using namespace OrageTheme;
        g.fillAll (juce::Colour (0xF2000000));
        auto b = getLocalBounds().reduced (28);

        g.setColour (BG_CARDSTOCK);
        g.fillRoundedRectangle (b.toFloat(), 8.0f);
        g.setColour (HAIRLINE_STRONG);
        g.drawRoundedRectangle (b.toFloat(), 8.0f, 1.0f);

        g.setColour (TEXT_WHITE);
        g.setFont (getOrageLogoFont (22.0f));
        g.drawText ("Orage", b.getX() + 20, b.getY() + 14, 74, 24, juce::Justification::centredLeft);

        g.setColour (AMBER_ACCENT);
        g.setFont (getOrageLogoFont (20.0f));
        g.drawText ("CORDA", b.getX() + 92, b.getY() + 15, 84, 22, juce::Justification::centredLeft);

        g.setColour (TEXT_SECONDARY);
        g.setFont (montserratSemiBold (11.0f, 0.08f));
        g.drawText ("GUIDA RAPIDA STUDIO", b.getX() + 184, b.getY() + 17, 220, 18, juce::Justification::centredLeft);

        g.setColour (HAIRLINE);
        g.drawHorizontalLine (b.getY() + 50, static_cast<float> (b.getX() + 16), static_cast<float> (b.getRight() - 16));

        auto textArea = b.reduced (24).withTrimmedTop (58);
        g.setColour (TEXT_PRIMARY);
        g.setFont (montserratRegular (12.4f, 0.01f));

        if (activeTab == 0)
        {
            const juce::String txt =
                "CHANNEL STRIP DOPPIA SEZIONE PER CHITARRA CANTAUTORALE:\n\n"
                "1. SEZIONE ACUSTICA (Nylon, Steel, Fingerpicking intimo):\n"
                "   - PREAMP & EQ: calore a trasformatori, Taglia Bassi, controllo risonanza Cassa (195 Hz),\n"
                "     Presenza dita/plettro (2.8 kHz), Aria setosa (10.5 kHz) e SETA CORDE dinamica anti-stridio.\n"
                "   - COMPRESSORE OTTICO: morbido e musicale, mantiene vivo il tocco con Mix parallelo e Auto-Gain.\n"
                "   - SPAZIO: Stanza Legno intima, Plate Caldo, Camera Studio, Sala Intima + Delay con Ducking.\n\n"
                "2. SEZIONE ELETTRICA (Clean caldo, Semi-Hollow, Blues-Jazz):\n"
                "   - PREAMP & EQ: saturazione valvolare progressiva (da clean a edge-of-breakup), Corpo (280 Hz),\n"
                "     Morso cantabile (1.7 kHz), Brillantezza (5.8 kHz) e TONO CAB per ammorbidire gli acuti.\n"
                "   - COMPRESSORE STUDIO FET: piu rapido e definito per sustain sui soli e compattezza ritmica.\n"
                "   - SPAZIO: Molla Vintage dedicata da ampli, Plate Caldo, Delay 1/8 Puntato e 1/4 Blues-Jazz.";
            g.drawFittedText (txt, textArea, juce::Justification::topLeft, 24);
        }
        else
        {
            const juce::String txt =
                "COME CONTROLLARE IL GROOVE E FARE WARPING TRASPARENTE E UMANO:\n\n"
                "A) CONTROLLO IN TEMPO REALE (sempre attivo a 0.0 ms di latenza):\n"
                "   - Premi Play nella DAW o suona: l'indicatore in alto nel display mostra subito se sei\n"
                "     in ANTICIPO (sinistra), IN POCKET (zona verde) o in RITARDO (destra) rispetto al BPM.\n\n"
                "B) HUMAN WARP TRASPARENTE (salvato automaticamente nel progetto della DAW):\n"
                "   1. Scegli la GRIGLIA del tuo accompagnamento (1/8, 1/16, 1/8 Terzine o 1/4) e l'eventuale SWING.\n"
                "   2. Posiziona il cursore prima della frase, clicca CATTURA e premi PLAY nella DAW.\n"
                "   3. Al termine della frase premi STOP (o lascia finire il loop): il motore rileva ogni attacco\n"
                "      e ricalcola il timing lasciando INTATTI gli attacchi gia dentro la finestra UMANITA.\n"
                "   4. Gli attacchi delle corde (primi 22 ms) non vengono mai deformati: lo stretch agisce solo\n"
                "      sul sustain tra una nota e l'altra per un suono naturale al 100%.\n"
                "   5. Usa A/B ORIG per confrontare subito Originale vs Warppata, oppure regola FORZA WARP e UMANITA.";
            g.drawFittedText (txt, textArea, juce::Justification::topLeft, 24);
        }
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (28);
        closeBtn.setBounds      (b.getRight() - 96,  b.getY() + 13, 80,  26);
        tabWarpBtn.setBounds    (b.getRight() - 324, b.getY() + 13, 218, 26);
        tabChannelBtn.setBounds (b.getRight() - 562, b.getY() + 13, 228, 26);
    }

private:
    int activeTab = 0;
    juce::TextButton tabChannelBtn, tabWarpBtn, closeBtn;
};

//==============================================================================
// Orage Corda Main Plugin Editor (1200 x 660 px — Industrial Analog Restraint)
//==============================================================================
class OrageCordaAudioProcessorEditor : public juce::AudioProcessorEditor,
                                       private juce::Timer
{
public:
    explicit OrageCordaAudioProcessorEditor (OrageCordaAudioProcessor&);
    ~OrageCordaAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    struct LabeledKnob
    {
        juce::Slider slider;
        juce::Label  titleLabel;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void setupKnob (LabeledKnob& k,
                    const char* paramId,
                    const juce::String& title,
                    const juce::String& suffix,
                    bool bipolar = false,
                    int decimals = 1,
                    int accentTag = 0);

    void layoutKnob (LabeledKnob& k, juce::Rectangle<int> cell);
    void updateSectionLabels (bool isElectric);
    void updateModuleVisualStates();

    void drawPanelFrame (juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& title, bool isActive);
    void drawEqOled     (juce::Graphics& g, juce::Rectangle<int> area, const OrageCordaDSP::ChannelParams& p);
    void drawCompOled   (juce::Graphics& g, juce::Rectangle<int> area, const OrageCordaDSP::ChannelParams& p);
    void drawWarpOled   (juce::Graphics& g, juce::Rectangle<int> area, const OrageCordaDSP::GuitarWarpEngine::WarpParams& wp);

    OrageCordaAudioProcessor& audioProcessor;
    OrageLookAndFeel orageLnf;
    juce::TooltipWindow tooltipWindow { this, 450 };

    // Header Controls
    juce::TextButton sectionAcousticBtn, sectionElectricBtn;
    juce::ComboBox   presetBox;
    juce::TextButton guideBtn;
    juce::TextButton bypassBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt;

    // Module Power Toggles
    juce::TextButton modEqBtn, modCompBtn, modWarpBtn, modDelayBtn, modReverbBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> modEqAtt, modCompAtt, modWarpAtt, modDelayAtt, modReverbAtt;

    // Module 1: Preamp & EQ (6 knobs)
    LabeledKnob warmthKnob, hpfKnob, lowMidKnob, highMidKnob, airKnob, silkCabKnob;

    // Module 2: Compressor & Output (5 knobs)
    LabeledKnob compThreshKnob, compAmtKnob, compAtkKnob, compMixKnob, outGainKnob;

    // Module 3: Timing & Human Warp
    juce::ComboBox   warpGridBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> warpGridAtt;
    juce::TextButton warpCaptureBtn, warpAbBtn, warpResetBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> warpAbAtt;
    LabeledKnob      warpStrengthKnob, warpPocketKnob, warpSwingKnob, warpSensKnob;

    // Module 4: Delay
    juce::ComboBox   delayTypeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> delayTypeAtt;
    LabeledKnob      delayMixKnob, delayFbKnob, delayToneKnob, delayDuckKnob;

    // Module 5: Reverb
    juce::ComboBox   reverbTypeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> reverbTypeAtt;
    LabeledKnob      reverbMixKnob, reverbDecayKnob, reverbPreKnob, reverbToneKnob;

    // Cached panel / OLED bounds
    juce::Rectangle<int> eqPanelRect, compPanelRect, warpPanelRect, delayPanelRect, reverbPanelRect;
    juce::Rectangle<int> eqOledRect, compOledRect, warpOledRect;

    // Guide overlay + Orage auto-update badge
    OrageCordaGuideOverlay guideOverlay { orageLnf };
    OrageUpdate::OrageUpdateBadge updateBadge { "corda", "1.0.0", "Orage Corda.vst3" };

    int lastVisualSection = -1;
    bool updatingPresetBox = false;
    juce::String statusLineText { "Pronto - Sezione Acustica - Suona o premi Play per misurare il groove live" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OrageCordaAudioProcessorEditor)
};
