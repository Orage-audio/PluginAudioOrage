#include "PluginEditor.h"
#include <cmath>

using namespace OrageCordaParams;
using namespace OrageTheme;

namespace
{
    inline float linToMeterNorm (float lin) noexcept
    {
        if (lin <= 1.0e-5f) return 0.0f;
        const float db = 20.0f * std::log10 (lin);
        return juce::jlimit (0.0f, 1.0f, (db + 54.0f) / 57.0f);
    }
}

OrageCordaAudioProcessorEditor::OrageCordaAudioProcessorEditor (OrageCordaAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setSize (1200, 660);

    //--------------------------------------------------------------------------
    // Header: Dual Guitar Section Switch (Acustica / Elettrica)
    //--------------------------------------------------------------------------
    sectionAcousticBtn.setButtonText ("ACUSTICA");
    sectionAcousticBtn.setClickingTogglesState (false);
    sectionAcousticBtn.getProperties().set ("scaleTab", true);
    sectionAcousticBtn.setLookAndFeel (&orageLnf);
    sectionAcousticBtn.onClick = [this]
    {
        if (auto* param = audioProcessor.apvts.getParameter (GUITAR_SECTION))
            param->setValueNotifyingHost (0.0f);
    };
    addAndMakeVisible (sectionAcousticBtn);

    sectionElectricBtn.setButtonText ("ELETTRICA");
    sectionElectricBtn.setClickingTogglesState (false);
    sectionElectricBtn.getProperties().set ("scaleTab", true);
    sectionElectricBtn.setLookAndFeel (&orageLnf);
    sectionElectricBtn.onClick = [this]
    {
        if (auto* param = audioProcessor.apvts.getParameter (GUITAR_SECTION))
            param->setValueNotifyingHost (1.0f);
    };
    addAndMakeVisible (sectionElectricBtn);

    // Preset ComboBox
    presetBox.setLookAndFeel (&orageLnf);
    const auto presetNames = OrageCordaAudioProcessor::getPresetNames();
    for (int i = 0; i < presetNames.size(); ++i)
        presetBox.addItem (presetNames[i], i + 1);
    presetBox.setSelectedId (audioProcessor.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this]
    {
        if (updatingPresetBox) return;
        const int idx = presetBox.getSelectedId() - 1;
        if (idx >= 0)
            audioProcessor.loadPreset (idx);
    };
    addAndMakeVisible (presetBox);

    guideBtn.setButtonText ("GUIDA");
    guideBtn.setLookAndFeel (&orageLnf);
    guideBtn.onClick = [this] { guideOverlay.setVisible (true); guideOverlay.toFront (true); };
    addAndMakeVisible (guideBtn);

    bypassBtn.setButtonText ("BYPASS");
    bypassBtn.setClickingTogglesState (true);
    bypassBtn.getProperties().set ("bypassBtn", true);
    bypassBtn.setLookAndFeel (&orageLnf);
    addAndMakeVisible (bypassBtn);
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (audioProcessor.apvts, BYPASS_ALL, bypassBtn);

    //--------------------------------------------------------------------------
    // Module Power Toggles
    //--------------------------------------------------------------------------
    auto initPowerBtn = [this] (juce::TextButton& b, const juce::String& label, const char* paramId,
                                std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>& att, int ledTag)
    {
        b.setButtonText (label);
        b.setClickingTogglesState (true);
        b.getProperties().set ("modPower", true);
        b.getProperties().set ("ledTag", ledTag);
        b.setLookAndFeel (&orageLnf);
        addAndMakeVisible (b);
        att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (audioProcessor.apvts, paramId, b);
    };

    initPowerBtn (modEqBtn,     "EQ",     MOD_EQ,     modEqAtt,     0);
    initPowerBtn (modCompBtn,   "COMP",   MOD_COMP,   modCompAtt,   0);
    initPowerBtn (modWarpBtn,   "WARP",   MOD_WARP,   modWarpAtt,   1);
    initPowerBtn (modDelayBtn,  "DELAY",  MOD_DELAY,  modDelayAtt,  2);
    initPowerBtn (modReverbBtn, "REVERB", MOD_REVERB, modReverbAtt, 0);

    //--------------------------------------------------------------------------
    // Module 1: Preamp & EQ Knobs
    //--------------------------------------------------------------------------
    setupKnob (warmthKnob,  WARMTH,      "CALORE",       "%",   false, 0, 0);
    setupKnob (hpfKnob,     EQ_HPF,      "TAGLIA BASSI", " Hz", false, 0, 0);
    setupKnob (lowMidKnob,  EQ_LOWMID,   "CASSA",        " dB", true,  1, 0);
    setupKnob (highMidKnob, EQ_HIGHMID,  "PRESENZA",     " dB", true,  1, 0);
    setupKnob (airKnob,     EQ_AIR,      "ARIA",         " dB", true,  1, 0);
    setupKnob (silkCabKnob, EQ_SILK_CAB, "SETA CORDE",   "%",   false, 0, 0);

    //--------------------------------------------------------------------------
    // Module 2: Compressor & Output Knobs
    //--------------------------------------------------------------------------
    setupKnob (compThreshKnob, COMP_THRESH, "SOGLIA",    " dB", false, 1, 0);
    setupKnob (compAmtKnob,    COMP_AMOUNT, "INTENSITA", "%",   false, 0, 0);
    setupKnob (compAtkKnob,    COMP_ATTACK, "ATTACCO",   " ms", false, 0, 0);
    setupKnob (compMixKnob,    COMP_MIX,    "MIX PAR.",  "%",   false, 0, 0);
    setupKnob (outGainKnob,    OUT_GAIN,    "USCITA",    " dB", true,  1, 0);

    //--------------------------------------------------------------------------
    // Module 3: Timing & Human Warp
    //--------------------------------------------------------------------------
    warpGridBox.setLookAndFeel (&orageLnf);
    warpGridBox.addItem ("Griglia 1/4",    1);
    warpGridBox.addItem ("Griglia 1/8",    2);
    warpGridBox.addItem ("Griglia 1/16",   3);
    warpGridBox.addItem ("1/8 Terzine",    4);
    addAndMakeVisible (warpGridBox);
    warpGridAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (audioProcessor.apvts, WARP_GRID, warpGridBox);

    warpCaptureBtn.setButtonText ("CATTURA");
    warpCaptureBtn.getProperties().set ("primary", true);
    warpCaptureBtn.setLookAndFeel (&orageLnf);
    warpCaptureBtn.setTooltip ("Clicca CATTURA e premi Play nella DAW per analizzare e riallineare la chitarra in modo umano.");
    warpCaptureBtn.onClick = [this] { audioProcessor.toggleWarpCapture(); repaint(); };
    addAndMakeVisible (warpCaptureBtn);

    warpAbBtn.setButtonText ("A/B ORIG");
    warpAbBtn.setClickingTogglesState (true);
    warpAbBtn.setLookAndFeel (&orageLnf);
    warpAbBtn.setTooltip ("Confronta istantaneamente la ripresa originale con la versione warppata.");
    addAndMakeVisible (warpAbBtn);
    warpAbAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (audioProcessor.apvts, WARP_AB_ORIG, warpAbBtn);

    warpResetBtn.setButtonText ("RESET");
    warpResetBtn.setLookAndFeel (&orageLnf);
    warpResetBtn.onClick = [this] { audioProcessor.clearWarpCapture(); repaint(); };
    addAndMakeVisible (warpResetBtn);

    setupKnob (warpStrengthKnob, WARP_STRENGTH, "FORZA WARP",  "%",   false, 0, 1);
    setupKnob (warpPocketKnob,   WARP_POCKET,   "UMANITA",     " ms", false, 1, 1);
    setupKnob (warpSwingKnob,    WARP_SWING,    "SWING",       "%",   false, 0, 1);
    setupKnob (warpSensKnob,     WARP_SENS,     "SENSIBILITA", "%",   false, 0, 1);

    //--------------------------------------------------------------------------
    // Module 4: Delay
    //--------------------------------------------------------------------------
    delayTypeBox.setLookAndFeel (&orageLnf);
    delayTypeBox.addItem ("Nastro Slap",   1);
    delayTypeBox.addItem ("1/8 Morbido",   2);
    delayTypeBox.addItem ("1/4 Cantautore",3);
    delayTypeBox.addItem ("Stereo Aria",   4);
    addAndMakeVisible (delayTypeBox);
    delayTypeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (audioProcessor.apvts, DELAY_TYPE, delayTypeBox);

    setupKnob (delayMixKnob,  DELAY_MIX,      "MIX",         "%", false, 0, 2);
    setupKnob (delayFbKnob,   DELAY_FEEDBACK, "RIPETIZIONI", "%", false, 0, 2);
    setupKnob (delayToneKnob, DELAY_TONE,     "TONO",        "%", false, 0, 2);
    setupKnob (delayDuckKnob, DELAY_DUCK,     "DUCKING",     "%", false, 0, 2);

    //--------------------------------------------------------------------------
    // Module 5: Reverb
    //--------------------------------------------------------------------------
    reverbTypeBox.setLookAndFeel (&orageLnf);
    reverbTypeBox.addItem ("Stanza Legno",  1);
    reverbTypeBox.addItem ("Plate Caldo",   2);
    reverbTypeBox.addItem ("Camera Studio", 3);
    reverbTypeBox.addItem ("Sala Intima",   4);
    addAndMakeVisible (reverbTypeBox);
    reverbTypeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (audioProcessor.apvts, REVERB_TYPE, reverbTypeBox);

    setupKnob (reverbMixKnob,   REVERB_MIX,      "MIX",         "%",   false, 0, 0);
    setupKnob (reverbDecayKnob, REVERB_DECAY,    "DECADIMENTO", "%",   false, 0, 0);
    setupKnob (reverbPreKnob,   REVERB_PREDELAY, "PRE-DELAY",   " ms", false, 0, 0);
    setupKnob (reverbToneKnob,  REVERB_TONE,     "TONO",        "%",   false, 0, 0);

    // Overlay & Update Badge
    addChildComponent (guideOverlay);
    addChildComponent (updateBadge);

    updateSectionLabels (false);
    updateModuleVisualStates();
    timerCallback();
    startTimerHz (30);
}

