#include "PluginEditor.h"

namespace
{
    constexpr float kMinGraphDb = -48.0f;
    constexpr float kMaxGraphDb = 6.0f;

    inline float dbToNorm (float db) noexcept
    {
        return juce::jlimit (0.0f, 1.0f, (db - kMinGraphDb) / (kMaxGraphDb - kMinGraphDb));
    }

    inline float normToDb (float norm) noexcept
    {
        return juce::jlimit (-36.0f, 0.0f, kMinGraphDb + norm * (kMaxGraphDb - kMinGraphDb));
    }
}

LevelGuardAudioProcessorEditor::LevelGuardAudioProcessorEditor (LevelGuardAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p), guideOverlay (customLookAndFeel)
{
    setLookAndFeel (&customLookAndFeel);
    tooltipWindow = std::make_unique<juce::TooltipWindow> (this, 350);
    tooltipWindow->setLookAndFeel (&customLookAndFeel);

    // 1. Preset Selector + Prev/Next
    const auto& presets = audioProcessor.getPresets();
    for (int i = 0; i < static_cast<int> (presets.size()); ++i)
        presetBox.addItem (presets[static_cast<size_t> (i)].name, i + 1);

    presetBox.setSelectedId (audioProcessor.getCurrentPresetIndex() + 1, juce::dontSendNotification);
    presetBox.setLookAndFeel (&customLookAndFeel);
    presetBox.onChange = [this]
    {
        const int idx = presetBox.getSelectedId() - 1;
        if (idx >= 0)
            audioProcessor.loadPreset (idx);
    };
    addAndMakeVisible (presetBox);

    prevPresetBtn.setLookAndFeel (&customLookAndFeel);
    nextPresetBtn.setLookAndFeel (&customLookAndFeel);
    prevPresetBtn.onClick = [this]
    {
        const int n = presetBox.getNumItems();
        if (n > 0)
        {
            const int nextId = ((presetBox.getSelectedId() - 2 + n) % n) + 1;
            presetBox.setSelectedId (nextId, juce::sendNotification);
        }
    };
    nextPresetBtn.onClick = [this]
    {
        const int n = presetBox.getNumItems();
        if (n > 0)
        {
            const int nextId = (presetBox.getSelectedId() % n) + 1;
            presetBox.setSelectedId (nextId, juce::sendNotification);
        }
    };
    addAndMakeVisible (prevPresetBtn);
    addAndMakeVisible (nextPresetBtn);

    // 2. Synth Profile Selector
    profileBox.addItemList ({
        "1. Korg Minilogue (Poly)",
        "2. Behringer Crave (24dB)",
        "3. Preset Guard (Fast Jam)",
        "4. Synth Bus (Master Glue)"
    }, 1);
    profileBox.setLookAndFeel (&customLookAndFeel);
    addAndMakeVisible (profileBox);
    comboAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        audioProcessor.apvts, "SYNTH_PROFILE", profileBox));

    // 3. Action & Utility Buttons
    auto triggerLockAction = [this]
    {
        if (audioProcessor.lockToCurrentLiveLevel())
        {
            const float lockedVal = audioProcessor.apvts.getRawParameterValue ("CEILING_DB")->load();
            lockStatusMsg = "SOGLIA FISSATA A " + juce::String (lockedVal, 1) + " dB!";
            lockFeedbackCounter = 90;
        }
        else
        {
            lockStatusMsg = "SUONA UNA NOTA PRIMA!";
            lockFeedbackCounter = 90;
        }
        repaint();
    };

    topLockBtn.getProperties().set ("primary", true);
    topLockBtn.setLookAndFeel (&customLookAndFeel);
    topLockBtn.onClick = triggerLockAction;
    addAndMakeVisible (topLockBtn);

    bayLockBtn.getProperties().set ("primary", true);
    bayLockBtn.setLookAndFeel (&customLookAndFeel);
    bayLockBtn.onClick = triggerLockAction;
    addAndMakeVisible (bayLockBtn);

    guideBtn.setLookAndFeel (&customLookAndFeel);
    guideBtn.onClick = [this]
    {
        guideOverlay.setVisible (true);
        guideOverlay.toFront (true);
    };
    addAndMakeVisible (guideBtn);

    bypassBtn.setClickingTogglesState (true);
    bypassBtn.setLookAndFeel (&customLookAndFeel);
    addAndMakeVisible (bypassBtn);
    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.apvts, "BYPASS", bypassBtn));

    // 4. 6 Compact Evolver Fluted Pointer Knobs with clear descriptions
    setupKnob (ceilingKnob,     "CEILING_DB",
               "SOGLIA MAX (CEILING)", "Tetto Max Volume Percepito",
               "Fissa il volume percepito massimo oltre cui il synth non puo salire. Sotto questa soglia (0.0 dB) sei libero di scendere di volume.");
    setupKnob (inputGainKnob,   "INPUT_GAIN_DB",
               "INPUT GAIN", "Volume d'Ingresso Synth",
               "Alza o abbassa il segnale del synth in entrata prima che arrivi al controllo di soglia.");
    setupKnob (filterTamerKnob, "FILTER_TAMER",
               "FILTER TAMER", "Domatore Apertura Filtro",
               "Quando apri Cutoff e Risonanza al massimo, attenua solo l'eccesso acido medio-alto (1-5 kHz) mantenendo pieni i bassi.");
    setupKnob (speedKnob,       "SPEED",
               "CLAMP SPEED", "Velocita di Intervento",
               "Regola quanto rapidamente il plugin blocca i picchi di volume quando apri velocemente il filtro o cambi preset.");
    setupKnob (warmthKnob,      "WARMTH",
               "ANALOG WARMTH", "Morbidezza Analogica Soglia",
               "Aggiunge una saturazione morbida progressiva sul tetto massimo per arrotondare i picchi risonanti senza clippare.");
    setupKnob (outputTrimKnob,  "OUTPUT_TRIM_DB",
               "OUTPUT TRIM", "Volume Finale Uscita",
               "Regola il livello di uscita finale nella traccia di Ableton Live dopo che il volume percepito e stato stabilizzato.");

    // Register descriptions & tooltips for all header and bay buttons
    registerHoverInfo (presetBox,     "MENU PRESET",       "Configurazioni Pronte",
                       "Carica preset pre-calibrati per Korg Minilogue, Behringer Crave, cambi preset rapidi e bus di synth.");
    registerHoverInfo (prevPresetBtn, "TASTO [ < ]",       "Preset Precedente",
                       "Passa rapidamente al preset precedente della lista.");
    registerHoverInfo (nextPresetBtn, "TASTO [ > ]",       "Preset Successivo",
                       "Passa rapidamente al preset successivo della lista.");
    registerHoverInfo (profileBox,    "SYNTH PROFILE",     "Curva Psicoacustica Synth",
                       "Calibra l'ascolto per Minilogue (accordi e filtro 2/4 poli) o Crave (filtro Moog Ladder 24dB e sub-basso).");
    registerHoverInfo (topLockBtn,    "TASTO FISSA ORA",   "Auto-Lock Volume Attuale",
                       "Premilo mentre suoni: legge il volume percepito degli ultimi 2.5 secondi e imposta automaticamente la Soglia Max!");
    registerHoverInfo (bayLockBtn,    "FISSA VOLUME ORA",  "Auto-Lock Volume Attuale",
                       "Premilo mentre suoni: legge il volume percepito degli ultimi 2.5 secondi e posiziona la Soglia Max al tuo volume attuale!");
    registerHoverInfo (guideBtn,      "TASTO [ ? INFO ]",  "Elenco Completo Tasti & Guida",
                       "Apre la scheda riassuntiva con la spiegazione di ogni singolo tasto, manopola e il workflow per jammare dal vivo.");
    registerHoverInfo (bypassBtn,     "TASTO BYPASS",      "Disattiva Controllo (A/B)",
                       "Mette in bypass il plugin per confrontare il volume libero originale con il volume protetto da LevelGuard.");

    addChildComponent (guideOverlay);
    addChildComponent (updateBadge);
    addMouseListener (this, true);

    // Compact 780x430 footprint (almost 50% less screen area than 1080x560!)
    setSize (780, 430);
    startTimerHz (30);
}

