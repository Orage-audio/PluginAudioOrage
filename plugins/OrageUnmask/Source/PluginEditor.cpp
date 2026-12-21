#include "PluginEditor.h"
#include <cmath>

using namespace OrageTheme;

OrageUnmaskAudioProcessorEditor::OrageUnmaskAudioProcessorEditor (OrageUnmaskAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setLookAndFeel (&orageLnf);

    // Header Bypass Toggle (Orage Functional Red LED)
    bypassButton.setClickingTogglesState (true);
    bypassButton.getProperties().set ("bypassBtn", true);
    bypassButton.setTooltip ("Esclude lo scultore spettrale lasciando passare il segnale originale.");
    addAndMakeVisible (bypassButton);
    bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.getAPVTS(), "bypass", bypassButton);

    // Spectrum OLED Visualizer
    addAndMakeVisible (spectrumVisualizer);

    // 4 Orage Fluted Matte Black Rotary Knobs
    setupKnob (focusKnob,     "focus",     "PROFONDITA", " %",  0, 0);
    setupKnob (thresholdKnob, "threshold", "SOGLIA",     " dB", 1, 2);
    setupKnob (releaseKnob,   "release",   "RILASCIO",   " ms", 0, 0);
    setupKnob (scHpKnob,      "scHpFreq",  "FILTRO SC",  " Hz", 0, 2);

    focusKnob.slider.setTooltip ("Intensita dello scavo dinamico sulle frequenze in conflitto col sidechain.");
    thresholdKnob.slider.setTooltip ("Livello del segnale protagonista oltre il quale inizia lo scavo spettrale.");
    releaseKnob.slider.setTooltip ("Velocita con cui le bande tornano a 0 dB quando il protagonista tace.");
    scHpKnob.slider.setTooltip ("Taglia le basse frequenze dal segnale sidechain (es. rumore o sub) prima dell'analisi.");

    // Transient Safe Module Power Button (Functional Green LED)
    transientSafeButton.setClickingTogglesState (true);
    transientSafeButton.getProperties().set ("modPower", true);
    transientSafeButton.getProperties().set ("ledTag", 1);
    transientSafeButton.setTooltip ("Riconosce gli attacchi percussivi del sottofondo e riduce lo scavo per preservarne il punch.");
    addAndMakeVisible (transientSafeButton);
    transientSafeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.getAPVTS(), "transientSafe", transientSafeButton);

    // Auto-Update Badge
    addChildComponent (updateBadge);

    // Resizable Window
    resizeLimits.setSizeLimits (780, 540, 1500, 1000);
    setConstrainer (&resizeLimits);
    setResizable (true, true);
    setSize (940, 620);

    timerCallback();
    startTimerHz (30);
}

OrageUnmaskAudioProcessorEditor::~OrageUnmaskAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void OrageUnmaskAudioProcessorEditor::setupKnob (LabeledKnob& k, const char* paramId,
                                                 const juce::String& title, const juce::String& suffix,
                                                 int decimals, int accentTag)
{
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    k.slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                  juce::MathConstants<float>::pi * 2.75f, true);
    k.slider.getProperties().set ("accentTag", accentTag);
    k.slider.getProperties().set ("moduleActive", true);
    k.slider.textFromValueFunction = [suffix, decimals] (double v)
    {
        if (decimals == 0)
            return juce::String (juce::roundToInt (v)) + suffix;
        return juce::String (v, decimals) + suffix;
    };
    addAndMakeVisible (k.slider);

    k.title.setText (title, juce::dontSendNotification);
    k.title.setJustificationType (juce::Justification::centred);
    k.title.setFont (montserratSemiBold (10.0f, 0.14f));
    k.title.setColour (juce::Label::textColourId, TEXT_SECONDARY);
    addAndMakeVisible (k.title);

    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.getAPVTS(), paramId, k.slider);
}

void OrageUnmaskAudioProcessorEditor::layoutKnob (LabeledKnob& k, juce::Rectangle<int> cell)
{
    auto inner = cell.reduced (4, 6);
    k.title.setBounds (inner.removeFromTop (18));
    k.slider.setBounds (inner);
}

void OrageUnmaskAudioProcessorEditor::refreshDisplayNow()
{
    timerCallback();
}

void OrageUnmaskAudioProcessorEditor::timerCallback()
{
    const bool bypassed = audioProcessor.getAPVTS().getRawParameterValue ("bypass")->load() > 0.5f;
    const bool active = ! bypassed;

    focusKnob.slider.getProperties().set ("moduleActive", active);
    thresholdKnob.slider.getProperties().set ("moduleActive", active);
    releaseKnob.slider.getProperties().set ("moduleActive", active);
    scHpKnob.slider.getProperties().set ("moduleActive", active);

    const auto telemetry = audioProcessor.getEngine().getTelemetry();
    spectrumVisualizer.updateTelemetry (telemetry, bypassed);
    repaint();
}