OrageCordaAudioProcessorEditor::~OrageCordaAudioProcessorEditor()
{
    stopTimer();

    sectionAcousticBtn.setLookAndFeel (nullptr);
    sectionElectricBtn.setLookAndFeel (nullptr);
    presetBox.setLookAndFeel (nullptr);
    guideBtn.setLookAndFeel (nullptr);
    bypassBtn.setLookAndFeel (nullptr);

    modEqBtn.setLookAndFeel (nullptr);
    modCompBtn.setLookAndFeel (nullptr);
    modWarpBtn.setLookAndFeel (nullptr);
    modDelayBtn.setLookAndFeel (nullptr);
    modReverbBtn.setLookAndFeel (nullptr);

    warpGridBox.setLookAndFeel (nullptr);
    warpCaptureBtn.setLookAndFeel (nullptr);
    warpAbBtn.setLookAndFeel (nullptr);
    warpResetBtn.setLookAndFeel (nullptr);

    delayTypeBox.setLookAndFeel (nullptr);
    reverbTypeBox.setLookAndFeel (nullptr);

    LabeledKnob* allKnobs[] = {
        &warmthKnob, &hpfKnob, &lowMidKnob, &highMidKnob, &airKnob, &silkCabKnob,
        &compThreshKnob, &compAmtKnob, &compAtkKnob, &compMixKnob, &outGainKnob,
        &warpStrengthKnob, &warpPocketKnob, &warpSwingKnob, &warpSensKnob,
        &delayMixKnob, &delayFbKnob, &delayToneKnob, &delayDuckKnob,
        &reverbMixKnob, &reverbDecayKnob, &reverbPreKnob, &reverbToneKnob
    };
    for (auto* k : allKnobs)
        k->slider.setLookAndFeel (nullptr);
}

void OrageCordaAudioProcessorEditor::setupKnob (LabeledKnob& k,
                                                const char* paramId,
                                                const juce::String& title,
                                                const juce::String& suffix,
                                                bool bipolar,
                                                int decimals,
                                                int accentTag)
{
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    k.slider.setLookAndFeel (&orageLnf);
    k.slider.getProperties().set ("bipolar", bipolar);
    k.slider.getProperties().set ("accentTag", accentTag);
    k.slider.getProperties().set ("moduleActive", true);

    addAndMakeVisible (k.slider);

    k.titleLabel.setText (title, juce::dontSendNotification);
    k.titleLabel.setJustificationType (juce::Justification::centred);
    k.titleLabel.setFont (montserratSemiBold (10.0f, 0.07f));
    k.titleLabel.setColour (juce::Label::textColourId, TEXT_SECONDARY);
    addAndMakeVisible (k.titleLabel);

    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, paramId, k.slider);

    // Must be assigned AFTER SliderAttachment so custom unit suffixes are preserved!
    k.slider.textFromValueFunction = [suffix, bipolar, decimals] (double v) -> juce::String
    {
        juce::String prefix = (bipolar && v > 0.05) ? "+" : "";
        if (decimals <= 0)
            return prefix + juce::String (static_cast<int> (std::round (v))) + suffix;
        return prefix + juce::String (v, decimals) + suffix;
    };
    k.slider.updateText();
}