LevelGuardAudioProcessorEditor::~LevelGuardAudioProcessorEditor()
{
    stopTimer();
    removeMouseListener (this);
    if (tooltipWindow != nullptr)
        tooltipWindow->setLookAndFeel (nullptr);
    presetBox.setLookAndFeel (nullptr);
    prevPresetBtn.setLookAndFeel (nullptr);
    nextPresetBtn.setLookAndFeel (nullptr);
    profileBox.setLookAndFeel (nullptr);
    topLockBtn.setLookAndFeel (nullptr);
    bayLockBtn.setLookAndFeel (nullptr);
    guideBtn.setLookAndFeel (nullptr);
    bypassBtn.setLookAndFeel (nullptr);
    ceilingKnob.setLookAndFeel (nullptr);
    inputGainKnob.setLookAndFeel (nullptr);
    filterTamerKnob.setLookAndFeel (nullptr);
    speedKnob.setLookAndFeel (nullptr);
    warmthKnob.setLookAndFeel (nullptr);
    outputTrimKnob.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void LevelGuardAudioProcessorEditor::registerHoverInfo (juce::Component& comp,
                                                        const juce::String& title,
                                                        const juce::String& role,
                                                        const juce::String& desc)
{
    if (auto* stc = dynamic_cast<juce::SettableTooltipClient*> (&comp))
        stc->setTooltip (title + " (" + role + "):\n" + desc);

    hoverDescriptions.push_back ({ &comp, title, role, desc });
}

void LevelGuardAudioProcessorEditor::setupKnob (juce::Slider& slider,
                                                const juce::String& paramID,
                                                const juce::String& title,
                                                const juce::String& shortRole,
                                                const juce::String& description)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setLookAndFeel (&customLookAndFeel);
    addAndMakeVisible (slider);

    sliderAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, paramID, slider));

    registerHoverInfo (slider, title, shortRole, description);
}