void OrageUnmaskAudioProcessorEditor::drawPanelFrame (juce::Graphics& g, juce::Rectangle<int> bounds,
                                                      const juce::String& title, bool active)
{
    auto rf = bounds.toFloat();
    g.setColour (BG_CARDSTOCK);
    g.fillRoundedRectangle (rf, 6.0f);
    drawCardstockGrain (g, bounds);

    g.setColour (active ? HAIRLINE_STRONG.withAlpha (0.32f) : HAIRLINE);
    g.drawRoundedRectangle (rf.reduced (0.5f), 6.0f, 1.0f);

    if (active)
    {
        g.setColour (AMBER_ACCENT.withAlpha (0.65f));
        g.fillRect (rf.getX() + 14.0f, rf.getY(), 44.0f, 1.5f);
    }

    if (title.isNotEmpty())
    {
        g.setColour (active ? TEXT_PRIMARY : TEXT_MUTED);
        g.setFont (montserratSemiBold (10.0f, 0.14f));
        g.drawText (title, bounds.getX() + 14, bounds.getY() + 7, bounds.getWidth() - 28, 16,
                    juce::Justification::centredLeft, false);

        g.setColour (HAIRLINE);
        g.drawHorizontalLine (bounds.getY() + 28, rf.getX() + 12.0f, rf.getRight() - 12.0f);
    }
}

void OrageUnmaskAudioProcessorEditor::paintDiagnostics (juce::Graphics& g, juce::Rectangle<int> bounds,
                                                        const orage_unmask::TelemetryData& t, bool bypassed)
{
    drawPanelFrame (g, bounds, "", ! bypassed);

    // Header row inside diagnostic strip
    auto headerRow = juce::Rectangle<int> (bounds.getX() + 14, bounds.getY() + 6, bounds.getWidth() - 28, 20);
    drawFunctionalLed (g, static_cast<float> (headerRow.getX() + 5), static_cast<float> (headerRow.getCentreY()),
                       3.2f, bypassed ? LED_RED : (t.isSidechainActive ? LED_GREEN : LED_AMBER), true);

    g.setColour (TEXT_PRIMARY);
    g.setFont (montserratSemiBold (10.0f, 0.14f));
    g.drawText ("TELEMETRIA CONFLITTI IN TEMPO REALE",
                headerRow.withTrimmedLeft (16), juce::Justification::centredLeft, false);

    const juce::String statusTxt = bypassed
        ? "BYPASS ATTIVO"
        : (t.isSidechainActive ? "SIDECHAIN AGGANCIATO" : "IN ATTESA BUS SIDECHAIN");
    g.setColour (bypassed ? LED_RED : (t.isSidechainActive ? LED_GREEN : TEXT_MUTED));
    g.setFont (montserratSemiBold (9.5f, 0.12f));
    g.drawText (statusTxt, headerRow, juce::Justification::centredRight, false);

    g.setColour (HAIRLINE);
    g.drawHorizontalLine (bounds.getY() + 29, static_cast<float> (bounds.getX() + 12),
                          static_cast<float> (bounds.getRight() - 12));

    // 3 open hairline-separated columns (no nested boxes)
    auto colsArea = bounds.withTrimmedTop (34).reduced (14, 6);
    const int colW = colsArea.getWidth() / 3;

    auto drawCol = [&] (juce::Rectangle<int> c, bool drawLeftDivider,
                        const juce::String& label, const juce::String& detail,
                        const juce::String& metric, juce::Colour accent)
    {
        if (drawLeftDivider)
        {
            g.setColour (HAIRLINE);
            g.drawVerticalLine (c.getX(), static_cast<float> (c.getY() + 2), static_cast<float> (c.getBottom() - 2));
            c = c.withTrimmedLeft (14);
        }
        c = c.withTrimmedRight (10);

        auto top = c.removeFromTop (15);
        g.setColour (TEXT_MUTED);
        g.setFont (montserratSemiBold (9.0f, 0.12f));
        g.drawText (label, top, juce::Justification::centredLeft, true);

        auto mid = c.removeFromTop (20);
        g.setColour (accent);
        g.setFont (montserratSemiBold (13.0f, 0.02f));
        g.drawText (metric, mid, juce::Justification::centredLeft, true);

        g.setColour (TEXT_SECONDARY);
        g.setFont (montserratRegular (10.5f, 0.01f));
        g.drawText (detail, c, juce::Justification::centredLeft, true);
    };

    const juce::String f1Str = juce::String (juce::roundToInt (t.bandFreqs[0])) + " Hz";
    const float f2 = t.bandFreqs[2];
    const juce::String f2Str = (f2 >= 1000.0f)
        ? (juce::String (f2 / 1000.0f, 1) + " kHz")
        : (juce::String (juce::roundToInt (f2)) + " Hz");

    const juce::String hrMetric = (! bypassed && t.maxHeadroomGainedDb > 0.4f)
        ? ("+" + juce::String (t.maxHeadroomGainedDb, 1) + " dB liberati")
        : "0.0 dB | In ascolto";

    const juce::String formantMetric = (! bypassed && t.isSidechainActive)
        ? ("Formante " + f2Str + " attiva")
        : ("Ancorata a " + f2Str);

    const bool transGuardActive = (! bypassed && t.isTransientProtected);
    const juce::String transMetric = transGuardActive
        ? "Attacco protetto | 0 ms"
        : (transientSafeButton.getToggleState() ? "Pronto | 0.0 ms" : "Disattivato");

    auto col0 = colsArea.removeFromLeft (colW);
    auto col1 = colsArea.removeFromLeft (colW);
    auto col2 = colsArea;

    drawCol (col0, false,
             "CONFLITTO MEDIO-BASSO",
             "Tracking automatico a " + f1Str + " sul sottofondo",
             hrMetric,
             (! bypassed && t.maxHeadroomGainedDb > 0.4f) ? AMBER_ACCENT : TEXT_PRIMARY);

    drawCol (col1, true,
             "CHIAREZZA VOCE / LEAD",
             t.isSidechainActive ? "Spazio dinamico nella fascia presenze" : "Invia voce o lead su Sidechain CH 3/4",
             formantMetric,
             (! bypassed && t.isSidechainActive) ? LED_BLUE : TEXT_PRIMARY);

    drawCol (col2, true,
             "PROTEZIONE TRANSIENTI",
             transGuardActive ? "Scavo attenuato durante l'attacco" : "Preserva punch di batteria e percussioni",
             transMetric,
             transGuardActive ? LED_GREEN : TEXT_SECONDARY);
}