void OrageCordaAudioProcessorEditor::layoutKnob (LabeledKnob& k, juce::Rectangle<int> cell)
{
    k.titleLabel.setBounds (cell.getX(), cell.getY(), cell.getWidth(), 16);
    k.slider.setBounds     (cell.getX(), cell.getY() + 15, cell.getWidth(), cell.getHeight() - 15);
}

void OrageCordaAudioProcessorEditor::updateSectionLabels (bool isElectric)
{
    sectionAcousticBtn.setToggleState (! isElectric, juce::dontSendNotification);
    sectionElectricBtn.setToggleState (isElectric,   juce::dontSendNotification);

    if (! isElectric)
    {
        warmthKnob.titleLabel.setText  ("CALORE",       juce::dontSendNotification);
        lowMidKnob.titleLabel.setText  ("CASSA 195Hz",  juce::dontSendNotification);
        highMidKnob.titleLabel.setText ("PRESENZA",     juce::dontSendNotification);
        airKnob.titleLabel.setText     ("ARIA 10k",     juce::dontSendNotification);
        silkCabKnob.titleLabel.setText ("SETA CORDE",   juce::dontSendNotification);

        delayTypeBox.changeItemText (2, "1/8 Morbido");
        delayTypeBox.changeItemText (3, "1/4 Cantautore");
        reverbTypeBox.changeItemText (1, "Stanza Legno");
        reverbTypeBox.changeItemText (3, "Camera Studio");
    }
    else
    {
        warmthKnob.titleLabel.setText  ("VALVOLA",      juce::dontSendNotification);
        lowMidKnob.titleLabel.setText  ("CORPO 280Hz",  juce::dontSendNotification);
        highMidKnob.titleLabel.setText ("MORSO 1.7k",   juce::dontSendNotification);
        airKnob.titleLabel.setText     ("BRILL. 5.8k",  juce::dontSendNotification);
        silkCabKnob.titleLabel.setText ("TONO CAB",     juce::dontSendNotification);

        delayTypeBox.changeItemText (2, "1/8 Puntato");
        delayTypeBox.changeItemText (3, "1/4 Blues-Jazz");
        reverbTypeBox.changeItemText (1, "Molla Vintage");
        reverbTypeBox.changeItemText (3, "Stanza Studio");
    }
}

void OrageCordaAudioProcessorEditor::updateModuleVisualStates()
{
    const bool byp    = bypassBtn.getToggleState();
    const bool eqOn   = ! byp && modEqBtn.getToggleState();
    const bool compOn = ! byp && modCompBtn.getToggleState();
    const bool warpOn = ! byp && modWarpBtn.getToggleState();
    const bool delOn  = ! byp && modDelayBtn.getToggleState();
    const bool revOn  = ! byp && modReverbBtn.getToggleState();

    auto setGroup = [] (std::initializer_list<LabeledKnob*> list, bool active)
    {
        for (auto* k : list)
        {
            k->slider.getProperties().set ("moduleActive", active);
            k->titleLabel.setColour (juce::Label::textColourId, active ? TEXT_SECONDARY : TEXT_MUTED);
        }
    };

    setGroup ({ &warmthKnob, &hpfKnob, &lowMidKnob, &highMidKnob, &airKnob, &silkCabKnob }, eqOn);
    setGroup ({ &compThreshKnob, &compAmtKnob, &compAtkKnob, &compMixKnob }, compOn);
    outGainKnob.slider.getProperties().set ("moduleActive", ! byp);
    setGroup ({ &warpStrengthKnob, &warpPocketKnob, &warpSwingKnob, &warpSensKnob }, warpOn);
    setGroup ({ &delayMixKnob, &delayFbKnob, &delayToneKnob, &delayDuckKnob }, delOn);
    setGroup ({ &reverbMixKnob, &reverbDecayKnob, &reverbPreKnob, &reverbToneKnob }, revOn);
}