void LevelGuardAudioProcessorEditor::timerCallback()
{
    audioProcessor.pushHistoryFromUI();
    if (lockFeedbackCounter > 0)
        --lockFeedbackCounter;
    repaint();
}

void LevelGuardAudioProcessorEditor::updateCeilingFromGraphY (int mouseY)
{
    if (graphBounds.getHeight() <= 10)
        return;

    const float normY = 1.0f - (static_cast<float> (mouseY - graphBounds.getY())
                                / static_cast<float> (graphBounds.getHeight()));
    const float newCeilingDb = normToDb (normY);

    if (auto* p = audioProcessor.apvts.getParameter ("CEILING_DB"))
        p->setValueNotifyingHost (p->convertTo0to1 (newCeilingDb));
}

void LevelGuardAudioProcessorEditor::mouseDown (const juce::MouseEvent& e)
{
    const auto pt = e.getEventRelativeTo (this).getPosition();
    if (graphBounds.contains (pt))
        updateCeilingFromGraphY (pt.y);
}

void LevelGuardAudioProcessorEditor::mouseDrag (const juce::MouseEvent& e)
{
    const auto pt = e.getEventRelativeTo (this).getPosition();
    if (graphBounds.expanded (0, 16).contains (pt))
        updateCeilingFromGraphY (pt.y);
}

void LevelGuardAudioProcessorEditor::mouseMove (const juce::MouseEvent& e)
{
    const auto pt = e.getEventRelativeTo (this).getPosition();

    for (const auto& hd : hoverDescriptions)
    {
        if (hd.comp != nullptr && hd.comp->getBounds().contains (pt))
        {
            infoHeader = hd.title + "  —  " + hd.role;
            infoBody   = hd.text;
            return;
        }
    }

    if (graphBounds.contains (pt))
    {
        infoHeader = "DISPLAY OLED INTERATTIVO  —  Trascina la Linea Ambra per regolare la Soglia";
        infoBody   = "Curva Ambra = Volume percepito in ingresso | Curva Bianca = Volume protetto in uscita | Fascia Blu = Eccesso bloccato.";
        return;
    }

    if (meterBayBounds.contains (pt))
    {
        infoHeader = "INDICATORI LIVELLO PERCEPITO & BLOCCO  —  Lettura in Tempo Reale";
        infoBody   = "IN PERC mostra quanto spinge il synth; OUT PERC mostra il volume stabilizzato; BLOCCO mostra i dB in eccesso assorbiti.";
        return;
    }
}