void OrageUnmaskAudioProcessorEditor::paint (juce::Graphics& g)
{
    const int w = getWidth();
    const int h = getHeight();
    const bool bypassed = audioProcessor.getAPVTS().getRawParameterValue ("bypass")->load() > 0.5f;
    const auto t = audioProcessor.getEngine().getTelemetry();

    // Pure studio black global canvas
    g.fillAll (BG_BLACK);

    //--------------------------------------------------------------------------
    // Top Header Bar (0..54 px)
    //--------------------------------------------------------------------------
    g.setColour (HAIRLINE);
    g.drawHorizontalLine (54, 0.0f, static_cast<float> (w));

    // Official Brand Wordmark (Fugaz One)
    g.setColour (TEXT_WHITE);
    g.setFont (getOrageLogoFont (24.0f));
    g.drawText ("Orage", 18, 12, 76, 26, juce::Justification::centredLeft);

    g.setColour (AMBER_ACCENT);
    g.setFont (getOrageLogoFont (22.0f));
    g.drawText ("UNMASK", 84, 13, 120, 24, juce::Justification::centredLeft);

    g.setColour (TEXT_MUTED);
    g.setFont (montserratSemiBold (9.0f, 0.14f));
    g.drawText ("SCULTORE SPETTRALE SIDECHAIN", 18, 37, 230, 12, juce::Justification::centredLeft);

    // Center Hairline Sidechain Status Readout
    const int scW = 248;
    auto scBox = juce::Rectangle<float> (static_cast<float> (w - scW) * 0.5f, 14.0f, static_cast<float> (scW), 26.0f);
    g.setColour (BG_CARDSTOCK);
    g.fillRoundedRectangle (scBox, 4.0f);
    g.setColour (t.isSidechainActive ? LED_GREEN.withAlpha (0.50f) : HAIRLINE);
    g.drawRoundedRectangle (scBox, 4.0f, 1.0f);

    drawFunctionalLed (g, scBox.getX() + 14.0f, scBox.getCentreY(), 3.2f,
                       t.isSidechainActive ? LED_GREEN : LED_AMBER, t.isSidechainActive);

    g.setFont (montserratSemiBold (9.5f, 0.10f));
    g.setColour (TEXT_SECONDARY);
    g.drawText ("SIDECHAIN:", scBox.withTrimmedLeft (24.0f).removeFromLeft (72.0f),
                juce::Justification::centredLeft, false);

    g.setColour (t.isSidechainActive ? LED_GREEN : TEXT_MUTED);
    g.drawText (t.isSidechainActive ? "CH 3/4  ATTIVO" : "CH 3/4  IN ATTESA",
                scBox.withTrimmedLeft (98.0f).withTrimmedRight (8.0f),
                juce::Justification::centredLeft, false);

    //--------------------------------------------------------------------------
    // Controls Cardstock Panel (5 open hairline columns)
    //--------------------------------------------------------------------------
    drawPanelFrame (g, controlsPanelRect, "CONTROLLI DI SCAVO DINAMICO", ! bypassed);

    auto innerCtrl = controlsPanelRect.withTrimmedTop (30).reduced (10, 6);
    const int colW = innerCtrl.getWidth() / 5;
    g.setColour (HAIRLINE);
    for (int i = 1; i < 5; ++i)
    {
        const int x = innerCtrl.getX() + i * colW;
        g.drawVerticalLine (x, static_cast<float> (innerCtrl.getY() + 6), static_cast<float> (innerCtrl.getBottom() - 6));
    }

    // Transient Safe column helper copy & live headroom readout
    {
        auto tArea = transientColRect.reduced (8, 4);
        const int descY = transientSafeButton.getBottom() + 8;
        auto descRect = juce::Rectangle<int> (tArea.getX(), descY, tArea.getWidth(), tArea.getBottom() - descY);
        g.setColour (TEXT_SECONDARY);
        g.setFont (montserratRegular (10.5f, 0.01f));
        g.drawFittedText ("Preserva gli attacchi percussivi del sottofondo senza smussare il punch.",
                          descRect, juce::Justification::centredTop, 3);
    }

    //--------------------------------------------------------------------------
    // Diagnostic Telemetry Strip
    //--------------------------------------------------------------------------
    paintDiagnostics (g, diagnosticPanelRect, t, bypassed);

    //--------------------------------------------------------------------------
    // Bottom Footer Bar (h - 30 .. h)
    //--------------------------------------------------------------------------
    const int footerY = h - 30;
    g.setColour (HAIRLINE);
    g.drawHorizontalLine (footerY, 0.0f, static_cast<float> (w));

    drawFunctionalLed (g, 22.0f, static_cast<float> (footerY + 15), 3.2f,
                       bypassed ? LED_RED : (t.isSidechainActive ? LED_GREEN : LED_AMBER), true);

    const juce::String footerStatus = bypassed
        ? "BYPASS ATTIVO  |  Segnale diretto non processato"
        : (t.isSidechainActive
            ? "Latenza 0.0 ms  |  Scavo spettrale attivo in tempo reale su 4 bande adattive"
            : "Latenza 0.0 ms  |  Invia la voce o il lead al bus Sidechain (CH 3/4) per iniziare");

    g.setColour (TEXT_SECONDARY);
    g.setFont (montserratRegular (10.8f, 0.01f));
    g.drawText (footerStatus, 34, footerY + 5, w - 350, 20, juce::Justification::centredLeft, true);

    g.setColour (TEXT_MUTED);
    g.setFont (montserratSemiBold (9.8f, 0.08f));
    const int verRight = updateBadge.isVisible() ? (w - 156) : (w - 18);
    g.drawText ("ORAGE AUDIO  |  v1.0.0", verRight - 160, footerY + 5, 160, 20, juce::Justification::centredRight, false);
}