void OrageCordaAudioProcessorEditor::resized()
{
    const int w = getWidth();
    const int h = getHeight();

    // Header (y: 0..54)
    sectionAcousticBtn.setBounds (296, 12, 118, 30);
    sectionElectricBtn.setBounds (418, 12, 118, 30);

    presetBox.setBounds (564, 13, 306, 28);
    guideBtn.setBounds  (884, 13, 84,  28);
    bypassBtn.setBounds (978, 13, 96,  28);

    // Row 1 Panels (y: 62..330, h: 268)
    eqPanelRect   = { 16,  62, 660, 268 };
    compPanelRect = { 688, 62, 496, 268 };

    // Row 2 Panels (y: 342..618, h: 276)
    warpPanelRect   = { 16,  342, 588, 276 };
    delayPanelRect  = { 616, 342, 278, 276 };
    reverbPanelRect = { 906, 342, 278, 276 };

    //--------------------------------------------------------------------------
    // Module 1: Preamp & EQ
    //--------------------------------------------------------------------------
    {
        auto inner = eqPanelRect.reduced (14, 10);
        modEqBtn.setBounds (inner.getX(), inner.getY() + 2, 72, 24);
        eqOledRect = { inner.getX(), inner.getY() + 34, inner.getWidth(), 88 };

        const int knobY = eqOledRect.getBottom() + 10;
        const int knobH = eqPanelRect.getBottom() - knobY - 10;
        const int cellW = inner.getWidth() / 6;
        LabeledKnob* eqKnobs[6] = { &warmthKnob, &hpfKnob, &lowMidKnob, &highMidKnob, &airKnob, &silkCabKnob };
        for (int i = 0; i < 6; ++i)
            layoutKnob (*eqKnobs[i], { inner.getX() + i * cellW, knobY, cellW, knobH });
    }

    //--------------------------------------------------------------------------
    // Module 2: Compressor & Output
    //--------------------------------------------------------------------------
    {
        auto inner = compPanelRect.reduced (14, 10);
        modCompBtn.setBounds (inner.getX(), inner.getY() + 2, 82, 24);
        compOledRect = { inner.getX(), inner.getY() + 34, inner.getWidth(), 88 };

        const int knobY = compOledRect.getBottom() + 10;
        const int knobH = compPanelRect.getBottom() - knobY - 10;
        const int cellW = inner.getWidth() / 5;
        LabeledKnob* compKnobs[5] = { &compThreshKnob, &compAmtKnob, &compAtkKnob, &compMixKnob, &outGainKnob };
        for (int i = 0; i < 5; ++i)
            layoutKnob (*compKnobs[i], { inner.getX() + i * cellW, knobY, cellW, knobH });
    }

    //--------------------------------------------------------------------------
    // Module 3: Timing & Human Warp
    //--------------------------------------------------------------------------
    {
        auto inner = warpPanelRect.reduced (14, 10);
        const int topY = inner.getY() + 2;
        modWarpBtn.setBounds     (inner.getX(), topY, 78, 24);
        warpGridBox.setBounds    (inner.getX() + 194, topY, 110, 24);
        warpCaptureBtn.setBounds (inner.getX() + 312, topY, 96,  24);
        warpAbBtn.setBounds      (inner.getX() + 414, topY, 78,  24);
        warpResetBtn.setBounds   (inner.getX() + 498, topY, 62,  24);

        warpOledRect = { inner.getX(), inner.getY() + 34, inner.getWidth(), 106 };

        const int knobY = warpOledRect.getBottom() + 8;
        const int knobH = warpPanelRect.getBottom() - knobY - 8;
        const int cellW = inner.getWidth() / 4;
        LabeledKnob* wKnobs[4] = { &warpStrengthKnob, &warpPocketKnob, &warpSwingKnob, &warpSensKnob };
        for (int i = 0; i < 4; ++i)
            layoutKnob (*wKnobs[i], { inner.getX() + i * cellW, knobY, cellW, knobH });
    }

    //--------------------------------------------------------------------------
    // Module 4: Delay (2x2 knobs)
    //--------------------------------------------------------------------------
    {
        auto inner = delayPanelRect.reduced (12, 10);
        modDelayBtn.setBounds  (inner.getX(), inner.getY() + 2, 82, 24);
        delayTypeBox.setBounds (inner.getX() + 90, inner.getY() + 2, inner.getWidth() - 90, 24);

        const int gridY = inner.getY() + 34;
        const int gridH = delayPanelRect.getBottom() - gridY - 8;
        const int cw = inner.getWidth() / 2;
        const int ch = gridH / 2;
        layoutKnob (delayMixKnob,  { inner.getX(),      gridY,      cw, ch });
        layoutKnob (delayFbKnob,   { inner.getX() + cw, gridY,      cw, ch });
        layoutKnob (delayToneKnob, { inner.getX(),      gridY + ch, cw, ch });
        layoutKnob (delayDuckKnob, { inner.getX() + cw, gridY + ch, cw, ch });
    }

    //--------------------------------------------------------------------------
    // Module 5: Reverb (2x2 knobs)
    //--------------------------------------------------------------------------
    {
        auto inner = reverbPanelRect.reduced (12, 10);
        modReverbBtn.setBounds  (inner.getX(), inner.getY() + 2, 88, 24);
        reverbTypeBox.setBounds (inner.getX() + 94, inner.getY() + 2, inner.getWidth() - 94, 24);

        const int gridY = inner.getY() + 34;
        const int gridH = reverbPanelRect.getBottom() - gridY - 8;
        const int cw = inner.getWidth() / 2;
        const int ch = gridH / 2;
        layoutKnob (reverbMixKnob,   { inner.getX(),      gridY,      cw, ch });
        layoutKnob (reverbDecayKnob, { inner.getX() + cw, gridY,      cw, ch });
        layoutKnob (reverbPreKnob,   { inner.getX(),      gridY + ch, cw, ch });
        layoutKnob (reverbToneKnob,  { inner.getX() + cw, gridY + ch, cw, ch });
    }

    guideOverlay.setBounds (getLocalBounds());
    updateBadge.setBounds  (w - 148, h - 27, 132, 20);
}

void OrageCordaAudioProcessorEditor::timerCallback()
{
    const auto bpm = audioProcessor.getLastHostBpm();
    const auto chParams = audioProcessor.buildChannelParamsSnapshot (bpm);

    if (chParams.guitarSection != lastVisualSection)
    {
        lastVisualSection = chParams.guitarSection;
        updateSectionLabels (lastVisualSection == 1);
    }

    // Update Capture button text based on Warp state
    const auto wState = audioProcessor.getWarpEngine().getState();
    switch (wState)
    {
        case OrageCordaDSP::GuitarWarpEngine::State::Armed:
            warpCaptureBtn.setButtonText ("IN ATTESA...");
            break;
        case OrageCordaDSP::GuitarWarpEngine::State::Capturing:
            warpCaptureBtn.setButtonText ("STOP CATT.");
            break;
        case OrageCordaDSP::GuitarWarpEngine::State::Processing:
            warpCaptureBtn.setButtonText ("ANALISI...");
            break;
        case OrageCordaDSP::GuitarWarpEngine::State::Ready:
            warpCaptureBtn.setButtonText ("RICATTURA");
            break;
        default:
            warpCaptureBtn.setButtonText ("CATTURA");
            break;
    }

    // Update contextual status line
    const juce::String secLabel = (chParams.guitarSection == 0) ? "Sezione Acustica (Opto + Stanza Legno)"
                                                                : "Sezione Elettrica (Valvola + FET + Molla)";
    if (chParams.bypassAll)
        statusLineText = "BYPASS ATTIVO - Segnale diretto non processato";
    else if (wState == OrageCordaDSP::GuitarWarpEngine::State::Armed)
        statusLineText = "Human Warp armato - Premi PLAY nella DAW per registrare la frase di chitarra";
    else if (wState == OrageCordaDSP::GuitarWarpEngine::State::Capturing)
        statusLineText = "Cattura in corso - Suona o lascia scorrere la frase, poi premi STOP per riallineare";
    else if (wState == OrageCordaDSP::GuitarWarpEngine::State::Ready)
        statusLineText = secLabel + "  |  Human Warp attivo e salvato nel progetto (" + juce::String (static_cast<int> (std::round (bpm))) + " BPM)";
    else
        statusLineText = secLabel + "  |  Groove meter live attivo (" + juce::String (static_cast<int> (std::round (bpm))) + " BPM)";

    updateModuleVisualStates();
    repaint();
}