void LevelGuardAudioProcessorEditor::renderCachedChassis (int width, int height)
{
    using namespace OrageTheme;
    cachedBackground = juce::Image (juce::Image::ARGB, width, height, true);
    juce::Graphics g (cachedBackground);

    // 1. Dark Studio Surround
    g.fillAll (BG_CHASSIS_DARK);

    auto cardArea = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (width), static_cast<float> (height)).reduced (4.0f);

    // Soft drop shadow
    g.setColour (SHADOW_SOFT);
    g.fillRoundedRectangle (cardArea.translated (0.0f, 3.0f), 8.0f);

    // 2. Anodized Natural Brushed Aluminum Faceplate
    juce::ColourGradient alGrad (ALUMINUM_LIGHT, 0.0f, cardArea.getY(),
                                 ALUMINUM_DARK,  0.0f, cardArea.getBottom(), false);
    alGrad.addColour (0.45, ALUMINUM_BASE);
    g.setGradientFill (alGrad);
    g.fillRoundedRectangle (cardArea, 7.0f);

    // Brushed grain lines
    g.setColour (juce::Colours::black.withAlpha (0.015f));
    for (int y = 6; y < height - 6; y += 2)
        g.drawHorizontalLine (y, cardArea.getX() + 4.0f, cardArea.getRight() - 4.0f);

    g.setColour (ALUMINUM_BEVEL);
    g.drawRoundedRectangle (cardArea, 7.0f, 1.1f);
    g.setColour (ALUMINUM_SPECULAR.withAlpha (0.75f));
    g.drawHorizontalLine (static_cast<int> (cardArea.getY() + 0.5f), cardArea.getX() + 6.0f, cardArea.getRight() - 6.0f);

    // 3. Top Master Header Silkscreen Frame (x = 12, y = 8, w = 756, h = 46)
    auto headR = juce::Rectangle<float> (12.0f, 8.0f, static_cast<float> (width - 24), 46.0f);
    g.setColour (PANEL_LINE.withAlpha (0.38f));
    g.drawRoundedRectangle (headR, 5.0f, 1.0f);
    g.setColour (ALUMINUM_BASE.darker (0.02f));
    g.fillRoundedRectangle (headR.reduced (1.0f), 4.0f);

    // 4. Upper Recessed Dark Graphite Rack Bay (x = 12, y = 60, w = 756, h = 176)
    auto bayR = juce::Rectangle<float> (12.0f, 60.0f, static_cast<float> (width - 24), 176.0f);
    g.setColour (SHADOW_DEEP);
    g.fillRoundedRectangle (bayR.translated (0.0f, 1.5f), 6.0f);

    juce::ColourGradient bayGrad (TRACK_BAY_TOP, 0.0f, bayR.getY(),
                                  TRACK_BAY_BOT, 0.0f, bayR.getBottom(), false);
    g.setGradientFill (bayGrad);
    g.fillRoundedRectangle (bayR, 5.0f);
    g.setColour (TRACK_BAY_RIM);
    g.drawRoundedRectangle (bayR, 5.0f, 1.1f);

    // 4 Hex Rack Screws at corners of the graphite bay
    drawRackScrew (g, bayR.getX() + 8.5f,     bayR.getY() + 8.5f,      3.8f);
    drawRackScrew (g, bayR.getRight() - 8.5f, bayR.getY() + 8.5f,      3.8f);
    drawRackScrew (g, bayR.getX() + 8.5f,     bayR.getBottom() - 8.5f, 3.8f);
    drawRackScrew (g, bayR.getRight() - 8.5f, bayR.getBottom() - 8.5f, 3.8f);

    // 5. Lower Brushed Aluminum 6-Knob Section Frame (x = 12, y = 244, w = 756, h = 130)
    auto knobSection = juce::Rectangle<float> (12.0f, 244.0f, static_cast<float> (width - 24), 130.0f);
    drawFramedSection (g, knobSection, "CONTROLLI SOGLIA PERCEPITA & APERTURA FILTRO", PANEL_LINE.withAlpha (0.55f), TEXT_DARK);
}

void LevelGuardAudioProcessorEditor::resized()
{
    const int w = getWidth();
    const int h = getHeight();

    renderCachedChassis (w, h);

    // 1. Top Header Controls (headY = 24, headH = 22)
    constexpr int headY = 24;
    constexpr int headH = 22;

    presetBox.setBounds     (168, headY, 164, headH);
    prevPresetBtn.setBounds (334, headY, 20,  headH);
    nextPresetBtn.setBounds (356, headY, 20,  headH);
    profileBox.setBounds    (382, headY, 158, headH);
    topLockBtn.setBounds    (546, headY, 76,  headH);
    guideBtn.setBounds      (626, headY, 54,  headH);
    bypassBtn.setBounds     (684, headY, 54,  headH);

    // 2. Recessed Graphite Rack Bay: OLED Graph & Right Metering Deck
    graphBounds    = juce::Rectangle<int> (22, 92, 518, 136);
    meterBayBounds = juce::Rectangle<int> (548, 66, 210, 162);
    bayLockBtn.setBounds (556, 198, 194, 24);

    // 3. Lower 6 Compact Evolver Fluted Pointer Knobs (y = 266, h = 88)
    constexpr int startX = 18;
    constexpr int colW   = 124;
    constexpr int knobY  = 267;
    constexpr int knobW  = 114;
    constexpr int knobH  = 88;

    ceilingKnob.setBounds     (startX + 0 * colW, knobY, knobW, knobH);
    inputGainKnob.setBounds   (startX + 1 * colW, knobY, knobW, knobH);
    filterTamerKnob.setBounds (startX + 2 * colW, knobY, knobW, knobH);
    speedKnob.setBounds       (startX + 3 * colW, knobY, knobW, knobH);
    warmthKnob.setBounds      (startX + 4 * colW, knobY, knobW, knobH);
    outputTrimKnob.setBounds  (startX + 5 * colW, knobY, knobW, knobH);

    updateBadge.setBounds (w - 148, h - 28, 132, 20);
    guideOverlay.setBounds (getLocalBounds());
    guideOverlay.toFront (false);
}

void LevelGuardAudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace OrageTheme;

    if (cachedBackground.isValid())
        g.drawImageAt (cachedBackground, 0, 0);

    // 1. Header Brand Typography ("Orage" in Fugaz One + "LEVELGUARD" + Subtitle)
    g.setColour (TEXT_DARK);
    g.setFont (getOrageLogoFont (21.0f));
    g.drawText ("Orage", 20, 10, 74, 22, juce::Justification::centredLeft, false);

    g.setColour (TEXT_DARK);
    g.setFont (montserratSemiBold (10.0f, 0.06f));
    g.drawText ("LEVELGUARD", 93, 13, 74, 18, juce::Justification::centredLeft, false);

    g.setColour (TEXT_LABEL);
    g.setFont (montserratItalic (9.0f));
    g.drawText ("Perceived Loudness Ceiling", 20, 33, 144, 14, juce::Justification::centredLeft, false);

    // 2. Silkscreen Labels above Header Controls (y = 10, h = 13)
    g.setColour (TEXT_LABEL);
    g.setFont (montserratSemiBold (8.5f, 0.06f));
    g.drawText ("PRESET",        presetBox.getX(),  10, presetBox.getWidth(),  13, juce::Justification::centredLeft);
    g.drawText ("SYNTH PROFILE", profileBox.getX(), 10, profileBox.getWidth(), 13, juce::Justification::centredLeft);
    g.drawText ("AUTO-LOCK",     topLockBtn.getX(), 10, topLockBtn.getWidth(), 13, juce::Justification::centredLeft);
    g.drawText ("AIUTO",         guideBtn.getX(),   10, guideBtn.getWidth(),   13, juce::Justification::centredLeft);
    g.drawText ("STATO",         bypassBtn.getX(),  10, bypassBtn.getWidth(),  13, juce::Justification::centredLeft);

    // 3. Top Right: Warm Amber Power Jewel Lamp
    const float ledX = static_cast<float> (getWidth() - 25);
    const float ledY = 26.0f;
    const bool isBypassed = audioProcessor.apvts.getRawParameterValue ("BYPASS")->load() > 0.5f;
    if (! isBypassed)
        drawJewelLed (g, ledX, ledY, 4.0f, AMBER_LED, AMBER_LED_BRIGHT, AMBER_LED_GLOW);
    else
        drawJewelLed (g, ledX, ledY, 4.0f, juce::Colour (0xFF454850), juce::Colour (0xFF686D78), juce::Colours::transparentBlack);

    g.setColour (TEXT_LABEL);
    g.setFont (montserratItalic (8.0f));
    g.drawText ("pwr", static_cast<int> (ledX - 14.0f), static_cast<int> (ledY + 6.0f), 28, 12, juce::Justification::centred);

    // 4. Recessed Graphite Rack Bay — Telemetry & Interactive OLED Radar
    const float inPerceivedDb  = audioProcessor.getInputPerceivedDb();
    const float outPerceivedDb = audioProcessor.getOutputPerceivedDb();
    const float riderGrDb      = audioProcessor.getRiderGrDb();
    const float tamerGrDb      = audioProcessor.getTamerGrDb();
    const float totalGrDb      = riderGrDb + tamerGrDb * 0.5f;
    const float ceilingDb      = audioProcessor.apvts.getRawParameterValue ("CEILING_DB")->load();

    const bool isClamping = (! isBypassed) && (riderGrDb < -0.35f || tamerGrDb < -0.35f);

    // Bay Status Bar above OLED Graph (x = 22, y = 66, w = 518, h = 22)
    const juce::Rectangle<float> statusStrip (22.0f, 66.0f, 518.0f, 22.0f);
    g.setColour (juce::Colour (0xFF0E1013));
    g.fillRoundedRectangle (statusStrip, 3.5f);
    g.setColour (isClamping ? BLUE_LED.withAlpha (0.80f) : AMBER_LED.withAlpha (0.55f));
    g.drawRoundedRectangle (statusStrip, 3.5f, 1.0f);

    if (isClamping)
        drawJewelLed (g, 34.0f, 77.0f, 3.4f, BLUE_LED, BLUE_LED_BRIGHT, BLUE_LED_GLOW);
    else
        drawJewelLed (g, 34.0f, 77.0f, 3.4f, AMBER_LED, AMBER_LED_BRIGHT, AMBER_LED_GLOW);

    g.setFont (montserratSemiBold (9.5f, 0.03f));
    if (isBypassed)
    {
        g.setColour (juce::Colour (0xFF959CA8));
        g.drawText ("BYPASS ATTIVO : Controllo volume percepito disattivato", 46, 66, 488, 22, juce::Justification::centredLeft);
    }
    else if (isClamping)
    {
        g.setColour (BLUE_LED_BRIGHT);
        const juce::String msg = "TETTO ATTIVO : Bloccato a " + juce::String (ceilingDb, 1)
                               + " dB  [Volume: " + juce::String (riderGrDb, 1) + " dB | Filtro: " + juce::String (tamerGrDb, 1) + " dB]";
        g.drawText (msg, 46, 66, 488, 22, juce::Justification::centredLeft);
    }
    else
    {
        g.setColour (AMBER_LED_BRIGHT);
        g.drawText ("SOTTO SOGLIA : Dinamica 100% Libera (0.0 dB - puoi scendere di volume liberamente)",
                    46, 66, 488, 22, juce::Justification::centredLeft);
    }

    // OLED Display Well (graphBounds: x = 22, y = 92, w = 518, h = 136)
    g.setColour (juce::Colour (0xFF08090C));
    g.fillRoundedRectangle (graphBounds.toFloat(), 4.5f);
    g.setColour (juce::Colour (0xFF2E323B));
    g.drawRoundedRectangle (graphBounds.toFloat(), 4.5f, 1.1f);

    const int gx = graphBounds.getX();
    const int gy = graphBounds.getY();
    const int gw = graphBounds.getWidth();
    const int gh = graphBounds.getHeight();

    // Horizontal dB Grid inside OLED
    g.setFont (montserratSemiBold (8.5f, 0.02f));
    const float gridDbs[] = { 0.0f, -12.0f, -24.0f, -36.0f };
    for (float dbVal : gridDbs)
    {
        const float yPos = static_cast<float> (gy + gh) - dbToNorm (dbVal) * static_cast<float> (gh);
        g.setColour (juce::Colour (0xFF161920));
        g.drawHorizontalLine (static_cast<int> (yPos), static_cast<float> (gx + 36), static_cast<float> (gx + gw - 4));
        g.setColour (juce::Colour (0xFF687080));
        g.drawText (juce::String (static_cast<int> (dbVal)) + "dB", gx + 3, static_cast<int> (yPos) - 6, 31, 12, juce::Justification::centredRight);
    }

    // Plot Real-Time Perceived Loudness History
    std::array<LevelGuardAudioProcessor::HistoryPoint, LevelGuardAudioProcessor::kHistorySize> hist;
    audioProcessor.getHistorySnapshot (hist);

    juce::Path inPath, outPath, outFillPath, grPath;
    const float plotLeft = static_cast<float> (gx + 38);
    const float plotW    = static_cast<float> (gw - 42);
    const float stepX    = plotW / static_cast<float> (LevelGuardAudioProcessor::kHistorySize - 1);

    for (int i = 0; i < LevelGuardAudioProcessor::kHistorySize; ++i)
    {
        const float px   = plotLeft + static_cast<float> (i) * stepX;
        const float inY  = static_cast<float> (gy + gh) - dbToNorm (hist[static_cast<size_t> (i)].inPerceivedDb)  * static_cast<float> (gh);
        const float outY = static_cast<float> (gy + gh) - dbToNorm (hist[static_cast<size_t> (i)].outPerceivedDb) * static_cast<float> (gh);

        const float grAbs = juce::jlimit (0.0f, 24.0f, -hist[static_cast<size_t> (i)].totalGrDb);
        const float grY   = static_cast<float> (gy) + (grAbs / 24.0f) * (static_cast<float> (gh) * 0.45f);

        if (i == 0)
        {
            inPath.startNewSubPath (px, inY);
            outPath.startNewSubPath (px, outY);
            outFillPath.startNewSubPath (px, static_cast<float> (gy + gh));
            outFillPath.lineTo (px, outY);
            grPath.startNewSubPath (px, static_cast<float> (gy));
            grPath.lineTo (px, grY);
        }
        else
        {
            inPath.lineTo (px, inY);
            outPath.lineTo (px, outY);
            outFillPath.lineTo (px, outY);
            grPath.lineTo (px, grY);
        }
    }

    outFillPath.lineTo (plotLeft + plotW, static_cast<float> (gy + gh));
    outFillPath.closeSubPath();

    grPath.lineTo (plotLeft + plotW, static_cast<float> (gy));
    grPath.closeSubPath();

    // 1. Cobalt Blue Gain Reduction Ribbon
    g.setColour (BLUE_LED.withAlpha (0.28f));
    g.fillPath (grPath);

    // 2. Warm Amber Input Perceived Curve
    g.setColour (AMBER_LED.withAlpha (0.55f));
    g.strokePath (inPath, juce::PathStrokeType (1.5f));

    // 3. Stark White Output Perceived Curve
    juce::ColourGradient outGrad (AMBER_LED.withAlpha (0.22f), 0.0f, static_cast<float> (gy),
                                  AMBER_LED.withAlpha (0.02f), 0.0f, static_cast<float> (gy + gh), false);
    g.setGradientFill (outGrad);
    g.fillPath (outFillPath);

    g.setColour (TEXT_BRIGHT);
    g.strokePath (outPath, juce::PathStrokeType (2.0f));

    // 4. Draggable Warm Amber Ceiling Line
    const float ceilingY = static_cast<float> (gy + gh) - dbToNorm (ceilingDb) * static_cast<float> (gh);
    g.setColour (AMBER_LED_GLOW);
    g.fillRect (plotLeft, ceilingY - 2.5f, plotW, 5.0f);
    g.setColour (AMBER_LED);
    g.drawLine (plotLeft, ceilingY, plotLeft + plotW, ceilingY, 1.8f);

    // Ceiling Handle Badge
    const float pillY = juce::jlimit (static_cast<float> (gy + 3), static_cast<float> (gy + gh - 20), ceilingY - 17.0f);
    const juce::Rectangle<float> pillRect (plotLeft + 6.0f, pillY, 184.0f, 15.0f);
    g.setColour (juce::Colour (0xFF121418).withAlpha (0.94f));
    g.fillRoundedRectangle (pillRect, 3.0f);
    g.setColour (AMBER_LED);
    g.drawRoundedRectangle (pillRect, 3.0f, 1.0f);
    g.setFont (montserratSemiBold (9.0f, 0.03f));
    g.drawText ("SOGLIA MAX: " + juce::String (ceilingDb, 1) + " dB (Trascina)",
                pillRect.toNearestInt(), juce::Justification::centred);

    // OLED Legend (Bottom Right)
    g.setFont (montserratSemiBold (8.5f, 0.02f));
    g.setColour (AMBER_LED);
    g.drawText ("-- IN Percepito", gx + gw - 262, gy + gh - 15, 82, 13, juce::Justification::centredLeft);
    g.setColour (TEXT_BRIGHT);
    g.drawText ("-- OUT Protetto", gx + gw - 174, gy + gh - 15, 86, 13, juce::Justification::centredLeft);
    g.setColour (BLUE_LED_BRIGHT);
    g.drawText ("-- Blocco dB", gx + gw - 82, gy + gh - 15, 76, 13, juce::Justification::centredLeft);

    // 5. Right Hardware Metering Panel inside Recessed Bay (x = 548, y = 66, w = 210, h = 162)
    g.setColour (juce::Colour (0xFF0B0C0F));
    g.fillRoundedRectangle (meterBayBounds.toFloat(), 4.5f);
    g.setColour (juce::Colour (0xFF2E323B));
    g.drawRoundedRectangle (meterBayBounds.toFloat(), 4.5f, 1.1f);

    auto drawHardwareMeter = [&] (int barX, const juce::String& title, float valDb, bool isGr, juce::Colour barCol)
    {
        const int barY = 84;
        const int barW = 50;
        const int barH = 78;

        g.setColour (juce::Colour (0xFFC8CED8));
        g.setFont (montserratSemiBold (8.5f, 0.04f));
        g.drawText (title, barX - 6, 69, barW + 12, 13, juce::Justification::centred);

        g.setColour (juce::Colour (0xFF14161B));
        g.fillRoundedRectangle (static_cast<float> (barX), static_cast<float> (barY),
                                static_cast<float> (barW), static_cast<float> (barH), 2.5f);

        if (! isGr)
        {
            const float norm  = dbToNorm (valDb);
            const float fillH = norm * static_cast<float> (barH);
            g.setColour (barCol);
            g.fillRoundedRectangle (static_cast<float> (barX + 4),
                                    static_cast<float> (barY + barH) - fillH,
                                    static_cast<float> (barW - 8), fillH, 2.0f);

            const float cY = static_cast<float> (barY + barH) - dbToNorm (ceilingDb) * static_cast<float> (barH);
            g.setColour (AMBER_LED);
            g.drawHorizontalLine (static_cast<int> (cY), static_cast<float> (barX + 1), static_cast<float> (barX + barW - 1));
        }
        else
        {
            const float grNorm = juce::jlimit (0.0f, 1.0f, (-valDb) / 24.0f);
            const float fillH  = grNorm * static_cast<float> (barH);
            g.setColour (barCol);
            g.fillRoundedRectangle (static_cast<float> (barX + 4),
                                    static_cast<float> (barY),
                                    static_cast<float> (barW - 8), fillH, 2.0f);
        }

        g.setColour (juce::Colour (0xFF353942));
        g.drawRoundedRectangle (static_cast<float> (barX), static_cast<float> (barY),
                                static_cast<float> (barW), static_cast<float> (barH), 2.5f, 1.0f);

        // Obsidian Digital Value Badge under each meter
        const juce::Rectangle<float> badge (static_cast<float> (barX - 2), static_cast<float> (barY + barH + 3),
                                            static_cast<float> (barW + 4), 14.5f);
        g.setColour (juce::Colour (0xFF060709));
        g.fillRoundedRectangle (badge, 2.5f);
        g.setColour (juce::Colour (0xFF3E4554));
        g.drawRoundedRectangle (badge, 2.5f, 0.9f);

        g.setColour (juce::Colour (0xFFFFF6E5));
        g.setFont (montserratSemiBold (9.0f, 0.02f));
        const juce::String txt = (valDb <= -58.0f && ! isGr) ? "-inf" : (juce::String (valDb, 1) + " dB");
        g.drawText (txt, badge.toNearestInt(), juce::Justification::centred);
    };

    drawHardwareMeter (560, "IN PERC",  inPerceivedDb,  false, AMBER_LED);
    drawHardwareMeter (628, "OUT PERC", outPerceivedDb, false, TEXT_BRIGHT);
    drawHardwareMeter (696, "BLOCCO",   totalGrDb,      true,  BLUE_LED_BRIGHT);

    // Telemetry line above bayLockBtn (y = 182..196)
    if (lockFeedbackCounter > 0)
    {
        g.setColour (AMBER_LED_BRIGHT);
        g.setFont (montserratSemiBold (9.0f, 0.03f));
        g.drawText (lockStatusMsg, 554, 182, 198, 14, juce::Justification::centred);
    }
    else
    {
        const float heldDb = audioProcessor.getLastHoldPerceivedDb();
        g.setColour (juce::Colour (0xFF959CA8));
        g.setFont (montserratItalic (9.0f));
        g.drawText ("Ultimo suonato: " + juce::String (heldDb, 1) + " dB",
                    554, 182, 198, 14, juce::Justification::centred);
    }

    // 6. Lower Brushed Aluminum Deck: Silkscreen Titles & Short Functional Explanations
    struct KnobSilkscreen
    {
        const char* title;
        const char* subtitle;
    };

    const KnobSilkscreen silkscreens[6] = {
        { "SOGLIA MAX",    "Tetto Max Volume" },
        { "INPUT GAIN",    "Spinta Ingresso" },
        { "FILTER TAMER",  "Domatore Filtro" },
        { "CLAMP SPEED",   "Velocita Blocco" },
        { "ANALOG WARMTH", "Calore Sulla Soglia" },
        { "OUTPUT TRIM",   "Volume Finale" }
    };

    constexpr int startX = 18;
    constexpr int colW   = 124;
    constexpr int knobW  = 114;

    for (int i = 0; i < 6; ++i)
    {
        const int cx = startX + i * colW;

        // Jet-black silkscreen title above knob
        g.setColour (TEXT_DARK);
        g.setFont (montserratSemiBold (10.0f, 0.06f));
        g.drawText (silkscreens[i].title, cx, 254, knobW, 13, juce::Justification::centred);

        // High-contrast functional role below knob's digital badge
        g.setColour (TEXT_MUTED);
        g.setFont (montserratItalic (9.2f));
        g.drawText (silkscreens[i].subtitle, cx, 356, knobW, 13, juce::Justification::centred);
    }

    // Vertical silkscreen divider lines between knobs
    g.setColour (PANEL_LINE.withAlpha (0.20f));
    for (int i = 1; i < 6; ++i)
    {
        const int divX = startX + i * colW - 5;
        g.drawVerticalLine (divX, 256.0f, 368.0f);
    }

    // 7. Dedicated High-Contrast Bottom "INFO CONTROLLO" Strip (x = 12, y = 378, w = 756, h = 42)
    const juce::Rectangle<float> infoBox (12.0f, 378.0f, static_cast<float> (getWidth() - 24), 42.0f);
    g.setColour (juce::Colour (0xFF101216));
    g.fillRoundedRectangle (infoBox, 5.0f);
    g.setColour (AMBER_LED.withAlpha (0.65f));
    g.drawRoundedRectangle (infoBox, 5.0f, 1.0f);

    // Amber [i] badge on the left of the Info Strip
    const juce::Rectangle<float> iBadge (20.0f, 386.0f, 48.0f, 26.0f);
    g.setColour (AMBER_LED.withAlpha (0.18f));
    g.fillRoundedRectangle (iBadge, 4.0f);
    g.setColour (AMBER_LED);
    g.drawRoundedRectangle (iBadge, 4.0f, 1.0f);
    g.setFont (montserratSemiBold (10.0f, 0.05f));
    g.drawText ("INFO", iBadge.toNearestInt(), juce::Justification::centred);

    // Line 1: Control Name & Primary Role (Warm Amber)
    g.setColour (AMBER_LED_BRIGHT);
    g.setFont (montserratSemiBold (10.0f, 0.03f));
    g.drawText (infoHeader, 76, 381, getWidth() - 96, 16, juce::Justification::centredLeft, true);

    // Line 2: Clear Explanation of what the control does (Crisp White)
    g.setColour (TEXT_BRIGHT);
    g.setFont (montserratSemiBold (9.5f, 0.01f));
    g.drawText (infoBody, 76, 398, getWidth() - 96, 16, juce::Justification::centredLeft, true);
}