void OrageUnmaskAudioProcessorEditor::resized()
{
    const int w = getWidth();
    const int h = getHeight();

    // Header
    bypassButton.setBounds (w - 102, 14, 84, 26);

    // Main content area
    auto area = getLocalBounds();
    area.removeFromTop (54);
    area.removeFromBottom (30);
    area.reduce (16, 12);

    const int availH = area.getHeight();
    const int diagH = juce::jlimit (100, 126, juce::roundToInt (availH * 0.21f));
    const int ctrlH = juce::jlimit (148, 186, juce::roundToInt (availH * 0.32f));
    const int specH = juce::jmax (160, availH - ctrlH - diagH - 20);

    // 1. Spectrum OLED
    spectrumVisualizer.setBounds (area.removeFromTop (specH));
    area.removeFromTop (10);

    // 2. Controls Cardstock Panel
    controlsPanelRect = area.removeFromTop (ctrlH);
    auto innerCtrl = controlsPanelRect.withTrimmedTop (30).reduced (10, 4);
    const int colW = innerCtrl.getWidth() / 5;

    layoutKnob (focusKnob,     innerCtrl.removeFromLeft (colW));
    layoutKnob (thresholdKnob, innerCtrl.removeFromLeft (colW));
    layoutKnob (releaseKnob,   innerCtrl.removeFromLeft (colW));
    layoutKnob (scHpKnob,      innerCtrl.removeFromLeft (colW));

    transientColRect = innerCtrl;
    auto btnWrap = transientColRect.reduced (12, 10);
    transientSafeButton.setBounds (btnWrap.getX(), btnWrap.getY() + 14, btnWrap.getWidth(), 30);

    area.removeFromTop (10);

    // 3. Diagnostic Strip
    diagnosticPanelRect = area;

    // 4. Auto-Update Badge in Footer
    updateBadge.setBounds (w - 148, h - 25, 132, 20);
}