void OrageCordaAudioProcessorEditor::drawPanelFrame (juce::Graphics& g,
                                                     juce::Rectangle<int> bounds,
                                                     const juce::String& title,
                                                     bool isActive)
{
    auto rf = bounds.toFloat();
    g.setColour (BG_CARDSTOCK);
    g.fillRoundedRectangle (rf, 6.0f);
    drawCardstockGrain (g, bounds);

    g.setColour (isActive ? HAIRLINE_STRONG.withAlpha (0.35f) : HAIRLINE);
    g.drawRoundedRectangle (rf.reduced (0.5f), 6.0f, 1.0f);

    // Subtle Orage top accent hairline
    if (isActive)
    {
        g.setColour (AMBER_ACCENT.withAlpha (0.55f));
        g.fillRect (rf.getX() + 14.0f, rf.getY(), 46.0f, 1.5f);
    }

    // Header separator line
    g.setColour (HAIRLINE);
    g.drawHorizontalLine (bounds.getY() + 40, rf.getX() + 12.0f, rf.getRight() - 12.0f);

    if (title.isNotEmpty())
    {
        g.setColour (isActive ? TEXT_PRIMARY : TEXT_MUTED);
        g.setFont (montserratSemiBold (10.8f, 0.10f));
        g.drawText (title, bounds.getX() + 106, bounds.getY() + 12, 240, 22, juce::Justification::centredLeft);
    }
}

void OrageCordaAudioProcessorEditor::drawEqOled (juce::Graphics& g,
                                                 juce::Rectangle<int> area,
                                                 const OrageCordaDSP::ChannelParams& p)
{
    auto rf = area.toFloat();
    g.setColour (BG_BLACK);
    g.fillRoundedRectangle (rf, 4.0f);
    g.setColour (HAIRLINE);
    g.drawRoundedRectangle (rf.reduced (0.5f), 4.0f, 1.0f);

    const float padX = 8.0f;
    const float padY = 8.0f;
    const float gx = rf.getX() + padX;
    const float gy = rf.getY() + padY;
    const float gw = rf.getWidth() - padX * 2.0f;
    const float gh = rf.getHeight() - padY * 2.0f - 10.0f;
    const float midY = gy + gh * 0.5f;

    // Frequency grid lines (60, 200, 1k, 3k, 10k)
    static constexpr double kGridFreqs[5] = { 60.0, 200.0, 1000.0, 3000.0, 10000.0 };
    static constexpr const char* kGridLabels[5] = { "60", "200", "1k", "3k", "10k" };

    auto freqToX = [&] (double f) -> float
    {
        const double norm = (std::log10 (f) - std::log10 (25.0)) / (std::log10 (18000.0) - std::log10 (25.0));
        return gx + static_cast<float> (juce::jlimit (0.0, 1.0, norm)) * gw;
    };

    g.setFont (montserratRegular (9.0f, 0.02f));
    for (int i = 0; i < 5; ++i)
    {
        const float x = freqToX (kGridFreqs[i]);
        g.setColour (HAIRLINE.withAlpha (0.65f));
        g.drawVerticalLine (static_cast<int> (x), gy, gy + gh);
        g.setColour (TEXT_MUTED);
        g.drawText (kGridLabels[i], static_cast<int> (x - 16), static_cast<int> (gy + gh + 1), 32, 11, juce::Justification::centred);
    }

    // 0 dB center line
    g.setColour (HAIRLINE_STRONG.withAlpha (0.4f));
    g.drawHorizontalLine (static_cast<int> (midY), gx, gx + gw);

    // Compute analytical EQ response curve
    const bool active = (! p.bypassAll && p.eqOn);
    juce::Path curvePath;
    juce::Path fillPath;
    const int numPts = 120;
    const double sr = audioProcessor.getCurrentSampleRate();

    for (int i = 0; i <= numPts; ++i)
    {
        const double t = static_cast<double> (i) / static_cast<double> (numPts);
        const double f = 25.0 * std::pow (18000.0 / 25.0, t);
        const float db = active ? OrageCordaDSP::PreampEqEngine::computeDisplayMagnitudeDb (p, sr, f) : 0.0f;
        const float normY = juce::jlimit (-1.0f, 1.0f, db / 12.0f);
        const float px = gx + static_cast<float> (t) * gw;
        const float py = midY - normY * (gh * 0.48f);

        if (i == 0)
        {
            curvePath.startNewSubPath (px, py);
            fillPath.startNewSubPath (px, midY);
            fillPath.lineTo (px, py);
        }
        else
        {
            curvePath.lineTo (px, py);
            fillPath.lineTo (px, py);
        }
    }
    fillPath.lineTo (gx + gw, midY);
    fillPath.closeSubPath();

    g.setColour ((active ? AMBER_ACCENT : TEXT_MUTED).withAlpha (0.14f));
    g.fillPath (fillPath);

    g.setColour (active ? AMBER_ACCENT : TEXT_MUTED);
    g.strokePath (curvePath, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Dynamic String Silk live indicator (Acoustic) or Cab badge (Electric)
    const juce::String badgeText = (p.guitarSection == 0)
        ? ("ACUSTICA  |  SETA " + juce::String (audioProcessor.getChannelEngine().getSilkGrDb(), 1) + " dB")
        : ("ELETTRICA  |  VALVOLA " + juce::String (static_cast<int> (std::round (p.warmth * 100.0f))) + "%");
    g.setColour (active ? TEXT_SECONDARY : TEXT_MUTED);
    g.setFont (montserratSemiBold (9.5f, 0.06f));
    g.drawText (badgeText, area.getRight() - 210, area.getY() + 4, 202, 14, juce::Justification::centredRight);
}

void OrageCordaAudioProcessorEditor::drawCompOled (juce::Graphics& g,
                                                   juce::Rectangle<int> area,
                                                   const OrageCordaDSP::ChannelParams& p)
{
    auto rf = area.toFloat();
    g.setColour (BG_BLACK);
    g.fillRoundedRectangle (rf, 4.0f);
    g.setColour (HAIRLINE);
    g.drawRoundedRectangle (rf.reduced (0.5f), 4.0f, 1.0f);

    const bool active = (! p.bypassAll && p.compOn);
    const float grDb = audioProcessor.getChannelEngine().getCompGrDb();

    // Top half: Scrolling Gain Reduction trace (0 .. -12 dB)
    const float gx = rf.getX() + 10.0f;
    const float gy = rf.getY() + 8.0f;
    const float gw = rf.getWidth() - 20.0f;
    const float gh = 40.0f;

    g.setColour (HAIRLINE.withAlpha (0.55f));
    g.drawHorizontalLine (static_cast<int> (gy), gx, gx + gw);
    g.drawHorizontalLine (static_cast<int> (gy + gh * 0.5f), gx, gx + gw);
    g.drawHorizontalLine (static_cast<int> (gy + gh), gx, gx + gw);

    std::array<float, OrageCordaDSP::GuitarChannelEngine::kGrHistorySize> hist {};
    audioProcessor.getChannelEngine().copyGrHistory (hist);

    juce::Path grPath, grFill;
    const int n = OrageCordaDSP::GuitarChannelEngine::kGrHistorySize;
    for (int i = 0; i < n; ++i)
    {
        const float px = gx + (static_cast<float> (i) / static_cast<float> (n - 1)) * gw;
        const float norm = juce::jlimit (0.0f, 1.0f, -hist[static_cast<size_t> (i)] / 12.0f);
        const float py = gy + norm * gh;
        if (i == 0)
        {
            grPath.startNewSubPath (px, py);
            grFill.startNewSubPath (px, gy);
            grFill.lineTo (px, py);
        }
        else
        {
            grPath.lineTo (px, py);
            grFill.lineTo (px, py);
        }
    }
    grFill.lineTo (gx + gw, gy);
    grFill.closeSubPath();

    g.setColour ((active ? AMBER_ACCENT : TEXT_MUTED).withAlpha (0.20f));
    g.fillPath (grFill);
    g.setColour (active ? AMBER_ACCENT : TEXT_MUTED);
    g.strokePath (grPath, juce::PathStrokeType (1.6f));

    // GR numeric readout
    g.setColour (active ? AMBER_ACCENT : TEXT_MUTED);
    g.setFont (montserratSemiBold (10.5f, 0.04f));
    g.drawText ("GR " + juce::String (grDb, 1) + " dB", area.getRight() - 102, area.getY() + 6, 94, 15, juce::Justification::centredRight);

    // Bottom half: Clean IN & OUT horizontal stereo bar meters
    auto drawMeterBar = [&] (const juce::String& lbl, float lvlL, float lvlR, float barY)
    {
        g.setColour (TEXT_MUTED);
        g.setFont (montserratSemiBold (9.0f, 0.06f));
        g.drawText (lbl, static_cast<int> (gx), static_cast<int> (barY - 1), 28, 12, juce::Justification::centredLeft);

        const float bx = gx + 32.0f;
        const float bw = gw - 32.0f;
        const float nL = linToMeterNorm (lvlL);
        const float nR = linToMeterNorm (lvlR);

        auto paintStrip = [&] (float yPos, float norm)
        {
            g.setColour (juce::Colour (0xFF1C1E24));
            g.fillRoundedRectangle (bx, yPos, bw, 4.0f, 2.0f);
            if (norm > 0.005f)
            {
                const juce::Colour c = (norm > 0.92f) ? LED_RED : ((norm > 0.75f) ? LED_AMBER : LED_GREEN);
                g.setColour (c);
                g.fillRoundedRectangle (bx, yPos, bw * norm, 4.0f, 2.0f);
            }
        };
        paintStrip (barY,        nL);
        paintStrip (barY + 5.5f, nR);
    };

    const auto& eng = audioProcessor.getChannelEngine();
    drawMeterBar ("IN",  eng.getInLevelL(),  eng.getInLevelR(),  gy + gh + 8.0f);
    drawMeterBar ("OUT", eng.getOutLevelL(), eng.getOutLevelR(), gy + gh + 22.0f);
}

void OrageCordaAudioProcessorEditor::drawWarpOled (juce::Graphics& g,
                                                   juce::Rectangle<int> area,
                                                   const OrageCordaDSP::GuitarWarpEngine::WarpParams& wp)
{
    auto rf = area.toFloat();
    g.setColour (BG_BLACK);
    g.fillRoundedRectangle (rf, 4.0f);
    g.setColour (HAIRLINE);
    g.drawRoundedRectangle (rf.reduced (0.5f), 4.0f, 1.0f);

    const auto snap = audioProcessor.getWarpEngine().getDisplaySnapshot();
    const bool modOn = (! bypassBtn.getToggleState()) && wp.moduleOn;

    //--------------------------------------------------------------------------
    // Top Strip (28 px): Live Pocket Gauge (ANTICIPO <--- POCKET ---> RITARDO)
    //--------------------------------------------------------------------------
    const float px = rf.getX() + 10.0f;
    const float py = rf.getY() + 6.0f;
    const float pw = rf.getWidth() - 20.0f;

    // Status label on top right + mode on top left
    juce::String leftText;
    juce::Colour statusCol = TEXT_SECONDARY;
    if (snap.state == OrageCordaDSP::GuitarWarpEngine::State::Armed)
    {
        leftText = "ARMATO - PREMI PLAY NELLA DAW";
        statusCol = AMBER_ACCENT;
    }
    else if (snap.state == OrageCordaDSP::GuitarWarpEngine::State::Capturing)
    {
        leftText = "CATTURA IN CORSO...";
        statusCol = LED_RED;
    }
    else if (snap.state == OrageCordaDSP::GuitarWarpEngine::State::Processing)
    {
        leftText = "ANALISI TRANSIENTI & WARP...";
        statusCol = AMBER_ACCENT;
    }
    else if (snap.state == OrageCordaDSP::GuitarWarpEngine::State::Ready)
    {
        leftText = (snap.bypassToOriginal || ! modOn)
            ? ("ORIGINALE (A/B) - " + juce::String (snap.numDetectedOnsets) + " ATTACCHI")
            : ("WARP ATTIVO - " + juce::String (snap.numWarpedOnsets) + "/" + juce::String (snap.numDetectedOnsets)
               + " CORRETTI (MEDIA " + juce::String (snap.avgAbsErrAfterMs, 1) + " ms)");
        statusCol = (snap.bypassToOriginal || ! modOn) ? AMBER_ACCENT : LED_GREEN;
    }
    else
    {
        const float off = snap.lastOffsetMs;
        const bool inP = std::abs (off) <= juce::jmax (10.0f, wp.humanPocketMs);
        leftText = "GROOVE LIVE: " + juce::String (off >= 0.0f ? "+" : "") + juce::String (off, 1) + " ms "
                 + (inP ? "(IN POCKET)" : (off < 0.0f ? "(ANTICIPO)" : "(RITARDO)"));
        statusCol = inP ? LED_GREEN : AMBER_ACCENT;
    }

    g.setColour (statusCol);
    g.setFont (montserratSemiBold (10.0f, 0.04f));
    g.drawText (leftText, static_cast<int> (px), static_cast<int> (py), 340, 14, juce::Justification::centredLeft);

    // Pocket horizontal meter on top-right (width 186 px)
    const float mx = rf.getRight() - 196.0f;
    const float mw = 186.0f;
    const float my = py + 3.0f;
    const float mh = 8.0f;
    const float midX = mx + mw * 0.5f;

    g.setColour (juce::Colour (0xFF1A1C22));
    g.fillRoundedRectangle (mx, my, mw, mh, 3.0f);

    // Green Human Pocket window proportional to wp.humanPocketMs (scale +-50 ms)
    const float pocketHalfPx = juce::jlimit (6.0f, mw * 0.45f, (wp.humanPocketMs / 50.0f) * (mw * 0.5f));
    g.setColour (LED_GREEN.withAlpha (0.28f));
    g.fillRect (midX - pocketHalfPx, my, pocketHalfPx * 2.0f, mh);

    g.setColour (TEXT_WHITE.withAlpha (0.45f));
    g.drawVerticalLine (static_cast<int> (midX), my - 1.0f, my + mh + 1.0f);

    // Live indicator dot (when Ready and warped, show post-warp residual accuracy cleanly)
    const float displayOffMs = (snap.state == OrageCordaDSP::GuitarWarpEngine::State::Ready && modOn && ! snap.bypassToOriginal)
                             ? (snap.avgAbsErrAfterMs * (snap.lastOffsetMs < 0.0f ? -1.0f : 1.0f))
                             : snap.lastOffsetMs;
    const float normOff = juce::jlimit (-1.0f, 1.0f, displayOffMs / 50.0f);
    const float dotX = midX + normOff * (mw * 0.48f);
    const bool isInPocket = std::abs (displayOffMs) <= juce::jmax (10.0f, wp.humanPocketMs + 2.0f);
    const juce::Colour dotCol = isInPocket ? LED_GREEN : (std::abs (displayOffMs) < 28.0f ? AMBER_ACCENT : LED_RED);
    g.setColour (dotCol);
    g.fillEllipse (dotX - 3.5f, my + mh * 0.5f - 3.5f, 7.0f, 7.0f);

    // Divider between top gauge and timeline
    g.setColour (HAIRLINE);
    g.drawHorizontalLine (static_cast<int> (py + 19.0f), px, px + pw);

    //--------------------------------------------------------------------------
    // Bottom Area (72 px): Captured Waveform + Warped Onsets OR Live Attack Strip
    //--------------------------------------------------------------------------
    const float tx = px;
    const float ty = py + 24.0f;
    const float tw = pw;
    const float th = rf.getBottom() - ty - 6.0f;
    const float tMidY = ty + th * 0.5f;

    if (snap.state == OrageCordaDSP::GuitarWarpEngine::State::Ready && snap.durationSec > 0.1f)
    {
        // Subtle vertical beat grid
        for (int b = 1; b < 16; ++b)
        {
            const float gx = tx + (static_cast<float> (b) / 16.0f) * tw;
            g.setColour (HAIRLINE.withAlpha (b % 4 == 0 ? 0.55f : 0.25f));
            g.drawVerticalLine (static_cast<int> (gx), ty, ty + th);
        }

        // Draw Original waveform (dim amber) + Warped waveform (bright emerald/white)
        const int bins = OrageCordaDSP::GuitarWarpEngine::kWaveBins;
        const float binW = tw / static_cast<float> (bins);

        for (int i = 0; i < bins; ++i)
        {
            const float x = tx + static_cast<float> (i) * binW;
            const float hOrig = snap.origPeaks[static_cast<size_t> (i)] * (th * 0.44f);
            const float hWarp = snap.warpedPeaks[static_cast<size_t> (i)] * (th * 0.44f);

            g.setColour (AMBER_ACCENT.withAlpha (0.28f));
            g.fillRect (x, tMidY - hOrig, juce::jmax (1.2f, binW - 0.4f), hOrig * 2.0f);

            g.setColour ((snap.bypassToOriginal || ! modOn) ? TEXT_SECONDARY.withAlpha (0.55f) : LED_GREEN.withAlpha (0.72f));
            g.fillRect (x, tMidY - hWarp, juce::jmax (1.2f, binW - 0.4f), hWarp * 2.0f);
        }

        // Draw Onset Markers
        for (int m = 0; m < snap.numMarkers; ++m)
        {
            const auto& mk = snap.markers[static_cast<size_t> (m)];
            const float mxPos = tx + mk.normWarpedPos * tw;
            g.setColour (mk.wasWarped ? AMBER_ACCENT : LED_GREEN.withAlpha (0.65f));
            g.drawVerticalLine (static_cast<int> (mxPos), ty + 2.0f, ty + th - 2.0f);
            if (mk.wasWarped)
                g.fillEllipse (mxPos - 2.0f, ty + 1.0f, 4.0f, 4.0f);
        }

        // Live DAW playhead
        if (snap.playheadNorm >= 0.0f && snap.playheadNorm <= 1.0f)
        {
            const float phX = tx + snap.playheadNorm * tw;
            g.setColour (TEXT_WHITE);
            g.drawVerticalLine (static_cast<int> (phX), ty, ty + th);
        }
    }
    else
    {
        // Live Attack Deviation History Strip (24 recent guitar hits)
        g.setColour (HAIRLINE_STRONG.withAlpha (0.35f));
        g.drawHorizontalLine (static_cast<int> (tMidY), tx, tx + tw);

        // Pocket green band around center
        const float pocketBandH = juce::jlimit (5.0f, th * 0.40f, (wp.humanPocketMs / 50.0f) * (th * 0.45f));
        g.setColour (LED_GREEN.withAlpha (0.11f));
        g.fillRect (tx, tMidY - pocketBandH, tw, pocketBandH * 2.0f);

        g.setColour (TEXT_MUTED);
        g.setFont (montserratRegular (8.5f, 0.04f));
        g.drawText ("RITARDO",  static_cast<int> (tx + 2), static_cast<int> (ty),             54, 10, juce::Justification::centredLeft);
        g.drawText ("ANTICIPO", static_cast<int> (tx + 2), static_cast<int> (ty + th - 11.0f), 54, 10, juce::Justification::centredLeft);

        const int nHist = OrageCordaDSP::GuitarWarpEngine::kLiveHistSize;
        const float startX = tx + 60.0f;
        const float stepW  = (tw - 66.0f) / static_cast<float> (nHist);

        bool anyValid = false;
        for (int i = 0; i < nHist; ++i)
        {
            const auto& pt = snap.liveHistory[static_cast<size_t> (i)];
            if (pt.valid == 0) continue;
            anyValid = true;

            const float bx = startX + static_cast<float> (i) * stepW + stepW * 0.25f;
            const float bw = juce::jmax (4.0f, stepW * 0.50f);
            const float norm = juce::jlimit (-1.0f, 1.0f, pt.offsetMs / 50.0f);
            // Positive (late) goes up, Negative (early) goes down
            const float barH = std::abs (norm) * (th * 0.44f);
            const float barY = (norm >= 0.0f) ? (tMidY - barH) : tMidY;

            const bool inP = std::abs (pt.offsetMs) <= juce::jmax (10.0f, wp.humanPocketMs);
            g.setColour (inP ? LED_GREEN : (std::abs (pt.offsetMs) < 28.0f ? AMBER_ACCENT : LED_RED));
            g.fillRoundedRectangle (bx, barY, bw, juce::jmax (2.5f, barH), 1.5f);
        }

        if (! anyValid)
        {
            g.setColour (TEXT_MUTED);
            g.setFont (montserratRegular (10.5f, 0.02f));
            g.drawText ("Suona la chitarra o clicca CATTURA + Play DAW per vedere gli attacchi sulla griglia",
                        static_cast<int> (tx + 54), static_cast<int> (tMidY - 9), static_cast<int> (tw - 64), 18,
                        juce::Justification::centred);
        }
    }
}

void OrageCordaAudioProcessorEditor::paint (juce::Graphics& g)
{
    const int w = getWidth();

    // Pure studio black global canvas
    g.fillAll (BG_BLACK);

    //--------------------------------------------------------------------------
    // Header Bar (0..54 px)
    //--------------------------------------------------------------------------
    g.setColour (HAIRLINE);
    g.drawHorizontalLine (54, 0.0f, static_cast<float> (w));

    // Brand Wordmark: Orage (White, Fugaz One) + CORDA (Amber, Fugaz One)
    g.setColour (TEXT_WHITE);
    g.setFont (getOrageLogoFont (24.0f));
    g.drawText ("Orage", 18, 13, 74, 26, juce::Justification::centredLeft);

    g.setColour (AMBER_ACCENT);
    g.setFont (getOrageLogoFont (22.0f));
    g.drawText ("CORDA", 89, 14, 92, 24, juce::Justification::centredLeft);

    g.setColour (TEXT_MUTED);
    g.setFont (montserratSemiBold (9.5f, 0.14f));
    g.drawText ("GUITAR CHANNEL", 18, 37, 170, 12, juce::Justification::centredLeft);

    // Header right: Compact Master Signal LED + BPM readout
    const double bpm = audioProcessor.getLastHostBpm();
    const auto chParams = audioProcessor.buildChannelParamsSnapshot (bpm);
    const auto warpParams = audioProcessor.buildWarpParamsSnapshot();

    const float outPeak = juce::jmax (audioProcessor.getChannelEngine().getOutLevelL(),
                                      audioProcessor.getChannelEngine().getOutLevelR());
    drawFunctionalLed (g, static_cast<float> (w - 102), 27.0f, 3.6f,
                       outPeak > 0.90f ? LED_RED : (outPeak > 0.02f ? LED_GREEN : LED_AMBER),
                       ! chParams.bypassAll && outPeak > 0.004f);

    g.setColour (TEXT_SECONDARY);
    g.setFont (montserratSemiBold (10.5f, 0.05f));
    g.drawText (juce::String (static_cast<int> (std::round (bpm))) + " BPM",
                w - 90, 17, 74, 20, juce::Justification::centredRight);

    //--------------------------------------------------------------------------
    // Draw the 5 Module Cardstock Panels
    //--------------------------------------------------------------------------
    const bool byp = chParams.bypassAll;

    drawPanelFrame (g, eqPanelRect,
                    chParams.guitarSection == 0 ? "PREAMP & EQ ACUSTICA" : "PREAMP VALV. & EQ ELETTRICA",
                    ! byp && chParams.eqOn);

    drawPanelFrame (g, compPanelRect,
                    chParams.guitarSection == 0 ? "COMPRESSORE OTTICO" : "COMPRESSORE STUDIO FET",
                    ! byp && chParams.compOn);

    drawPanelFrame (g, warpPanelRect,
                    "TIMING",
                    ! byp && warpParams.moduleOn);

    drawPanelFrame (g, delayPanelRect,  "", ! byp && chParams.delayOn);
    drawPanelFrame (g, reverbPanelRect, "", ! byp && chParams.reverbOn);

    //--------------------------------------------------------------------------
    // Draw Live OLED Displays
    //--------------------------------------------------------------------------
    drawEqOled   (g, eqOledRect,   chParams);
    drawCompOled (g, compOledRect, chParams);
    drawWarpOled (g, warpOledRect, warpParams);

    //--------------------------------------------------------------------------
    // Footer Bar (626..660 px)
    //--------------------------------------------------------------------------
    g.setColour (HAIRLINE);
    g.drawHorizontalLine (626, 0.0f, static_cast<float> (w));

    drawFunctionalLed (g, 24.0f, 643.0f, 3.2f, byp ? LED_RED : LED_GREEN, true);

    g.setColour (TEXT_SECONDARY);
    g.setFont (montserratRegular (11.0f, 0.01f));
    g.drawText (statusLineText, 36, 633, 860, 20, juce::Justification::centredLeft);

    g.setColour (TEXT_MUTED);
    g.setFont (montserratSemiBold (10.0f, 0.08f));
    g.drawText ("ORAGE AUDIO  |  v1.0.0", w - 310, 633, 154, 20, juce::Justification::centredRight);
}
