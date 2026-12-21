#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

namespace plf
{

using namespace OrageTheme;

namespace
{
constexpr int kTopBarHeight     = 54;
constexpr int kFooterHeight     = 28;
constexpr int kTonalPanelHeight = 292;
constexpr int kEqPanelHeight    = 152;

juce::Colour colourForLight(TrafficLight light)
{
    switch (light)
    {
        case TrafficLight::Green:    return LED_GREEN;
        case TrafficLight::Yellow:   return LED_AMBER;
        case TrafficLight::Red:      return LED_RED;
        case TrafficLight::Inactive:
        default:                     return TEXT_MUTED;
    }
}

juce::String formatDbValue(double v, int decimals = 1)
{
    if (!std::isfinite(v))
        return "-inf";
    return juce::String(v, decimals);
}

juce::String formatDuration(double seconds)
{
    const int total = std::max(0, static_cast<int>(std::floor(seconds)));
    const int mins  = total / 60;
    const int secs  = total % 60;
    return juce::String::formatted("%02d:%02d", mins, secs);
}
} // namespace

// Transparent tooltip region that never steals clicks (preserves double-click reset)
class OrageBalancerAudioProcessorEditor::TooltipZone : public juce::Component,
                                                       public juce::SettableTooltipClient
{
public:
    explicit TooltipZone(const juce::String& tipText)
    {
        setTooltip(tipText);
        setInterceptsMouseClicks(false, false);
    }
};

//==============================================================================
// Orage-styled Modal Settings Overlay for Target Thresholds
//==============================================================================
class OrageBalancerAudioProcessorEditor::SettingsOverlay : public juce::Component
{
public:
    SettingsOverlay(OrageBalancerAudioProcessor& proc, OrageLookAndFeel& lnf, std::function<void()> onCloseCallback)
        : processor(proc), orageLnfRef(lnf), onClose(std::move(onCloseCallback))
    {
        setLookAndFeel(&orageLnfRef);

        addAndMakeVisible(viewport);
        viewport.setViewedComponent(&content, false);
        viewport.setScrollBarsShown(true, false);

        const auto cfg = processor.getSettingsCopy();
        titleLabel.setText("IMPOSTAZIONI SOGLIE TARGET  |  " + juce::String(getReferenceCurveProfile(cfg.referenceCurve).name).toUpperCase(),
                           juce::dontSendNotification);
        titleLabel.setFont(montserratSemiBold(12.5f, 0.12f));
        titleLabel.setColour(juce::Label::textColourId, TEXT_PRIMARY);
        addAndMakeVisible(titleLabel);

        btnRestoreDefaults.setButtonText("RIPRISTINA CURVA");
        btnRestoreDefaults.setTooltip("Ripristina tutte le soglie ai valori predefiniti della curva di riferimento corrente.");
        btnRestoreDefaults.onClick = [this]()
        {
            TargetSettings s = processor.getSettingsCopy();
            s.resetToLaoumDefaults();
            processor.updateSettings(s);
            loadFromSettings(s);
        };
        addAndMakeVisible(btnRestoreDefaults);

        btnApply.setButtonText("APPLICA");
        btnApply.getProperties().set("primary", true);
        btnApply.setTooltip("Salva ed applica immediatamente le soglie modificate.");
        btnApply.onClick = [this]() { applyToProcessor(); };
        addAndMakeVisible(btnApply);

        btnClose.setButtonText("CHIUDI");
        btnClose.setTooltip("Applica le modifiche e chiude il pannello soglie.");
        btnClose.onClick = [this]()
        {
            applyToProcessor();
            if (onClose) onClose();
        };
        addAndMakeVisible(btnClose);

        buildFields();
        loadFromSettings(cfg);
    }

    ~SettingsOverlay() override
    {
        setLookAndFeel(nullptr);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(BG_BLACK.withAlpha(0.86f));
        auto panel = getLocalBounds().reduced(42, 32);
        auto pf = panel.toFloat();

        g.setColour(BG_CARDSTOCK);
        g.fillRoundedRectangle(pf, 6.0f);
        drawCardstockGrain(g, panel);

        g.setColour(HAIRLINE_STRONG.withAlpha(0.45f));
        g.drawRoundedRectangle(pf.reduced(0.5f), 6.0f, 1.0f);

        g.setColour(AMBER_ACCENT);
        g.fillRect(pf.getX() + 16.0f, pf.getY(), 56.0f, 2.0f);

        g.setColour(HAIRLINE);
        g.drawHorizontalLine(panel.getY() + 50, pf.getX() + 14.0f, pf.getRight() - 14.0f);
    }

    void resized() override
    {
        auto panel = getLocalBounds().reduced(42, 32);
        auto header = panel.removeFromTop(50).reduced(16, 10);
        btnClose.setBounds(header.removeFromRight(84));
        header.removeFromRight(8);
        btnApply.setBounds(header.removeFromRight(88));
        header.removeFromRight(8);
        btnRestoreDefaults.setBounds(header.removeFromRight(158));
        titleLabel.setBounds(header);

        auto vpBounds = panel.reduced(16, 10);
        viewport.setBounds(vpBounds);

        const int rowH = 30;
        const int colW = (vpBounds.getWidth() - 28) / 2;
        const int numRows = (static_cast<int>(fields.size()) + 1) / 2;
        content.setSize(vpBounds.getWidth() - 18, std::max(300, numRows * (rowH + 6) + 20));

        for (size_t i = 0; i < fields.size(); ++i)
        {
            const int col = static_cast<int>(i % 2);
            const int row = static_cast<int>(i / 2);
            const int x   = col * (colW + 12);
            const int y   = row * (rowH + 6) + 6;
            auto r = juce::Rectangle<int>(x, y, colW, rowH);
            fields[i].label->setBounds(r.removeFromLeft(colW - 92));
            fields[i].editor->setBounds(r.reduced(2, 3));
        }
    }

private:
    struct FieldEntry
    {
        std::unique_ptr<juce::Label>      label;
        std::unique_ptr<juce::TextEditor> editor;
        std::function<double(const TargetSettings&)> getter;
        std::function<void(TargetSettings&, double)> setter;
    };

    void addField(const juce::String& caption,
                  std::function<double(const TargetSettings&)> getter,
                  std::function<void(TargetSettings&, double)> setter)
    {
        FieldEntry f;
        f.label = std::make_unique<juce::Label>();
        f.label->setText(caption, juce::dontSendNotification);
        f.label->setFont(montserratRegular(11.5f, 0.01f));
        f.label->setColour(juce::Label::textColourId, TEXT_PRIMARY);
        content.addAndMakeVisible(*f.label);

        f.editor = std::make_unique<juce::TextEditor>();
        f.editor->setFont(montserratSemiBold(11.5f, 0.03f));
        f.editor->setColour(juce::TextEditor::backgroundColourId, BG_BLACK);
        f.editor->setColour(juce::TextEditor::textColourId, AMBER_ACCENT);
        f.editor->setColour(juce::TextEditor::outlineColourId, HAIRLINE_STRONG);
        f.editor->setColour(juce::TextEditor::focusedOutlineColourId, AMBER_ACCENT);
        f.editor->setInputRestrictions(12, "-0123456789.");
        content.addAndMakeVisible(*f.editor);

        f.getter = std::move(getter);
        f.setter = std::move(setter);
        fields.push_back(std::move(f));
    }

    void buildFields()
    {
        addField("Bilanciatore Max Correzione (dB)",  [](const auto& s) { return s.eqMaxGainDb; },         [](auto& s, double v) { s.eqMaxGainDb = juce::jlimit(1.0, 18.0, v); });
        addField("MASTER LUFS Verde Min",            [](const auto& s) { return s.lufsGreenMin; },        [](auto& s, double v) { s.lufsGreenMin = v; });
        addField("MASTER LUFS Verde Max",            [](const auto& s) { return s.lufsGreenMax; },        [](auto& s, double v) { s.lufsGreenMax = v; });
        addField("MASTER LUFS Attenzione Min",       [](const auto& s) { return s.lufsYellowMin; },       [](auto& s, double v) { s.lufsYellowMin = v; });
        addField("MASTER LUFS Attenzione Max",       [](const auto& s) { return s.lufsYellowMax; },       [](auto& s, double v) { s.lufsYellowMax = v; });
        addField("MASTER Attesa Minima LUFS (s)",    [](const auto& s) { return s.lufsMinSeconds; },      [](auto& s, double v) { s.lufsMinSeconds = juce::jlimit(1.0, 120.0, v); });
        addField("MASTER True Peak Verde Max",       [](const auto& s) { return s.truePeakGreenMax; },    [](auto& s, double v) { s.truePeakGreenMax = v; });
        addField("MASTER True Peak Rosso / OVER",    [](const auto& s) { return s.truePeakRedThreshold; },[](auto& s, double v) { s.truePeakRedThreshold = v; });
        addField("MIX Sample Peak Verde Min",        [](const auto& s) { return s.mixPeakGreenMin; },     [](auto& s, double v) { s.mixPeakGreenMin = v; });
        addField("MIX Sample Peak Verde Max",        [](const auto& s) { return s.mixPeakGreenMax; },     [](auto& s, double v) { s.mixPeakGreenMax = v; });
        addField("MIX Sample Peak Rosso Max",        [](const auto& s) { return s.mixPeakRedThreshold; }, [](auto& s, double v) { s.mixPeakRedThreshold = v; });

        addField("Gate Programma Bande (LUFS)",      [](const auto& s) { return s.bandGateLufs; },        [](auto& s, double v) { s.bandGateLufs = v; });
        addField("SUB Verde Min (%)",                [](const auto& s) { return s.subGreenMin; },         [](auto& s, double v) { s.subGreenMin = v; });
        addField("SUB Verde Max (%)",                [](const auto& s) { return s.subGreenMax; },         [](auto& s, double v) { s.subGreenMax = v; });
        addField("SUB Attenzione Basso (%)",         [](const auto& s) { return s.subYellowLow; },        [](auto& s, double v) { s.subYellowLow = v; });
        addField("SUB Rosso Max (%)",                [](const auto& s) { return s.subRedMax; },           [](auto& s, double v) { s.subRedMax = v; });

        addField("SOTTO 250 Attenzione Basso (%)",   [](const auto& s) { return s.under250YellowLow; },   [](auto& s, double v) { s.under250YellowLow = v; });
        addField("SOTTO 250 Verde Min (%)",          [](const auto& s) { return s.under250GreenMin; },    [](auto& s, double v) { s.under250GreenMin = v; });
        addField("SOTTO 250 Verde Max (%)",          [](const auto& s) { return s.under250GreenMax; },    [](auto& s, double v) { s.under250GreenMax = v; });
        addField("SOTTO 250 Rosso Max (%)",          [](const auto& s) { return s.under250RedMax; },      [](auto& s, double v) { s.under250RedMax = v; });

        addField("ARIA Verde Min (%)",               [](const auto& s) { return s.ariaGreenMin; },        [](auto& s, double v) { s.ariaGreenMin = v; });
        addField("ARIA Rosso Sotto (%)",             [](const auto& s) { return s.ariaRedMin; },          [](auto& s, double v) { s.ariaRedMin = v; });
        addField("Drop senza Aria Soglia (LUFS)",    [](const auto& s) { return s.dropNoAirLufs; },       [](auto& s, double v) { s.dropNoAirLufs = v; });
        addField("Drop senza Aria Durata (s)",       [](const auto& s) { return s.dropNoAirSeconds; },    [](auto& s, double v) { s.dropNoAirSeconds = juce::jlimit(1.0, 60.0, v); });

        addField("Correlazione Verde Min",           [](const auto& s) { return s.corrGreenMin; },        [](auto& s, double v) { s.corrGreenMin = juce::jlimit(-1.0, 1.0, v); });
        addField("Correlazione Attenzione Min",      [](const auto& s) { return s.corrYellowMin; },       [](auto& s, double v) { s.corrYellowMin = juce::jlimit(-1.0, 1.0, v); });
        addField("Avviso Mono Durata (s)",           [](const auto& s) { return s.monoWarnSeconds; },     [](auto& s, double v) { s.monoWarnSeconds = juce::jlimit(0.2, 20.0, v); });

        addField("Silenzio / Coda Soglia (dBFS)",    [](const auto& s) { return s.silenceThresholdDb; },  [](auto& s, double v) { s.silenceThresholdDb = juce::jlimit(-80.0, -20.0, v); });
        addField("Silenzio / Coda Durata (s)",       [](const auto& s) { return s.silenceSeconds; },      [](auto& s, double v) { s.silenceSeconds = juce::jlimit(0.5, 20.0, v); });
        addField("Sezione Ferma Tolleranza LUFS",    [](const auto& s) { return s.plateauLufsTolDb; },    [](auto& s, double v) { s.plateauLufsTolDb = juce::jlimit(0.2, 6.0, v); });
        addField("Sezione Ferma Tolleranza Bande %", [](const auto& s) { return s.plateauBandTolPct; },   [](auto& s, double v) { s.plateauBandTolPct = juce::jlimit(0.5, 15.0, v); });
        addField("Sezione Ferma Attenzione (s)",     [](const auto& s) { return s.plateauYellowSeconds; },[](auto& s, double v) { s.plateauYellowSeconds = juce::jlimit(5.0, 180.0, v); });
        addField("Sezione Ferma Avviso (s)",         [](const auto& s) { return s.plateauRedSeconds; },   [](auto& s, double v) { s.plateauRedSeconds = juce::jlimit(10.0, 240.0, v); });
    }

    void loadFromSettings(const TargetSettings& s)
    {
        for (auto& f : fields)
            f.editor->setText(juce::String(f.getter(s), 2), juce::dontSendNotification);
    }

    void applyToProcessor()
    {
        TargetSettings s = processor.getSettingsCopy();
        for (const auto& f : fields)
        {
            const juce::String txt = f.editor->getText().trim();
            if (txt.isNotEmpty())
                f.setter(s, txt.getDoubleValue());
        }
        processor.updateSettings(s);
    }

    OrageBalancerAudioProcessor& processor;
    OrageLookAndFeel& orageLnfRef;
    std::function<void()> onClose;
    juce::Label titleLabel;
    juce::TextButton btnRestoreDefaults;
    juce::TextButton btnApply;
    juce::TextButton btnClose;
    juce::Viewport viewport;
    juce::Component content;
    std::vector<FieldEntry> fields;
};

//==============================================================================
// OrageBalancerAudioProcessorEditor
//==============================================================================
OrageBalancerAudioProcessorEditor::OrageBalancerAudioProcessorEditor(OrageBalancerAudioProcessor& p)
    : AudioProcessorEditor(&p), processorRef(p)
{
    setLookAndFeel(&orageLnf);

    cachedSettings    = processorRef.getSettingsCopy();
    displayedSnapshot = processorRef.getSnapshotCopy();

    auto makeTip = [this](const juce::String& text) -> TooltipZone*
    {
        auto z = std::make_unique<TooltipZone>(text);
        auto* raw = z.get();
        addAndMakeVisible(*raw);
        tooltipZones.push_back(std::move(z));
        return raw;
    };

    tzTonal      = makeTip("Corridoio di Bilanciamento Tonale del macro-genere selezionato con lo spettro misurato del master sovrapposto (bianco = dentro target, ambra = fuori target).");
    tzIntegrated = makeTip("Loudness integrato ITU-R BS.1770 con doppio gate dall'ultimo reset (doppio clic per azzerare).");
    tzMomentary  = makeTip("Loudness momentaneo su finestra scorrevole di 400 ms.");
    tzShortTerm  = makeTip("Loudness a breve termine su finestra scorrevole di 3 secondi.");
    tzLraPsr     = makeTip("LRA misura l'escursione dinamica; PSR indica la cresta True Peak meno Short-Term LUFS.");
    tzTruePeak   = makeTip("Picco reale inter-campione (4x FIR polifase): avviso OVER sopra -0.5 dBTP.");
    tzSamplePeak = makeTip("Picco massimo dei campioni digitali in dBFS (valutato in modalita MIX per il margine del limiter).");
    tzHistory    = makeTip("Andamento degli ultimi 60 secondi di Short-Term LUFS con fascia verde del target MASTER.");
    tzBands      = makeTip("Distribuzione percentuale dell'energia spettrale rispetto ai target della curvatura attiva.");
    tzCorr       = makeTip("Correlazione di fase L/R da -1 a +1 (soglie regolabili dal pulsante Soglie).");
    tzSide       = makeTip("Percentuale di energia Side rispetto alla somma Mid + Side.");
    tzPlateau    = makeTip("Indicazione orientativa: segnala se dinamica e spettro restano quasi invariati a lungo.");
    tzSilence    = makeTip("Rileva silenzio o coda sotto soglia mentre il trasporto della DAW e in riproduzione.");
    tzEqCurve    = makeTip("Curva correttiva a 8 bande appresa in tempo reale per allineare il master alla curvatura di riferimento selezionata.");

    // Reference Curve Selector ComboBox (7 Musical Macro-Genres)
    for (int i = 0; i < static_cast<int>(ReferenceCurve::Count); ++i)
    {
        const auto& prof = getReferenceCurveProfile(static_cast<ReferenceCurve>(i));
        comboReferenceCurve.addItem(prof.name, i + 1);
    }
    comboReferenceCurve.setSelectedId(static_cast<int>(cachedSettings.referenceCurve) + 1, juce::dontSendNotification);
    comboReferenceCurve.setTooltip("Seleziona la curvatura tonale di riferimento per macro-genere (aggiorna corridoio target, semafori, LUFS e bilanciatore adattivo).");
    comboReferenceCurve.onChange = [this]()
    {
        if (updatingCurveBox) return;
        const int idx = comboReferenceCurve.getSelectedId() - 1;
        if (idx >= 0 && idx < static_cast<int>(ReferenceCurve::Count))
            applyReferenceCurve(static_cast<ReferenceCurve>(idx));
    };
    addAndMakeVisible(comboReferenceCurve);

    // Tonal Balance Layer Selector Toggles (PRE = Blue, POST = Amber/White, REF = Green)
    btnLayerPre.getProperties().set("modPower", true);
    btnLayerPre.getProperties().set("ledTag", 2); // Functional Blue LED
    btnLayerPre.setTooltip("Mostra/nascondi lo spettro originale PRE-correzione (blu).");
    btnLayerPre.onClick = [this]() { toggleSpectrumPre(); };
    addAndMakeVisible(btnLayerPre);

    btnLayerPost.getProperties().set("modPower", true);
    btnLayerPost.getProperties().set("ledTag", 0); // Warm Orage Amber LED
    btnLayerPost.setTooltip("Mostra/nascondi lo spettro POST-correzione (bianco dentro target, ambra fuori target).");
    btnLayerPost.onClick = [this]() { toggleSpectrumPost(); };
    addAndMakeVisible(btnLayerPost);

    btnLayerRef.getProperties().set("modPower", true);
    btnLayerRef.getProperties().set("ledTag", 1); // Functional Green LED
    btnLayerRef.setTooltip("Mostra/nascondi il corridoio di riferimento (REF) del macro-genere selezionato (verde).");
    btnLayerRef.onClick = [this]() { toggleSpectrumRef(); };
    addAndMakeVisible(btnLayerRef);

    // Tonal Balance View Mode Tabs
    btnViewFine.getProperties().set("scaleTab", true);
    btnViewFine.setTooltip("Vista FINE: mostra il corridoio target continuo 20 Hz - 20 kHz e lo spettro misurato del master.");
    btnViewFine.onClick = [this]() { applyTonalView(TonalViewMode::Fine); };
    addAndMakeVisible(btnViewFine);

    btnViewBroad.getProperties().set("scaleTab", true);
    btnViewBroad.setTooltip("Vista BROAD: mostra le 4 macro-bande (LOW, LOW-MID, HIGH-MID, HIGH) con finestre target e barre di cresta.");
    btnViewBroad.onClick = [this]() { applyTonalView(TonalViewMode::Broad); };
    addAndMakeVisible(btnViewBroad);

    // Header Mode & Window Tabs
    btnModeMix.getProperties().set("scaleTab", true);
    btnModeMix.setTooltip("Modalita MIX: inserisci il plugin PRIMA del limiter per controllare l'headroom (-6 dBFS).");
    btnModeMix.onClick = [this]() { applyMode(Mode::Mix); };
    addAndMakeVisible(btnModeMix);

    btnModeMaster.getProperties().set("scaleTab", true);
    btnModeMaster.setTooltip("Modalita MASTER: inserisci il plugin DOPO il limiter per controllare LUFS integrati e True Peak.");
    btnModeMaster.onClick = [this]() { applyMode(Mode::Master); };
    addAndMakeVisible(btnModeMaster);

    btnWin3s.getProperties().set("scaleTab", true);
    btnWin3s.setTooltip("Calcola le bande e la correlazione sugli ultimi 3 secondi.");
    btnWin3s.onClick = [this]() { applyWindow(IntegrationWindow::Sec3); };
    addAndMakeVisible(btnWin3s);

    btnWin10s.getProperties().set("scaleTab", true);
    btnWin10s.setTooltip("Finestra consigliata (10 s): media ideale per confrontare sezioni e brani completi.");
    btnWin10s.onClick = [this]() { applyWindow(IntegrationWindow::Sec10); };
    addAndMakeVisible(btnWin10s);

    btnWinReset.getProperties().set("scaleTab", true);
    btnWinReset.setTooltip("Calcola le bande e la correlazione sull'intero intervallo dall'ultimo reset.");
    btnWinReset.onClick = [this]() { applyWindow(IntegrationWindow::SinceReset); };
    addAndMakeVisible(btnWinReset);

    // Header Action Buttons
    btnFreeze.setTooltip("Congela tutte le letture correnti sullo schermo per analizzarle con calma.");
    btnFreeze.onClick = [this]() { toggleFreeze(); };
    addAndMakeVisible(btnFreeze);

    btnReset.getProperties().set("bypassBtn", true);
    btnReset.setTooltip("Azzera tutte le misure accumulate, i picchi max-hold, il timer e gli avvisi.");
    btnReset.onClick = [this]()
    {
        processorRef.requestReset();
        if (frozen)
            frozen = false;
        refreshDisplayNow();
    };
    addAndMakeVisible(btnReset);

    btnCopyReport.setTooltip("Copia negli appunti un report testuale completo da incollare nelle note di sessione.");
    btnCopyReport.onClick = [this]() { copyReportToClipboard(); };
    addAndMakeVisible(btnCopyReport);

    btnSettings.setTooltip("Apre il pannello per personalizzare le soglie target (LUFS, bande, stereo ed EQ).");
    btnSettings.onClick = [this]() { openSettings(); };
    addAndMakeVisible(btnSettings);

    // Adaptive Balancer Controls
    btnEqToggle.getProperties().set("modPower", true);
    btnEqToggle.getProperties().set("ledTag", 1);
    btnEqToggle.setTooltip("Attiva o bypassa il bilanciatore adattivo (EQ + Loudness/True Peak): in bypass il segnale e bit-identico.");
    btnEqToggle.onClick = [this]() { toggleEqEnabled(); };
    addAndMakeVisible(btnEqToggle);

    btnSubEq.getProperties().set("modPower", true);
    btnSubEq.getProperties().set("ledTag", 0);
    btnSubEq.setTooltip("Abilita/esclude l'equalizzatore spettrale adattivo a 8 bande quando il bilanciatore e attivo.");
    btnSubEq.onClick = [this]() { toggleEqSpectral(); };
    addAndMakeVisible(btnSubEq);

    btnSubDyn.getProperties().set("modPower", true);
    btnSubDyn.getProperties().set("ledTag", 2);
    btnSubDyn.setTooltip("Abilita/esclude il controllo adattivo Loudness (LUFS) e Limiter True-Peak a zero latenza.");
    btnSubDyn.onClick = [this]() { toggleEqDynamics(); };
    addAndMakeVisible(btnSubDyn);

    btnEqLock.setTooltip("Blocca la curva appresa finora per evitare ulteriori modifiche durante l'ascolto.");
    btnEqLock.onClick = [this]() { toggleEqLocked(); };
    addAndMakeVisible(btnEqLock);

    btnEqReset.setTooltip("Azzera la curva appresa dal bilanciatore adattivo e ricomincia l'analisi da zero.");
    btnEqReset.onClick = [this]()
    {
        processorRef.requestResetEqCurve();
        refreshDisplayNow();
    };
    addAndMakeVisible(btnEqReset);

    btnEqMaxRange.setTooltip("Cambia il limite massimo di correzione per banda (+/-6, +/-12 o +/-18 dB).");
    btnEqMaxRange.onClick = [this]() { cycleEqMaxRange(); };
    addAndMakeVisible(btnEqMaxRange);

    lblEqAmount.setFont(montserratSemiBold(9.5f, 0.12f));
    lblEqAmount.setColour(juce::Label::textColourId, TEXT_SECONDARY);
    lblEqAmount.setTooltip("Regola quanto applicare la curva correttiva calcolata (0% = nessuna correzione, 100% = piena).");
    addAndMakeVisible(lblEqAmount);

    sliderEqAmount.setSliderStyle(juce::Slider::LinearHorizontal);
    sliderEqAmount.setRange(0.0, 100.0, 1.0);
    sliderEqAmount.setTextValueSuffix(" %");
    sliderEqAmount.setTextBoxStyle(juce::Slider::TextBoxRight, false, 48, 20);
    sliderEqAmount.setColour(juce::Slider::textBoxTextColourId, TEXT_PRIMARY);
    sliderEqAmount.setColour(juce::Slider::textBoxBackgroundColourId, BG_BLACK);
    sliderEqAmount.setColour(juce::Slider::textBoxOutlineColourId, HAIRLINE_STRONG);
    sliderEqAmount.setTooltip("Intensita del bilanciamento adattivo dal 0% al 100%.");
    sliderEqAmount.setValue(cachedSettings.eqAmountPct, juce::dontSendNotification);
    sliderEqAmount.onValueChange = [this]()
    {
        auto s = processorRef.getSettingsCopy();
        s.eqAmountPct = sliderEqAmount.getValue();
        processorRef.updateSettings(s);
        refreshDisplayNow();
    };
    addAndMakeVisible(sliderEqAmount);

    addChildComponent(updateBadge);

    setResizable(true, true);
    setResizeLimits(1020, 760, 1800, 1240);
    setSize(cachedSettings.editorWidth, cachedSettings.editorHeight);

    refreshDisplayNow();
    startTimerHz(20);
}

OrageBalancerAudioProcessorEditor::~OrageBalancerAudioProcessorEditor()
{
    stopTimer();
    settingsOverlay.reset();
    setLookAndFeel(nullptr);
}

void OrageBalancerAudioProcessorEditor::timerCallback()
{
    if (copyFeedbackTicks > 0)
    {
        --copyFeedbackTicks;
        if (copyFeedbackTicks == 0)
            btnCopyReport.setButtonText("COPIA");
    }

    refreshDisplayNow();
}

void OrageBalancerAudioProcessorEditor::refreshDisplayNow()
{
    cachedSettings = processorRef.getSettingsCopy();
    if (!frozen)
        displayedSnapshot = processorRef.getSnapshotCopy();

    const int desiredId = static_cast<int>(cachedSettings.referenceCurve) + 1;
    if (comboReferenceCurve.getSelectedId() != desiredId)
    {
        updatingCurveBox = true;
        comboReferenceCurve.setSelectedId(desiredId, juce::dontSendNotification);
        updatingCurveBox = false;
    }

    btnLayerPre.setToggleState(cachedSettings.showSpectrumPre, juce::dontSendNotification);
    btnLayerPost.setToggleState(cachedSettings.showSpectrumPost, juce::dontSendNotification);
    btnLayerRef.setToggleState(cachedSettings.showSpectrumRef, juce::dontSendNotification);

    btnViewFine.setToggleState(cachedSettings.tonalView == TonalViewMode::Fine, juce::dontSendNotification);
    btnViewBroad.setToggleState(cachedSettings.tonalView == TonalViewMode::Broad, juce::dontSendNotification);

    btnModeMix.setToggleState(cachedSettings.mode == Mode::Mix, juce::dontSendNotification);
    btnModeMaster.setToggleState(cachedSettings.mode == Mode::Master, juce::dontSendNotification);
    btnWin3s.setToggleState(cachedSettings.window == IntegrationWindow::Sec3, juce::dontSendNotification);
    btnWin10s.setToggleState(cachedSettings.window == IntegrationWindow::Sec10, juce::dontSendNotification);
    btnWinReset.setToggleState(cachedSettings.window == IntegrationWindow::SinceReset, juce::dontSendNotification);

    btnFreeze.setToggleState(frozen, juce::dontSendNotification);
    btnFreeze.setButtonText(frozen ? "FERMO" : "FREEZE");

    btnEqToggle.setToggleState(cachedSettings.eqEnabled, juce::dontSendNotification);
    btnEqToggle.setButtonText(cachedSettings.eqEnabled ? "ATTIVO (ON)" : "BYPASS (OFF)");
    btnSubEq.setToggleState(cachedSettings.eqSpectralEnabled, juce::dontSendNotification);
    btnSubDyn.setToggleState(cachedSettings.eqDynamicsEnabled, juce::dontSendNotification);
    btnEqLock.setToggleState(cachedSettings.eqLocked, juce::dontSendNotification);
    btnEqLock.setButtonText(cachedSettings.eqLocked ? "BLOCCATA" : "BLOCCA");
    btnEqMaxRange.setButtonText(juce::String::fromUTF8("Max \xc2\xb1")
                                + juce::String(static_cast<int>(std::round(cachedSettings.eqMaxGainDb)))
                                + " dB");

    sliderEqAmount.getProperties().set("moduleActive", cachedSettings.eqEnabled);

    if (std::abs(sliderEqAmount.getValue() - cachedSettings.eqAmountPct) > 0.5 && !sliderEqAmount.isMouseButtonDown())
        sliderEqAmount.setValue(cachedSettings.eqAmountPct, juce::dontSendNotification);

    repaint();
}

void OrageBalancerAudioProcessorEditor::applyReferenceCurve(ReferenceCurve newCurve)
{
    auto s = processorRef.getSettingsCopy();
    s.applyReferenceCurve(newCurve);
    processorRef.updateSettings(s);
    refreshDisplayNow();
}

void OrageBalancerAudioProcessorEditor::applyTonalView(TonalViewMode newView)
{
    auto s = processorRef.getSettingsCopy();
    s.tonalView = newView;
    processorRef.updateSettings(s);
    refreshDisplayNow();
}

void OrageBalancerAudioProcessorEditor::toggleSpectrumPre()
{
    auto s = processorRef.getSettingsCopy();
    s.showSpectrumPre = !s.showSpectrumPre;
    processorRef.updateSettings(s);
    refreshDisplayNow();
}

void OrageBalancerAudioProcessorEditor::toggleSpectrumPost()
{
    auto s = processorRef.getSettingsCopy();
    s.showSpectrumPost = !s.showSpectrumPost;
    processorRef.updateSettings(s);
    refreshDisplayNow();
}

void OrageBalancerAudioProcessorEditor::toggleSpectrumRef()
{
    auto s = processorRef.getSettingsCopy();
    s.showSpectrumRef = !s.showSpectrumRef;
    processorRef.updateSettings(s);
    refreshDisplayNow();
}

void OrageBalancerAudioProcessorEditor::applyMode(Mode newMode)
{
    auto s = processorRef.getSettingsCopy();
    s.mode = newMode;
    processorRef.updateSettings(s);
    refreshDisplayNow();
}

void OrageBalancerAudioProcessorEditor::applyWindow(IntegrationWindow newWindow)
{
    auto s = processorRef.getSettingsCopy();
    s.window = newWindow;
    processorRef.updateSettings(s);
    refreshDisplayNow();
}

void OrageBalancerAudioProcessorEditor::toggleFreeze()
{
    frozen = !frozen;
    if (!frozen)
        displayedSnapshot = processorRef.getSnapshotCopy();
    refreshDisplayNow();
}

void OrageBalancerAudioProcessorEditor::toggleEqEnabled()
{
    auto s = processorRef.getSettingsCopy();
    s.eqEnabled = !s.eqEnabled;
    processorRef.updateSettings(s);
    refreshDisplayNow();
}

void OrageBalancerAudioProcessorEditor::toggleEqSpectral()
{
    auto s = processorRef.getSettingsCopy();
    s.eqSpectralEnabled = !s.eqSpectralEnabled;
    processorRef.updateSettings(s);
    refreshDisplayNow();
}

void OrageBalancerAudioProcessorEditor::toggleEqDynamics()
{
    auto s = processorRef.getSettingsCopy();
    s.eqDynamicsEnabled = !s.eqDynamicsEnabled;
    processorRef.updateSettings(s);
    refreshDisplayNow();
}

void OrageBalancerAudioProcessorEditor::toggleEqLocked()
{
    auto s = processorRef.getSettingsCopy();
    s.eqLocked = !s.eqLocked;
    processorRef.updateSettings(s);
    refreshDisplayNow();
}

void OrageBalancerAudioProcessorEditor::cycleEqMaxRange()
{
    auto s = processorRef.getSettingsCopy();
    if (s.eqMaxGainDb <= 7.0)
        s.eqMaxGainDb = 12.0;
    else if (s.eqMaxGainDb <= 14.0)
        s.eqMaxGainDb = 18.0;
    else
        s.eqMaxGainDb = 6.0;
    processorRef.updateSettings(s);
    refreshDisplayNow();
}

void OrageBalancerAudioProcessorEditor::copyReportToClipboard()
{
    const juce::String report = OrageBalancerAudioProcessor::formatReportText(displayedSnapshot, cachedSettings);
    juce::SystemClipboard::copyTextToClipboard(report);
    btnCopyReport.setButtonText("COPIATO");
    copyFeedbackTicks = 30;
}

void OrageBalancerAudioProcessorEditor::openSettings()
{
    if (settingsOverlay == nullptr)
    {
        settingsOverlay = std::make_unique<SettingsOverlay>(processorRef, orageLnf, [this]() { closeSettings(); });
        addAndMakeVisible(*settingsOverlay);
        settingsOverlay->setBounds(getLocalBounds());
    }
}

void OrageBalancerAudioProcessorEditor::closeSettings()
{
    settingsOverlay.reset();
    refreshDisplayNow();
}

void OrageBalancerAudioProcessorEditor::mouseDoubleClick(const juce::MouseEvent& event)
{
    if (integratedDoubleClickArea.contains(event.getPosition()))
    {
        processorRef.requestReset();
        frozen = false;
        refreshDisplayNow();
    }
}

void OrageBalancerAudioProcessorEditor::drawCardFrame(juce::Graphics& g,
                                                      juce::Rectangle<int> bounds,
                                                      const juce::String& title,
                                                      bool accentDash)
{
    auto rf = bounds.toFloat();
    g.setColour(BG_CARDSTOCK);
    g.fillRoundedRectangle(rf, 6.0f);
    drawCardstockGrain(g, bounds);

    g.setColour(HAIRLINE_STRONG.withAlpha(0.28f));
    g.drawRoundedRectangle(rf.reduced(0.5f), 6.0f, 1.0f);

    if (accentDash)
    {
        g.setColour(AMBER_ACCENT.withAlpha(0.65f));
        g.fillRect(rf.getX() + 14.0f, rf.getY(), 44.0f, 1.5f);
    }

    if (title.isNotEmpty())
    {
        g.setColour(TEXT_SECONDARY);
        g.setFont(montserratSemiBold(9.2f, 0.13f));
        g.drawText(title, bounds.getX() + 12, bounds.getY() + 5, bounds.getWidth() - 24, 16,
                   juce::Justification::centredLeft, true);

        g.setColour(HAIRLINE);
        g.drawHorizontalLine(bounds.getY() + 25, rf.getX() + 12.0f, rf.getRight() - 12.0f);
    }
}

void OrageBalancerAudioProcessorEditor::drawTrafficBadge(juce::Graphics& g,
                                                         juce::Rectangle<float> bounds,
                                                         const LightEvaluation& eval,
                                                         const juce::String& overrideText)
{
    const juce::Colour col = colourForLight(eval.light);
    g.setColour(BG_BLACK);
    g.fillRoundedRectangle(bounds, 4.0f);
    g.setColour(col.withAlpha(eval.light == TrafficLight::Inactive ? 0.35f : 0.72f));
    g.drawRoundedRectangle(bounds.reduced(0.5f), 4.0f, 1.0f);

    const float iconSize = std::min(7.5f, bounds.getHeight() - 7.0f);
    const juce::Rectangle<float> iconBox(bounds.getX() + 6.0f, bounds.getCentreY() - iconSize * 0.5f, iconSize, iconSize);
    g.setColour(col);

    if (eval.light == TrafficLight::Green)
    {
        g.fillEllipse(iconBox);
    }
    else if (eval.light == TrafficLight::Yellow)
    {
        juce::Path tri;
        tri.addTriangle(iconBox.getCentreX(), iconBox.getY(),
                        iconBox.getRight(), iconBox.getBottom(),
                        iconBox.getX(), iconBox.getBottom());
        g.fillPath(tri);
    }
    else if (eval.light == TrafficLight::Red)
    {
        g.fillRect(iconBox.reduced(0.5f));
    }
    else
    {
        g.drawEllipse(iconBox.reduced(0.5f), 1.3f);
    }

    const juce::String label = overrideText.isNotEmpty() ? overrideText : eval.statusLabel;
    g.setFont(montserratSemiBold(8.8f, 0.07f));
    g.setColour(eval.light == TrafficLight::Inactive ? TEXT_MUTED : TEXT_PRIMARY);
    auto textRect = bounds;
    textRect.removeFromLeft(iconBox.getRight() - bounds.getX() + 5.0f);
    g.drawText(label, textRect.reduced(2.0f, 0.0f), juce::Justification::centredLeft, true);
}

void OrageBalancerAudioProcessorEditor::drawBandRow(juce::Graphics& g,
                                                    juce::Rectangle<float> rowArea,
                                                    const juce::String& name,
                                                    double pct,
                                                    double barScaleMaxPct,
                                                    const LightEvaluation* evalOrNull,
                                                    bool hasTargetBracket,
                                                    double targetMinPct,
                                                    double targetMaxPct,
                                                    bool dropNoAirBadge)
{
    const float badgeW = 98.0f;
    const float gapW   = 6.0f;
    const float valW   = 46.0f;
    const float nameW  = 118.0f;

    auto nameRect  = rowArea.removeFromLeft(nameW);
    auto badgeRect = rowArea.removeFromRight(badgeW);
    rowArea.removeFromRight(gapW);
    auto valRect   = rowArea.removeFromRight(valW);
    auto barArea   = rowArea.reduced(4.0f, 5.0f);

    g.setColour(TEXT_PRIMARY);
    g.setFont(montserratSemiBold(9.5f, 0.04f));
    g.drawText(name, nameRect, juce::Justification::centredLeft, true);

    g.setColour(BG_BLACK);
    g.fillRoundedRectangle(barArea, 2.5f);
    g.setColour(HAIRLINE);
    g.drawRoundedRectangle(barArea, 2.5f, 0.7f);

    if (hasTargetBracket)
    {
        const float t0 = static_cast<float>(juce::jlimit(0.0, 1.0, targetMinPct / barScaleMaxPct));
        const float t1 = static_cast<float>(juce::jlimit(0.0, 1.0, targetMaxPct / barScaleMaxPct));
        auto targetRect = barArea;
        targetRect.setX(barArea.getX() + t0 * barArea.getWidth());
        targetRect.setWidth(std::max(2.0f, (t1 - t0) * barArea.getWidth()));
        g.setColour(LED_GREEN.withAlpha(0.16f));
        g.fillRoundedRectangle(targetRect, 2.0f);
        g.setColour(LED_GREEN.withAlpha(0.62f));
        g.drawVerticalLine(static_cast<int>(targetRect.getX()), barArea.getY() - 1.5f, barArea.getBottom() + 1.5f);
        if (targetMaxPct < barScaleMaxPct)
            g.drawVerticalLine(static_cast<int>(targetRect.getRight()), barArea.getY() - 1.5f, barArea.getBottom() + 1.5f);
    }

    const float frac = static_cast<float>(juce::jlimit(0.0, 1.0, pct / barScaleMaxPct));
    const juce::Colour barCol = (evalOrNull != nullptr) ? colourForLight(evalOrNull->light) : AMBER_ACCENT;
    if (frac > 0.002f)
    {
        auto fill = barArea.reduced(1.0f).withWidth(std::max(2.0f, frac * (barArea.getWidth() - 2.0f)));
        g.setColour(barCol.withAlpha(0.88f));
        g.fillRoundedRectangle(fill, 2.0f);
    }

    g.setColour(TEXT_PRIMARY);
    g.setFont(montserratSemiBold(10.2f, 0.03f));
    g.drawText(juce::String(pct, 1) + "%", valRect, juce::Justification::centredRight, false);

    if (evalOrNull != nullptr)
    {
        drawTrafficBadge(g, badgeRect.reduced(1.0f, 2.0f), *evalOrNull);
        if (dropNoAirBadge)
        {
            g.setColour(AMBER_ACCENT);
            g.setFont(montserratSemiBold(8.0f, 0.08f));
            g.drawText("DROP SENZA ARIA", barArea.translated(0.0f, -9.0f), juce::Justification::centredRight, false);
        }
    }
    else
    {
        g.setColour(TEXT_MUTED);
        g.setFont(montserratRegular(9.0f, 0.02f));
        g.drawText("Solo lettura", badgeRect.reduced(2.0f, 0.0f), juce::Justification::centred, false);
    }
}

void OrageBalancerAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(BG_BLACK);

    auto bounds = getLocalBounds();
    auto topBar = bounds.removeFromTop(kTopBarHeight);
    auto footer = bounds.removeFromBottom(kFooterHeight);

    paintTopBar(g, topBar);

    auto outer = bounds.reduced(14, 10);

    // 1. HERO: Full-Width Tonal Balance Control Panel
    auto tonalArea = outer.removeFromTop(kTonalPanelHeight);
    outer.removeFromTop(8);

    // 3. BOTTOM: Adaptive Balancer Panel
    auto eqArea = outer.removeFromBottom(kEqPanelHeight);
    outer.removeFromBottom(8);

    // 2. MIDDLE: Compact 2-Column Analyzer Row
    const int leftW = static_cast<int>(outer.getWidth() * 0.48f);
    auto leftCol  = outer.removeFromLeft(leftW);
    outer.removeFromLeft(10);
    auto rightCol = outer;

    paintTonalBalancePanel(g, tonalArea, displayedSnapshot, cachedSettings);
    paintLeftColumn(g, leftCol, displayedSnapshot, cachedSettings);
    paintRightColumn(g, rightCol, displayedSnapshot, cachedSettings);
    paintEqPanel(g, eqArea, displayedSnapshot, cachedSettings);
    paintFooterBar(g, footer, displayedSnapshot, cachedSettings);
}

void OrageBalancerAudioProcessorEditor::paintTopBar(juce::Graphics& g, juce::Rectangle<int> area)
{
    g.setColour(BG_BLACK);
    g.fillRect(area);
    g.setColour(HAIRLINE);
    g.drawHorizontalLine(area.getBottom() - 1, 0.0f, static_cast<float>(getWidth()));

    // Official Brand Wordmark (Fugaz One)
    g.setColour(TEXT_WHITE);
    g.setFont(getOrageLogoFont(23.0f));
    g.drawText("Orage", 14, 11, 70, 26, juce::Justification::centredLeft);

    g.setColour(AMBER_ACCENT);
    g.setFont(getOrageLogoFont(20.0f));
    g.drawText("BALANCER", 79, 13, 126, 24, juce::Justification::centredLeft);

    g.setColour(TEXT_MUTED);
    g.setFont(montserratSemiBold(8.2f, 0.13f));
    g.drawText("TONAL BALANCE & MASTERING", 14, 36, 196, 12, juce::Justification::centredLeft);

    // Hairline separators between header groups
    g.setColour(HAIRLINE);
    g.drawVerticalLine(comboReferenceCurve.getRight() + 7, 14.0f, static_cast<float>(area.getBottom() - 14));
    g.drawVerticalLine(btnModeMaster.getRight() + 6, 14.0f, static_cast<float>(area.getBottom() - 14));

    // Elapsed timer in remaining center space (only if room permits)
    const int timeX = btnWinReset.getRight() + 8;
    const int timeW = std::max(0, btnFreeze.getX() - 8 - timeX);
    if (timeW >= 68)
    {
        auto timeArea = juce::Rectangle<int>(timeX, area.getY() + 8, timeW, area.getHeight() - 16);
        g.setColour(TEXT_MUTED);
        g.setFont(montserratSemiBold(8.2f, 0.14f));
        g.drawText("TRASCORSO", timeArea.removeFromTop(13), juce::Justification::centred, true);
        g.setColour(frozen ? AMBER_ACCENT : TEXT_PRIMARY);
        g.setFont(montserratSemiBold(13.5f, 0.06f));
        g.drawText(formatDuration(displayedSnapshot.elapsedSeconds), timeArea, juce::Justification::centred, true);
    }
}

//==============================================================================
// HERO PANEL: Tonal Balance Control OLED (Fine Corridor + Broad 4-Band)
//==============================================================================
void OrageBalancerAudioProcessorEditor::paintTonalBalancePanel(juce::Graphics& g,
                                                               juce::Rectangle<int> area,
                                                               const AnalysisSnapshot& snap,
                                                               const TargetSettings& cfg)
{
    const auto& prof = getReferenceCurveProfile(cfg.referenceCurve);
    const juce::String headerTitle = "BILANCIAMENTO TONALE  |  CURVA: " + juce::String(prof.name).toUpperCase();
    drawCardFrame(g, area, "", true);

    // Custom header strip inside panel (leaves room on right for PRE/POST/REF + FINE/BROAD)
    auto hdr = area.reduced(12, 0).removeFromTop(28);
    g.setColour(TEXT_PRIMARY);
    g.setFont(montserratSemiBold(9.5f, 0.13f));
    g.drawText(headerTitle, hdr.removeFromLeft(315), juce::Justification::centredLeft, true);

    g.setColour(TEXT_MUTED);
    g.setFont(montserratRegular(9.8f, 0.01f));
    g.drawText(prof.shortDesc, hdr.withTrimmedRight(448), juce::Justification::centredLeft, true);

    // Subtle hairline between PRE/POST/REF toggles and FINE/BROAD tabs
    g.setColour(HAIRLINE);
    g.drawVerticalLine(btnLayerRef.getRight() + 7, static_cast<float>(area.getY() + 6), static_cast<float>(area.getY() + 24));

    g.setColour(HAIRLINE);
    g.drawHorizontalLine(area.getY() + 28, static_cast<float>(area.getX() + 12), static_cast<float>(area.getRight() - 12));

    // Recessed pure studio black OLED container
    auto oledWrap = area.withTrimmedTop(34).reduced(12, 8).toFloat();
    g.setColour(BG_BLACK);
    g.fillRoundedRectangle(oledWrap, 5.0f);
    g.setColour(HAIRLINE_STRONG.withAlpha(0.32f));
    g.drawRoundedRectangle(oledWrap.reduced(0.5f), 5.0f, 1.0f);

    // Legend & Match Score strip inside top of OLED
    auto legendRow = oledWrap.reduced(12.0f, 6.0f).removeFromTop(16.0f);
    {
        float cx = legendRow.getX();
        g.setFont(montserratSemiBold(8.8f, 0.10f));

        auto drawSwatch = [&](juce::Colour col, bool filledBox, bool enabled, const juce::String& lbl, float w)
        {
            const float alpha = enabled ? 1.0f : 0.28f;
            if (filledBox)
            {
                g.setColour(col.withAlpha(0.28f * alpha));
                g.fillRect(cx, legendRow.getCentreY() - 4.0f, 11.0f, 8.0f);
                g.setColour(col.withAlpha(0.85f * alpha));
                g.drawRect(cx, legendRow.getCentreY() - 4.0f, 11.0f, 8.0f, 1.0f);
            }
            else
            {
                g.setColour(col.withAlpha(alpha));
                g.fillRect(cx, legendRow.getCentreY() - 1.2f, 11.0f, 2.4f);
            }
            g.setColour((enabled ? TEXT_SECONDARY : TEXT_MUTED).withAlpha(enabled ? 1.0f : 0.45f));
            g.drawText(lbl, juce::Rectangle<float>(cx + 15.0f, legendRow.getY(), w, legendRow.getHeight()),
                       juce::Justification::centredLeft, false);
            cx += w + 22.0f;
        };

        drawSwatch(LED_BLUE,     false, cfg.showSpectrumPre,  "PRE (ORIGINALE)", 114.0f);
        drawSwatch(TEXT_WHITE,   false, cfg.showSpectrumPost, "POST (IN TARGET)", 118.0f);
        drawSwatch(AMBER_ACCENT, false, cfg.showSpectrumPost, "POST (FUORI)",     94.0f);
        drawSwatch(LED_GREEN,    true,  cfg.showSpectrumRef,  "REF (CORRIDOIO)",  114.0f);

        // Right-aligned live alignment match score
        const juce::String scoreTxt = snap.tonalSpectrumValid
            ? ("ALLINEAMENTO TARGET:  " + juce::String(static_cast<int>(std::round(snap.tonalMatchPct))) + "%")
            : "IN ATTESA SEGNALE MASTER";
        const juce::Colour scoreCol = !snap.tonalSpectrumValid
            ? TEXT_MUTED
            : (snap.tonalMatchPct >= 75.0f ? LED_GREEN : (snap.tonalMatchPct >= 45.0f ? AMBER_ACCENT : LED_RED));
        g.setColour(scoreCol);
        g.setFont(montserratSemiBold(9.5f, 0.10f));
        g.drawText(scoreTxt, legendRow.withTrimmedLeft(cx), juce::Justification::centredRight, false);
    }

    auto innerOled = oledWrap.reduced(10.0f, 8.0f);
    innerOled.removeFromTop(20.0f);

    if (cfg.tonalView == TonalViewMode::Fine)
    {
        auto dbAxis   = innerOled.removeFromLeft(30.0f);
        auto freqAxis = innerOled.removeFromBottom(16.0f);
        paintTonalFineView(g, innerOled, dbAxis, freqAxis, snap, cfg);
    }
    else
    {
        paintTonalBroadView(g, innerOled, snap, cfg);
    }
}

void OrageBalancerAudioProcessorEditor::paintTonalFineView(juce::Graphics& g,
                                                           juce::Rectangle<float> plot,
                                                           juce::Rectangle<float> dbAxis,
                                                           juce::Rectangle<float> freqAxis,
                                                           const AnalysisSnapshot& snap,
                                                           const TargetSettings& cfg)
{
    constexpr float minDb = -18.0f;
    constexpr float maxDb =  14.0f;
    const double logMin = std::log10(20.0);
    const double logMax = std::log10(20000.0);

    auto dbToY = [&](float db) -> float
    {
        const float norm = juce::jlimit(0.0f, 1.0f, (db - minDb) / (maxDb - minDb));
        return plot.getBottom() - norm * plot.getHeight();
    };

    auto freqToX = [&](double f) -> float
    {
        const double norm = juce::jlimit(0.0, 1.0, (std::log10(f) - logMin) / (logMax - logMin));
        return plot.getX() + static_cast<float>(norm) * plot.getWidth();
    };

    // Horizontal dB grid
    g.setFont(montserratRegular(9.0f, 0.02f));
    for (float db : { -12.0f, -6.0f, 0.0f, 6.0f, 12.0f })
    {
        const float y = dbToY(db);
        g.setColour(db == 0.0f ? HAIRLINE_STRONG.withAlpha(0.45f) : HAIRLINE.withAlpha(0.55f));
        g.drawHorizontalLine(static_cast<int>(y), plot.getX(), plot.getRight());
        g.setColour(TEXT_MUTED);
        g.drawText((db > 0.0f ? "+" : "") + juce::String(static_cast<int>(db)),
                   juce::Rectangle<float>(dbAxis.getX(), y - 6.0f, dbAxis.getWidth() - 4.0f, 12.0f),
                   juce::Justification::centredRight, false);
    }

    // Vertical logarithmic frequency grid
    const struct { double hz; const char* lbl; } freqMarks[] = {
        { 30.0, "30" }, { 60.0, "60" }, { 125.0, "125" }, { 250.0, "250" }, { 500.0, "500" },
        { 1000.0, "1k" }, { 2000.0, "2k" }, { 4000.0, "4k" }, { 8000.0, "8k" }, { 16000.0, "16k" }
    };
    for (const auto& fm : freqMarks)
    {
        const float x = freqToX(fm.hz);
        g.setColour(HAIRLINE.withAlpha(0.55f));
        g.drawVerticalLine(static_cast<int>(x), plot.getY(), plot.getBottom());
        g.setColour(TEXT_MUTED);
        g.drawText(fm.lbl,
                   juce::Rectangle<float>(x - 18.0f, freqAxis.getY() + 2.0f, 36.0f, 13.0f),
                   juce::Justification::centred, false);
    }

    // Subtle macro-band dividers (250 Hz, 2 kHz, 8 kHz) and region labels
    const struct { double fLo; double fHi; const char* lbl; } regions[] = {
        { 20.0, 250.0, "LOW" }, { 250.0, 2000.0, "LOW-MID" }, { 2000.0, 8000.0, "HIGH-MID" }, { 8000.0, 20000.0, "HIGH" }
    };
    g.setFont(montserratSemiBold(8.5f, 0.14f));
    for (const auto& rg : regions)
    {
        const float x0 = freqToX(rg.fLo);
        const float x1 = freqToX(rg.fHi);
        g.setColour(TEXT_MUTED.withAlpha(0.45f));
        g.drawText(rg.lbl, juce::Rectangle<float>(x0, plot.getBottom() - 15.0f, x1 - x0, 12.0f),
                   juce::Justification::centred, false);
    }

    // 1. Target Reference Corridor Envelope (Green - toggled by REF)
    if (cfg.showSpectrumRef)
    {
        juce::Path corridorFill;
        juce::Path upperPath;
        juce::Path lowerPath;
        juce::Path centerPath;

        for (int i = 0; i < AnalysisSnapshot::kEqCurvePoints; ++i)
        {
            const float frac = static_cast<float>(i) / static_cast<float>(AnalysisSnapshot::kEqCurvePoints - 1);
            const float x    = plot.getX() + frac * plot.getWidth();
            const float yHi  = dbToY(snap.targetMaxDb[static_cast<size_t>(i)]);
            const float yLo  = dbToY(snap.targetMinDb[static_cast<size_t>(i)]);
            const float yCtr = dbToY(snap.targetCenterDb[static_cast<size_t>(i)]);

            if (i == 0)
            {
                corridorFill.startNewSubPath(x, yHi);
                upperPath.startNewSubPath(x, yHi);
                lowerPath.startNewSubPath(x, yLo);
                centerPath.startNewSubPath(x, yCtr);
            }
            else
            {
                corridorFill.lineTo(x, yHi);
                upperPath.lineTo(x, yHi);
                lowerPath.lineTo(x, yLo);
                centerPath.lineTo(x, yCtr);
            }
        }
        for (int i = AnalysisSnapshot::kEqCurvePoints - 1; i >= 0; --i)
        {
            const float frac = static_cast<float>(i) / static_cast<float>(AnalysisSnapshot::kEqCurvePoints - 1);
            const float x    = plot.getX() + frac * plot.getWidth();
            const float yLo  = dbToY(snap.targetMinDb[static_cast<size_t>(i)]);
            corridorFill.lineTo(x, yLo);
        }
        corridorFill.closeSubPath();

        g.setColour(LED_GREEN.withAlpha(0.13f));
        g.fillPath(corridorFill);

        g.setColour(LED_GREEN.withAlpha(0.55f));
        g.strokePath(upperPath, juce::PathStrokeType(1.25f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.strokePath(lowerPath, juce::PathStrokeType(1.25f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour(LED_GREEN.withAlpha(0.24f));
        g.strokePath(centerPath, juce::PathStrokeType(0.95f));
    }

    if (!snap.tonalSpectrumValid)
    {
        g.setColour(TEXT_MUTED);
        g.setFont(montserratRegular(11.0f, 0.02f));
        g.drawText("Avvia la riproduzione del master per visualizzare lo spettro misurato dentro il corridoio target",
                   plot, juce::Justification::centred, false);
        return;
    }

    // 2. PRE-Correction Original Master Spectrum (Functional Blue - toggled by PRE)
    if (cfg.showSpectrumPre)
    {
        juce::Path prePath;
        juce::Path preFill;
        for (int i = 0; i < AnalysisSnapshot::kEqCurvePoints; ++i)
        {
            const float frac = static_cast<float>(i) / static_cast<float>(AnalysisSnapshot::kEqCurvePoints - 1);
            const float x    = plot.getX() + frac * plot.getWidth();
            const float y    = dbToY(snap.measuredPreDb[static_cast<size_t>(i)]);
            if (i == 0)
            {
                prePath.startNewSubPath(x, y);
                preFill.startNewSubPath(x, plot.getBottom());
                preFill.lineTo(x, y);
            }
            else
            {
                prePath.lineTo(x, y);
                preFill.lineTo(x, y);
            }
        }
        preFill.lineTo(plot.getRight(), plot.getBottom());
        preFill.closeSubPath();

        juce::ColourGradient preGrad(LED_BLUE.withAlpha(0.16f), plot.getX(), plot.getY(),
                                     LED_BLUE.withAlpha(0.01f), plot.getX(), plot.getBottom(), false);
        g.setGradientFill(preGrad);
        g.fillPath(preFill);

        g.setColour(LED_BLUE.withAlpha(0.90f));
        g.strokePath(prePath, juce::PathStrokeType(1.75f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // 3. POST-Correction Measured Master Spectrum (White in target / Warm Amber out of target - toggled by POST)
    if (cfg.showSpectrumPost)
    {
        juce::Path fillPath;
        for (int i = 0; i < AnalysisSnapshot::kEqCurvePoints; ++i)
        {
            const float frac = static_cast<float>(i) / static_cast<float>(AnalysisSnapshot::kEqCurvePoints - 1);
            const float x    = plot.getX() + frac * plot.getWidth();
            const float y    = dbToY(snap.measuredPostDb[static_cast<size_t>(i)]);
            if (i == 0)
            {
                fillPath.startNewSubPath(x, plot.getBottom());
                fillPath.lineTo(x, y);
            }
            else
            {
                fillPath.lineTo(x, y);
            }
        }
        fillPath.lineTo(plot.getRight(), plot.getBottom());
        fillPath.closeSubPath();

        juce::ColourGradient specGrad(TEXT_WHITE.withAlpha(0.10f), plot.getX(), plot.getY(),
                                      TEXT_WHITE.withAlpha(0.01f), plot.getX(), plot.getBottom(), false);
        g.setGradientFill(specGrad);
        g.fillPath(fillPath);

        for (int i = 0; i < AnalysisSnapshot::kEqCurvePoints - 1; ++i)
        {
            const float frac0 = static_cast<float>(i) / static_cast<float>(AnalysisSnapshot::kEqCurvePoints - 1);
            const float frac1 = static_cast<float>(i + 1) / static_cast<float>(AnalysisSnapshot::kEqCurvePoints - 1);
            const float x0 = plot.getX() + frac0 * plot.getWidth();
            const float x1 = plot.getX() + frac1 * plot.getWidth();
            const float v0 = snap.measuredPostDb[static_cast<size_t>(i)];
            const float v1 = snap.measuredPostDb[static_cast<size_t>(i + 1)];
            const float y0 = dbToY(v0);
            const float y1 = dbToY(v1);

            const float midVal = 0.5f * (v0 + v1);
            const float loLim  = 0.5f * (snap.targetMinDb[static_cast<size_t>(i)] + snap.targetMinDb[static_cast<size_t>(i + 1)]);
            const float hiLim  = 0.5f * (snap.targetMaxDb[static_cast<size_t>(i)] + snap.targetMaxDb[static_cast<size_t>(i + 1)]);
            const bool inside  = (midVal >= loLim && midVal <= hiLim);

            const juce::Colour segCol = cfg.showSpectrumRef
                ? (inside ? TEXT_WHITE : AMBER_ACCENT)
                : AMBER_ACCENT;
            g.setColour(segCol);
            g.drawLine(x0, y0, x1, y1, inside ? 2.0f : 2.3f);
        }
    }
}

void OrageBalancerAudioProcessorEditor::paintTonalBroadView(juce::Graphics& g,
                                                            juce::Rectangle<float> plot,
                                                            const AnalysisSnapshot& snap,
                                                            const TargetSettings& cfg)
{
    constexpr float minDb = -16.0f;
    constexpr float maxDb =  14.0f;

    const char* bandNames[4]  = { "LOW", "LOW-MID", "HIGH-MID", "HIGH" };
    const char* bandRanges[4] = { "20 - 250 Hz", "250 Hz - 2 kHz", "2 - 8 kHz", "8 - 20 kHz" };

    const float colW = plot.getWidth() / 4.0f;

    for (int b = 0; b < AnalysisSnapshot::kBroadBands; ++b)
    {
        auto col = juce::Rectangle<float>(plot.getX() + static_cast<float>(b) * colW,
                                          plot.getY(), colW, plot.getHeight()).reduced(14.0f, 4.0f);
        if (b > 0)
        {
            g.setColour(HAIRLINE);
            g.drawVerticalLine(static_cast<int>(plot.getX() + static_cast<float>(b) * colW),
                               plot.getY() + 4.0f, plot.getBottom() - 4.0f);
        }

        auto bottomLbl = col.removeFromBottom(30.0f);
        auto topStatus = col.removeFromTop(18.0f);
        auto meterArea = col.reduced(16.0f, 4.0f);

        auto dbToY = [&](float db) -> float
        {
            const float norm = juce::jlimit(0.0f, 1.0f, (db - minDb) / (maxDb - minDb));
            return meterArea.getBottom() - norm * meterArea.getHeight();
        };

        g.setColour(juce::Colour(0xFF0D0D10));
        g.fillRoundedRectangle(meterArea, 4.0f);
        g.setColour(HAIRLINE);
        g.drawRoundedRectangle(meterArea, 4.0f, 0.8f);

        // Target Bracket Window (Green - toggled by REF)
        const float tMin = snap.broadTargetMinDb[static_cast<size_t>(b)];
        const float tMax = snap.broadTargetMaxDb[static_cast<size_t>(b)];
        if (cfg.showSpectrumRef)
        {
            const float yTop = dbToY(tMax);
            const float yBot = dbToY(tMin);
            auto bracketRect = juce::Rectangle<float>(meterArea.getX() + 4.0f, yTop,
                                                      meterArea.getWidth() - 8.0f, std::max(6.0f, yBot - yTop));
            g.setColour(LED_GREEN.withAlpha(0.15f));
            g.fillRoundedRectangle(bracketRect, 3.0f);
            g.setColour(LED_GREEN.withAlpha(0.75f));
            g.fillRect(bracketRect.getX(), yTop, bracketRect.getWidth(), 2.0f);
            g.fillRect(bracketRect.getX(), yBot - 2.0f, bracketRect.getWidth(), 2.0f);
        }

        if (snap.tonalSpectrumValid)
        {
            const float vPost = snap.broadMeasuredPostDb[static_cast<size_t>(b)];
            const float vPre  = snap.broadMeasuredPreDb[static_cast<size_t>(b)];
            const bool inside = (vPost >= tMin && vPost <= tMax);

            // PRE-Correction Crest Bar (Functional Blue - toggled by PRE)
            if (cfg.showSpectrumPre)
            {
                const float yPre = dbToY(vPre);
                g.setColour(LED_BLUE.withAlpha(0.28f));
                g.fillRoundedRectangle(meterArea.getX() + 8.0f, yPre - 4.5f, meterArea.getWidth() - 16.0f, 9.0f, 2.5f);
                g.setColour(LED_BLUE);
                g.fillRoundedRectangle(meterArea.getX() + 10.0f, yPre - 1.5f, meterArea.getWidth() - 20.0f, 3.0f, 1.5f);
            }

            // POST-Correction Crest Bar (White / Amber - toggled by POST)
            if (cfg.showSpectrumPost)
            {
                const float yVal = dbToY(vPost);
                const juce::Colour barCol = cfg.showSpectrumRef ? (inside ? TEXT_WHITE : AMBER_ACCENT) : AMBER_ACCENT;
                g.setColour(barCol.withAlpha(0.25f));
                g.fillRoundedRectangle(meterArea.getX() + 8.0f, yVal - 6.0f, meterArea.getWidth() - 16.0f, 12.0f, 3.0f);
                g.setColour(barCol);
                g.fillRoundedRectangle(meterArea.getX() + 10.0f, yVal - 2.5f, meterArea.getWidth() - 20.0f, 5.0f, 2.0f);
            }

            // Status / Delta readout at top
            const float refVal = cfg.showSpectrumPost ? vPost : vPre;
            const bool refInside = (refVal >= tMin && refVal <= tMax);
            juce::String statusStr = "IN TARGET";
            if (!refInside)
            {
                const float delta = (refVal > tMax) ? (refVal - tMax) : (refVal - tMin);
                statusStr = juce::String(delta > 0.0f ? "+" : "") + juce::String(delta, 1) + " dB";
            }
            g.setColour(refInside ? LED_GREEN : AMBER_ACCENT);
            g.setFont(montserratSemiBold(9.5f, 0.08f));
            g.drawText(statusStr, topStatus, juce::Justification::centred, false);
        }
        else
        {
            g.setColour(TEXT_MUTED);
            g.setFont(montserratSemiBold(9.0f, 0.08f));
            g.drawText("--", topStatus, juce::Justification::centred, false);
        }

        g.setColour(TEXT_PRIMARY);
        g.setFont(montserratSemiBold(10.5f, 0.12f));
        g.drawText(bandNames[b], bottomLbl.removeFromTop(15.0f), juce::Justification::centred, false);
        g.setColour(TEXT_MUTED);
        g.setFont(montserratRegular(9.0f, 0.02f));
        g.drawText(bandRanges[b], bottomLbl, juce::Justification::centred, false);
    }
}

//==============================================================================
// MIDDLE LEFT COLUMN: Loudness + Peaks + Compact 60s History
//==============================================================================
void OrageBalancerAudioProcessorEditor::paintLeftColumn(juce::Graphics& g,
                                                        juce::Rectangle<int> area,
                                                        const AnalysisSnapshot& snap,
                                                        const TargetSettings& cfg)
{
    drawCardFrame(g, area, "LOUDNESS, PICCHI & STORICO 60s  |  ITU-R BS.1770", true);
    auto inner = area.withTrimmedTop(27).reduced(12, 6);

    const int loudH = static_cast<int>(inner.getHeight() * 0.45f);
    const int peakH = static_cast<int>(inner.getHeight() * 0.30f);

    auto loudRow = inner.removeFromTop(loudH);
    g.setColour(HAIRLINE);
    g.drawHorizontalLine(inner.getY(), static_cast<float>(inner.getX()), static_cast<float>(inner.getRight()));
    inner.removeFromTop(5);

    auto peakRow = inner.removeFromTop(peakH);
    g.setColour(HAIRLINE);
    g.drawHorizontalLine(inner.getY(), static_cast<float>(inner.getX()), static_cast<float>(inner.getRight()));
    inner.removeFromTop(5);

    auto histRow = inner;

    // --- 1. LOUDNESS ---
    auto topMeters = loudRow.removeFromTop(static_cast<int>(loudRow.getHeight() * 0.66f));
    auto intBox = topMeters.removeFromLeft(static_cast<int>(topMeters.getWidth() * 0.48f));
    integratedDoubleClickArea = intBox;

    const auto intEval = cfg.evaluateIntegratedLufs(snap.integratedLufs, snap.activeAudioSeconds);
    g.setColour(colourForLight(intEval.light).withAlpha(0.80f));
    g.fillRect(static_cast<float>(intBox.getX()), static_cast<float>(intBox.getY() + 2),
               2.5f, static_cast<float>(intBox.getHeight() - 4));

    auto intPad = intBox.withTrimmedLeft(9).withTrimmedRight(6);
    g.setColour(TEXT_SECONDARY);
    g.setFont(montserratSemiBold(8.8f, 0.09f));
    g.drawText("INTEGRATO (2x clic = reset)", intPad.removeFromTop(12), juce::Justification::centredLeft, true);

    auto badgeRow = intPad.removeFromBottom(20);
    drawTrafficBadge(g, badgeRow.removeFromLeft(96).toFloat(), intEval);
    if (intEval.reason.isNotEmpty())
    {
        g.setColour(colourForLight(intEval.light));
        g.setFont(montserratSemiBold(8.8f, 0.02f));
        g.drawText(intEval.reason, badgeRow.withTrimmedLeft(5), juce::Justification::centredLeft, true);
    }

    g.setColour(colourForLight(intEval.light).interpolatedWith(TEXT_WHITE, 0.62f));
    g.setFont(montserratSemiBold(24.0f, 0.02f));
    g.drawText(formatDbValue(snap.integratedLufs, 1), intPad, juce::Justification::centredLeft, false);
    g.setColour(TEXT_MUTED);
    g.setFont(montserratSemiBold(8.5f, 0.08f));
    g.drawText("LUFS", intPad.removeFromBottom(12), juce::Justification::centredRight, false);

    g.setColour(HAIRLINE);
    g.drawVerticalLine(topMeters.getX(), static_cast<float>(topMeters.getY() + 2), static_cast<float>(topMeters.getBottom() - 2));
    topMeters.removeFromLeft(8);

    const int halfW = topMeters.getWidth() / 2;
    auto momBox = topMeters.removeFromLeft(halfW);
    g.setColour(HAIRLINE);
    g.drawVerticalLine(topMeters.getX(), static_cast<float>(topMeters.getY() + 2), static_cast<float>(topMeters.getBottom() - 2));
    auto stBox = topMeters.withTrimmedLeft(8);

    auto drawSmallLufs = [&](juce::Rectangle<int> box, const juce::String& title, double val)
    {
        auto pad = box.reduced(2, 1);
        g.setColour(TEXT_SECONDARY);
        g.setFont(montserratSemiBold(8.5f, 0.09f));
        g.drawText(title, pad.removeFromTop(12), juce::Justification::centredLeft, true);
        g.setColour(TEXT_PRIMARY);
        g.setFont(montserratSemiBold(18.0f, 0.02f));
        g.drawText(formatDbValue(val, 1), pad, juce::Justification::centredLeft, true);
        g.setColour(TEXT_MUTED);
        g.setFont(montserratSemiBold(8.5f, 0.08f));
        g.drawText("LUFS", pad.removeFromBottom(12), juce::Justification::centredRight, false);
    };

    drawSmallLufs(momBox.withTrimmedRight(4), "MOMENT. (400ms)", snap.momentaryLufs);
    drawSmallLufs(stBox,                      "BREVE (3 s)",     snap.shortTermLufs);

    loudRow.removeFromTop(4);
    auto secRow = loudRow;
    const int thirdW = secRow.getWidth() / 3;
    auto drawStat = [&](juce::Rectangle<int> b, bool leftDiv, const juce::String& label, const juce::String& value)
    {
        if (leftDiv)
        {
            g.setColour(HAIRLINE);
            g.drawVerticalLine(b.getX(), static_cast<float>(b.getY() + 2), static_cast<float>(b.getBottom() - 2));
            b = b.withTrimmedLeft(8);
        }
        g.setColour(TEXT_MUTED);
        g.setFont(montserratSemiBold(8.2f, 0.09f));
        g.drawText(label, b.removeFromTop(11), juce::Justification::centredLeft, true);
        g.setColour(TEXT_PRIMARY);
        g.setFont(montserratSemiBold(11.5f, 0.03f));
        g.drawText(value, b, juce::Justification::centredLeft, true);
    };

    drawStat(secRow.removeFromLeft(thirdW), false, "LRA (ESCURSIONE)", juce::String(snap.lraLu, 1) + " LU");
    drawStat(secRow.removeFromLeft(thirdW), true,  "PSR / CRESTA",     snap.psrValid ? (juce::String(snap.psrDb, 1) + " dB") : "--");
    const juce::String minMaxStr = (std::isfinite(snap.shortTermMin) && std::isfinite(snap.shortTermMax))
                                       ? (juce::String(snap.shortTermMin, 1) + " / " + juce::String(snap.shortTermMax, 1))
                                       : "-- / --";
    drawStat(secRow, true, "ST MIN / MAX", minMaxStr);

    // --- 2. PICCHI ---
    const int pHalf = peakRow.getHeight() / 2;
    auto tpRow = peakRow.removeFromTop(pHalf);
    auto spRow = peakRow;

    const auto tpEval = cfg.evaluateTruePeakMax(snap.truePeakMaxDb, snap.overLatched);
    const auto spEval = cfg.evaluateMixSamplePeakMax(snap.samplePeakMaxDb);

    auto drawPeakRow = [&](juce::Rectangle<int> r, const juce::String& label, double maxDb, double instDb,
                           const juce::String& unit, const LightEvaluation& eval, bool showOverLatch)
    {
        auto pad = r.toFloat().reduced(0.0f, 2.0f);
        auto rightBadge = pad.removeFromRight(108.0f);
        drawTrafficBadge(g, rightBadge.reduced(0.0f, 3.0f), eval, showOverLatch ? "OVER > -0.5" : "");

        auto leftText = pad.removeFromLeft(152.0f);
        g.setColour(TEXT_SECONDARY);
        g.setFont(montserratSemiBold(8.5f, 0.09f));
        g.drawText(label, leftText.removeFromTop(11.0f), juce::Justification::centredLeft, true);
        g.setColour(colourForLight(eval.light).interpolatedWith(TEXT_WHITE, 0.58f));
        g.setFont(montserratSemiBold(13.0f, 0.03f));
        g.drawText(formatDbValue(maxDb, 2) + " " + unit, leftText, juce::Justification::centredLeft, true);

        auto meterBar = pad.reduced(6.0f, 7.0f);
        g.setColour(BG_BLACK);
        g.fillRoundedRectangle(meterBar, 2.5f);
        g.setColour(HAIRLINE);
        g.drawRoundedRectangle(meterBar, 2.5f, 0.7f);

        if (std::isfinite(instDb))
        {
            const float norm = static_cast<float>(juce::jlimit(0.0, 1.0, (instDb + 36.0) / 39.0));
            if (norm > 0.005f)
            {
                g.setColour(colourForLight(eval.light));
                g.fillRoundedRectangle(meterBar.reduced(1.0f).withWidth(std::max(2.0f, norm * (meterBar.getWidth() - 2.0f))), 2.0f);
            }
        }
    };

    drawPeakRow(tpRow, "TRUE PEAK MAX (4x)", snap.truePeakMaxDb, snap.truePeakInstDb, "dBTP", tpEval, snap.overLatched);
    drawPeakRow(spRow, "SAMPLE PEAK MAX",    snap.samplePeakMaxDb, snap.samplePeakInstDb, "dBFS", spEval, false);

    // --- 3. COMPACT 60s HISTORY SPARKLINE ---
    paintHistoryGraph(g, histRow.toFloat(), snap, cfg);
}

void OrageBalancerAudioProcessorEditor::paintHistoryGraph(juce::Graphics& g,
                                                          juce::Rectangle<float> area,
                                                          const AnalysisSnapshot& snap,
                                                          const TargetSettings& cfg)
{
    const float axisW = 28.0f;
    auto axisArea = area.removeFromLeft(axisW);
    auto plot     = area;

    g.setColour(BG_BLACK);
    g.fillRoundedRectangle(plot, 4.0f);
    g.setColour(HAIRLINE);
    g.drawRoundedRectangle(plot.reduced(0.5f), 4.0f, 0.9f);

    constexpr float minDb = -36.0f;
    constexpr float maxDb = 0.0f;

    auto dbToY = [&](float db) -> float
    {
        const float norm = juce::jlimit(0.0f, 1.0f, (db - minDb) / (maxDb - minDb));
        return plot.getBottom() - norm * plot.getHeight();
    };

    if (cfg.mode == Mode::Master)
    {
        const float yTop = dbToY(static_cast<float>(cfg.lufsGreenMax));
        const float yBot = dbToY(static_cast<float>(cfg.lufsGreenMin));
        g.setColour(LED_GREEN.withAlpha(0.15f));
        g.fillRect(plot.getX() + 1.0f, yTop, plot.getWidth() - 2.0f, std::max(2.0f, yBot - yTop));
    }

    g.setFont(montserratRegular(8.2f, 0.02f));
    for (float db : { -12.0f, -24.0f })
    {
        const float y = dbToY(db);
        g.setColour(HAIRLINE.withAlpha(0.55f));
        g.drawHorizontalLine(static_cast<int>(y), plot.getX() + 1.0f, plot.getRight() - 1.0f);
        g.setColour(TEXT_MUTED);
        g.drawText(juce::String(static_cast<int>(db)),
                   juce::Rectangle<float>(axisArea.getX(), y - 5.0f, axisArea.getWidth() - 4.0f, 10.0f),
                   juce::Justification::centredRight, false);
    }

    juce::Path path;
    bool pathOpen = false;
    const float stepX = plot.getWidth() / static_cast<float>(AnalysisSnapshot::kHistoryPoints - 1);

    for (int i = 0; i < AnalysisSnapshot::kHistoryPoints; ++i)
    {
        const float v = snap.shortTermHistory[static_cast<size_t>(i)];
        if (!std::isfinite(v) || v < -65.0f)
        {
            pathOpen = false;
            continue;
        }
        const float x = plot.getX() + static_cast<float>(i) * stepX;
        const float y = dbToY(v);
        if (!pathOpen)
        {
            path.startNewSubPath(x, y);
            pathOpen = true;
        }
        else
        {
            path.lineTo(x, y);
        }
    }

    g.setColour(AMBER_ACCENT);
    g.strokePath(path, juce::PathStrokeType(1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//==============================================================================
// MIDDLE RIGHT COLUMN: Bands + Stereo + Section State
//==============================================================================
void OrageBalancerAudioProcessorEditor::paintRightColumn(juce::Graphics& g,
                                                         juce::Rectangle<int> area,
                                                         const AnalysisSnapshot& snap,
                                                         const TargetSettings& cfg)
{
    drawCardFrame(g, area, "DISTRIBUZIONE SPETTRALE, STEREO & STATO", true);
    auto inner = area.withTrimmedTop(27).reduced(12, 5);

    const int bandsH  = static_cast<int>(inner.getHeight() * 0.62f);
    const int stereoH = static_cast<int>(inner.getHeight() * 0.21f);

    auto bandsArea = inner.removeFromTop(bandsH);
    g.setColour(HAIRLINE);
    g.drawHorizontalLine(inner.getY(), static_cast<float>(inner.getX()), static_cast<float>(inner.getRight()));
    inner.removeFromTop(4);

    auto stereoArea = inner.removeFromTop(stereoH);
    g.setColour(HAIRLINE);
    g.drawHorizontalLine(inner.getY(), static_cast<float>(inner.getX()), static_cast<float>(inner.getRight()));
    inner.removeFromTop(4);

    auto stateArea = inner;

    // --- 1. 7 BANDS ---
    const bool programActive = std::isfinite(snap.shortTermLufs) && snap.shortTermLufs > cfg.bandGateLufs && snap.bandsValid;
    const auto subEval  = cfg.evaluateSubBand(snap.subPct, programActive);
    const auto u250Eval = cfg.evaluateUnder250Band(snap.under250Pct, programActive);
    const auto ariaEval = cfg.evaluateAriaBand(snap.ariaPct, programActive);

    const float rowH = static_cast<float>(bandsArea.getHeight()) / 7.0f;
    auto nextRow = [&](int idx) -> juce::Rectangle<float>
    {
        return juce::Rectangle<float>(static_cast<float>(bandsArea.getX()),
                                      static_cast<float>(bandsArea.getY()) + static_cast<float>(idx) * rowH,
                                      static_cast<float>(bandsArea.getWidth()),
                                      rowH);
    };

    drawBandRow(g, nextRow(0), "SUB (20-60 Hz)",      snap.subPct,      50.0,  &subEval,  true,  cfg.subGreenMin,      cfg.subGreenMax,      false);
    drawBandRow(g, nextRow(1), "BASSI (60-250 Hz)",   snap.bassiPct,    80.0,  nullptr,   false, 0.0,                  0.0,                  false);
    drawBandRow(g, nextRow(2), "SOTTO 250 (20-250)",  snap.under250Pct, 100.0, &u250Eval, true,  cfg.under250GreenMin, cfg.under250GreenMax, false);
    drawBandRow(g, nextRow(3), "LOW-MID (250-500)",   snap.lowMidPct,   40.0,  nullptr,   false, 0.0,                  0.0,                  false);
    drawBandRow(g, nextRow(4), "MEDI (500-2 kHz)",    snap.mediPct,     50.0,  nullptr,   false, 0.0,                  0.0,                  false);
    drawBandRow(g, nextRow(5), "ARIA (> 2 kHz)",      snap.ariaPct,     25.0,  &ariaEval, true,  cfg.ariaGreenMin,     25.0,                 snap.dropNoAirLatched);
    drawBandRow(g, nextRow(6), "ARIA ALTA (> 8 kHz)", snap.ariaAltaPct, 20.0,  nullptr,   false, 0.0,                  0.0,                  false);

    // --- 2. STEREO (Side-by-side compact) ---
    const int halfSt = stereoArea.getWidth() / 2;
    auto corrBox = stereoArea.removeFromLeft(halfSt).withTrimmedRight(8);
    g.setColour(HAIRLINE);
    g.drawVerticalLine(stereoArea.getX(), static_cast<float>(stereoArea.getY() + 2), static_cast<float>(stereoArea.getBottom() - 2));
    auto sideBox = stereoArea.withTrimmedLeft(10);

    const bool stereoActive = std::isfinite(snap.shortTermLufs) && snap.shortTermLufs > -70.0;
    const auto corrEval = cfg.evaluateCorrelation(snap.correlationWindowed, snap.monoWarningActive, stereoActive);

    {
        auto r = corrBox.toFloat();
        auto top = r.removeFromTop(14.0f);
        g.setColour(TEXT_SECONDARY);
        g.setFont(montserratSemiBold(8.5f, 0.09f));
        g.drawText("CORRELAZIONE L/R", top.removeFromLeft(118.0f), juce::Justification::centredLeft, true);
        g.setColour(colourForLight(corrEval.light).interpolatedWith(TEXT_WHITE, 0.55f));
        g.setFont(montserratSemiBold(11.0f, 0.03f));
        g.drawText(juce::String(snap.correlationWindowed, 2), top, juce::Justification::centredRight, false);

        auto meterRow = r.reduced(0.0f, 3.0f);
        auto badge = meterRow.removeFromRight(84.0f);
        drawTrafficBadge(g, badge, corrEval, snap.monoWarningActive ? "MONO!" : "");
        auto meter = meterRow.reduced(0.0f, 5.0f).withTrimmedRight(6.0f);
        g.setColour(BG_BLACK);
        g.fillRoundedRectangle(meter, 2.5f);
        g.setColour(HAIRLINE);
        g.drawRoundedRectangle(meter, 2.5f, 0.7f);
        const float midX = meter.getCentreX();
        g.setColour(TEXT_MUTED);
        g.drawVerticalLine(static_cast<int>(midX), meter.getY() - 1.5f, meter.getBottom() + 1.5f);

        const float corrC = static_cast<float>(juce::jlimit(-1.0, 1.0, snap.correlationWindowed));
        const float tx    = midX + corrC * (meter.getWidth() * 0.5f);
        g.setColour(colourForLight(corrEval.light));
        g.fillRoundedRectangle(std::min(midX, tx), meter.getY() + 1.0f, std::max(2.0f, std::abs(tx - midX)), meter.getHeight() - 2.0f, 2.0f);
    }

    {
        auto r = sideBox.toFloat();
        auto top = r.removeFromTop(14.0f);
        g.setColour(TEXT_SECONDARY);
        g.setFont(montserratSemiBold(8.5f, 0.09f));
        g.drawText("ENERGIA SIDE (%)", top.removeFromLeft(118.0f), juce::Justification::centredLeft, true);
        g.setColour(TEXT_PRIMARY);
        g.setFont(montserratSemiBold(11.0f, 0.03f));
        g.drawText(juce::String(snap.sidePctWindowed, 1) + "%", top, juce::Justification::centredRight, false);

        auto meter = r.reduced(0.0f, 8.0f);
        g.setColour(BG_BLACK);
        g.fillRoundedRectangle(meter, 2.5f);
        g.setColour(HAIRLINE);
        g.drawRoundedRectangle(meter, 2.5f, 0.7f);
        const float frac = static_cast<float>(juce::jlimit(0.0, 1.0, snap.sidePctWindowed / 100.0));
        if (frac > 0.003f)
        {
            g.setColour(AMBER_ACCENT);
            g.fillRoundedRectangle(meter.reduced(1.0f).withWidth(std::max(2.0f, frac * (meter.getWidth() - 2.0f))), 2.0f);
        }
    }

    // --- 3. SECTION STATE ---
    const int halfState = stateArea.getWidth() / 2;
    auto platBox = stateArea.removeFromLeft(halfState).withTrimmedRight(8);
    g.setColour(HAIRLINE);
    g.drawVerticalLine(stateArea.getX(), static_cast<float>(stateArea.getY() + 2), static_cast<float>(stateArea.getBottom() - 2));
    auto silBox = stateArea.withTrimmedLeft(10);

    {
        auto pad = platBox.toFloat();
        g.setColour(TEXT_MUTED);
        g.setFont(montserratSemiBold(8.2f, 0.09f));
        g.drawText("SEZIONE FERMA DA", pad.removeFromTop(12.0f), juce::Justification::centredLeft, true);
        const juce::Colour pCol = (snap.plateauLight == TrafficLight::Inactive) ? TEXT_PRIMARY : colourForLight(snap.plateauLight);
        g.setColour(pCol);
        g.setFont(montserratSemiBold(14.5f, 0.05f));
        g.drawText(formatDuration(snap.plateauSeconds), pad, juce::Justification::centredLeft, false);
    }

    {
        auto pad = silBox.toFloat();
        g.setColour(TEXT_MUTED);
        g.setFont(montserratSemiBold(8.2f, 0.09f));
        g.drawText("LIVELLO / CODA", pad.removeFromTop(12.0f), juce::Justification::centredLeft, true);

        LightEvaluation silEval;
        if (snap.silenceTailAlert)
            silEval = { TrafficLight::Yellow, "SILENZIO / CODA?", "" };
        else if (!snap.transportPlaying)
            silEval = { TrafficLight::Inactive, "TRASPORTO FERMO", "" };
        else
            silEval = { TrafficLight::Green, "SEGNALE ATTIVO", "" };

        drawTrafficBadge(g, pad.reduced(0.0f, 1.0f), silEval);
    }
}

//==============================================================================
// BOTTOM PANEL: Adaptive 8-Band EQ & Loudness/True-Peak Balancer
//==============================================================================
void OrageBalancerAudioProcessorEditor::paintEqPanel(juce::Graphics& g,
                                                     juce::Rectangle<int> area,
                                                     const AnalysisSnapshot& snap,
                                                     const TargetSettings& /*cfg*/)
{
    const juce::String eqTitle = snap.eqEnabled
                                     ? "BILANCIATORE ADATTIVO  |  EQ 8 BANDE + LOUDNESS / TRUE PEAK (0.0 ms)"
                                     : "BILANCIATORE ADATTIVO  |  IN BYPASS (PASS-THROUGH BIT-IDENTICO)";
    drawCardFrame(g, area, eqTitle, snap.eqEnabled);

    auto inner = area.withTrimmedTop(26).reduced(12, 6);

    auto ctrlCol = inner.removeFromLeft(316);
    inner.removeFromLeft(14);

    // Recessed telemetry box
    auto infoArea = ctrlCol.removeFromBottom(32);
    g.setColour(BG_BLACK);
    g.fillRoundedRectangle(infoArea.toFloat(), 4.0f);
    g.setColour(HAIRLINE);
    g.drawRoundedRectangle(infoArea.toFloat().reduced(0.5f), 4.0f, 1.0f);

    auto infoPad = infoArea.reduced(8, 2);
    const juce::String learnStr = "Apprendimento: " + formatDuration(snap.eqLearnedSeconds)
                                + "  |  Precisione: " + juce::String(static_cast<int>(std::round(snap.eqPrecisionPct))) + "%";
    g.setColour(snap.eqLocked ? AMBER_ACCENT : TEXT_PRIMARY);
    g.setFont(montserratSemiBold(9.5f, 0.03f));
    g.drawText(learnStr, infoPad.removeFromTop(14), juce::Justification::centredLeft, true);

    const juce::String trimStr = "Trim: " + juce::String(snap.eqLoudnessTrimDb >= 0.0 ? "+" : "")
                               + juce::String(snap.eqLoudnessTrimDb, 1) + " dB  |  Lim GR: "
                               + juce::String(snap.eqLimiterGrDb, 1) + " dB";
    g.setColour(snap.eqEnabled ? LED_GREEN : TEXT_MUTED);
    g.setFont(montserratSemiBold(9.2f, 0.03f));
    g.drawText(snap.eqEnabled ? trimStr : "BYPASS: pass-through bit-identico", infoPad, juce::Justification::centredLeft, true);

    // Right OLED: Adaptive EQ 8-Band Response Curve
    auto graphWrap = inner.toFloat();
    auto axisArea  = graphWrap.removeFromLeft(30.0f);
    auto plot      = graphWrap;
    auto freqAxis  = plot.removeFromBottom(14.0f);

    g.setColour(BG_BLACK);
    g.fillRoundedRectangle(plot, 4.0f);
    g.setColour(HAIRLINE_STRONG.withAlpha(0.30f));
    g.drawRoundedRectangle(plot.reduced(0.5f), 4.0f, 1.0f);

    float peakAbsDb = 0.0f;
    for (float v : snap.eqResponseDb)
        peakAbsDb = std::max(peakAbsDb, std::abs(v));
    float maxDb = 6.0f;
    if (peakAbsDb + 1.0f > 18.0f)      maxDb = 24.0f;
    else if (peakAbsDb + 1.0f > 12.0f) maxDb = 18.0f;
    else if (peakAbsDb + 1.0f > 6.0f)  maxDb = 12.0f;

    auto dbToY = [&](float db) -> float
    {
        const float norm = juce::jlimit(0.0f, 1.0f, (db + maxDb) / (2.0f * maxDb));
        return plot.getBottom() - norm * plot.getHeight();
    };

    const double logMin = std::log10(20.0);
    const double logMax = std::log10(20000.0);
    auto freqToX = [&](double f) -> float
    {
        const double norm = juce::jlimit(0.0, 1.0, (std::log10(f) - logMin) / (logMax - logMin));
        return plot.getX() + static_cast<float>(norm) * plot.getWidth();
    };

    g.setFont(montserratRegular(8.5f, 0.02f));
    const float midStep = maxDb * 0.5f;
    for (float db : { -maxDb, -midStep, 0.0f, midStep, maxDb })
    {
        const float y = dbToY(db);
        g.setColour(db == 0.0f ? HAIRLINE_STRONG.withAlpha(0.50f) : HAIRLINE.withAlpha(0.50f));
        g.drawHorizontalLine(static_cast<int>(y), plot.getX() + 1.0f, plot.getRight() - 1.0f);
        g.setColour(TEXT_MUTED);
        g.drawText((db > 0.0f ? "+" : "") + juce::String(static_cast<int>(std::round(db))),
                   juce::Rectangle<float>(axisArea.getX(), y - 5.5f, axisArea.getWidth() - 4.0f, 11.0f),
                   juce::Justification::centredRight, false);
    }

    const struct { double hz; const char* lbl; } freqMarks[] = {
        { 60.0, "60" }, { 250.0, "250" }, { 500.0, "500" }, { 2000.0, "2k" }, { 8000.0, "8k" }
    };
    for (const auto& fm : freqMarks)
    {
        const float x = freqToX(fm.hz);
        g.setColour(HAIRLINE.withAlpha(0.50f));
        g.drawVerticalLine(static_cast<int>(x), plot.getY() + 1.0f, plot.getBottom() - 1.0f);
        g.setColour(TEXT_MUTED);
        g.drawText(fm.lbl,
                   juce::Rectangle<float>(x - 16.0f, freqAxis.getY() + 1.0f, 32.0f, 12.0f),
                   juce::Justification::centred, false);
    }

    juce::Path curvePath;
    juce::Path fillPath;
    const float zeroY = dbToY(0.0f);

    for (int i = 0; i < AnalysisSnapshot::kEqCurvePoints; ++i)
    {
        const float frac = static_cast<float>(i) / static_cast<float>(AnalysisSnapshot::kEqCurvePoints - 1);
        const float x    = plot.getX() + frac * plot.getWidth();
        const float y    = dbToY(snap.eqResponseDb[static_cast<size_t>(i)]);
        if (i == 0)
        {
            curvePath.startNewSubPath(x, y);
            fillPath.startNewSubPath(x, zeroY);
            fillPath.lineTo(x, y);
        }
        else
        {
            curvePath.lineTo(x, y);
            fillPath.lineTo(x, y);
        }
    }
    fillPath.lineTo(plot.getRight(), zeroY);
    fillPath.closeSubPath();

    const juce::Colour eqCol = snap.eqEnabled ? AMBER_ACCENT : TEXT_SECONDARY.withAlpha(0.45f);
    g.setColour(eqCol.withAlpha(snap.eqEnabled ? 0.16f : 0.06f));
    g.fillPath(fillPath);

    g.setColour(eqCol);
    g.strokePath(curvePath, juce::PathStrokeType(snap.eqEnabled ? 2.0f : 1.3f,
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));

    g.setFont(montserratSemiBold(8.4f, 0.02f));
    for (int b = 0; b < AnalysisSnapshot::kEqBands; ++b)
    {
        const double fc  = AdaptiveEqEngine::getBandCenterHz(b);
        const float  gDb = static_cast<float>(snap.eqBandGainsDb[static_cast<size_t>(b)]);
        const double frac = juce::jlimit(0.0, 1.0, (std::log10(fc) - logMin) / (logMax - logMin));
        const int    idx  = juce::jlimit(0, AnalysisSnapshot::kEqCurvePoints - 1,
                                         static_cast<int>(std::llround(frac * (AnalysisSnapshot::kEqCurvePoints - 1))));
        const float  nx   = freqToX(fc);
        const float  ny   = dbToY(snap.eqResponseDb[static_cast<size_t>(idx)]);

        g.setColour(eqCol);
        g.fillEllipse(nx - 3.0f, ny - 3.0f, 6.0f, 6.0f);

        if (std::abs(gDb) >= 0.15f)
        {
            const float rawY   = (gDb >= 0.0f) ? (ny - 14.0f) : (ny + 4.0f);
            const float labelY = juce::jlimit(plot.getY() + 2.0f, plot.getBottom() - 12.0f, rawY);
            g.setColour(snap.eqEnabled ? TEXT_WHITE : TEXT_MUTED);
            g.drawText((gDb > 0.0f ? "+" : "") + juce::String(gDb, 1),
                       juce::Rectangle<float>(nx - 18.0f, labelY, 36.0f, 10.0f),
                       juce::Justification::centred, false);
        }
    }
}

void OrageBalancerAudioProcessorEditor::paintFooterBar(juce::Graphics& g,
                                                       juce::Rectangle<int> area,
                                                       const AnalysisSnapshot& snap,
                                                       const TargetSettings& cfg)
{
    g.setColour(BG_BLACK);
    g.fillRect(area);
    g.setColour(HAIRLINE);
    g.drawHorizontalLine(area.getY(), 0.0f, static_cast<float>(getWidth()));

    drawFunctionalLed(g, 20.0f, static_cast<float>(area.getCentreY()), 3.0f,
                      snap.eqEnabled ? LED_GREEN : (frozen ? LED_AMBER : LED_OFF),
                      snap.eqEnabled || frozen);

    const auto& prof = getReferenceCurveProfile(cfg.referenceCurve);
    const juce::String modeTxt = (cfg.mode == Mode::Master) ? "MASTER" : "MIX";
    const juce::String eqTxt   = snap.eqEnabled ? "Bilanciatore attivo (0.0 ms)" : "Bilanciatore in bypass bit-identico";

    g.setColour(TEXT_SECONDARY);
    g.setFont(montserratRegular(10.0f, 0.01f));
    g.drawText("Curva: " + juce::String(prof.name) + "  |  Modalita " + modeTxt + "  |  " + eqTxt + "  |  2x clic su Integrato = reset",
               32, area.getY() + 4, getWidth() - 340, area.getHeight() - 8,
               juce::Justification::centredLeft, true);

    g.setColour(TEXT_MUTED);
    g.setFont(montserratSemiBold(9.5f, 0.08f));
    const int verRight = updateBadge.isVisible() ? (getWidth() - 156) : (getWidth() - 16);
    g.drawText("ORAGE AUDIO  |  v1.1.0",
               verRight - 160, area.getY() + 4, 160, area.getHeight() - 8,
               juce::Justification::centredRight, false);
}

void OrageBalancerAudioProcessorEditor::resized()
{
    const int w = getWidth();
    const int h = getHeight();

    auto s = processorRef.getSettingsCopy();
    if (s.editorWidth != w || s.editorHeight != h)
    {
        s.editorWidth  = w;
        s.editorHeight = h;
        processorRef.updateSettings(s);
    }

    // Top Header Bar Controls
    auto topBar = getLocalBounds().removeFromTop(kTopBarHeight).reduced(12, 13);
    topBar.removeFromLeft(206);

    comboReferenceCurve.setBounds(topBar.removeFromLeft(184));
    topBar.removeFromLeft(14);

    btnModeMix.setBounds(topBar.removeFromLeft(44));
    topBar.removeFromLeft(4);
    btnModeMaster.setBounds(topBar.removeFromLeft(64));
    topBar.removeFromLeft(12);

    btnWin3s.setBounds(topBar.removeFromLeft(34));
    topBar.removeFromLeft(4);
    btnWin10s.setBounds(topBar.removeFromLeft(38));
    topBar.removeFromLeft(4);
    btnWinReset.setBounds(topBar.removeFromLeft(48));

    btnSettings.setBounds(topBar.removeFromRight(68));
    topBar.removeFromRight(5);
    btnCopyReport.setBounds(topBar.removeFromRight(62));
    topBar.removeFromRight(5);
    btnReset.setBounds(topBar.removeFromRight(66));
    topBar.removeFromRight(5);
    btnFreeze.setBounds(topBar.removeFromRight(68));

    // Main Content Area
    auto outer = getLocalBounds();
    outer.removeFromTop(kTopBarHeight);
    outer.removeFromBottom(kFooterHeight);
    outer = outer.reduced(14, 10);

    // 1. Hero Tonal Balance Panel: PRE / POST / REF toggles + FINE / BROAD tabs
    auto tonalArea = outer.removeFromTop(kTonalPanelHeight);
    btnViewBroad.setBounds(tonalArea.getRight() - 124, tonalArea.getY() + 4, 112, 22);
    btnViewFine.setBounds (tonalArea.getRight() - 246, tonalArea.getY() + 4, 118, 22);

    btnLayerRef.setBounds (tonalArea.getRight() - 318, tonalArea.getY() + 4, 58, 22);
    btnLayerPost.setBounds(tonalArea.getRight() - 384, tonalArea.getY() + 4, 62, 22);
    btnLayerPre.setBounds (tonalArea.getRight() - 446, tonalArea.getY() + 4, 58, 22);

    if (tzTonal != nullptr)
        tzTonal->setBounds(tonalArea.withTrimmedTop(34).reduced(12, 8));
    outer.removeFromTop(8);

    // 3. Bottom Adaptive Balancer Panel
    auto eqArea = outer.removeFromBottom(kEqPanelHeight);
    outer.removeFromBottom(8);

    auto eqInner = eqArea.withTrimmedTop(26).reduced(12, 6);
    auto eqCtrl  = eqInner.removeFromLeft(316);
    eqInner.removeFromLeft(14);
    eqCtrl.removeFromBottom(36);

    auto topCtrlRow = eqCtrl.removeFromTop(26);
    btnEqToggle.setBounds(topCtrlRow.removeFromLeft(138));
    topCtrlRow.removeFromLeft(5);
    btnSubEq.setBounds(topCtrlRow.removeFromLeft(74));
    topCtrlRow.removeFromLeft(5);
    btnSubDyn.setBounds(topCtrlRow);

    eqCtrl.removeFromTop(5);
    auto lockRow = eqCtrl.removeFromTop(22);
    btnEqLock.setBounds(lockRow.removeFromLeft(98));
    lockRow.removeFromLeft(5);
    btnEqReset.setBounds(lockRow.removeFromLeft(98));
    lockRow.removeFromLeft(5);
    btnEqMaxRange.setBounds(lockRow);

    eqCtrl.removeFromTop(5);
    auto sliderRow = eqCtrl.removeFromTop(22);
    lblEqAmount.setBounds(sliderRow.removeFromLeft(74));
    sliderEqAmount.setBounds(sliderRow);

    if (tzEqCurve != nullptr)
        tzEqCurve->setBounds(eqInner);

    // 2. Middle Analyzer Tooltip Zones
    const int leftW = static_cast<int>(outer.getWidth() * 0.48f);
    auto leftCol  = outer.removeFromLeft(leftW).withTrimmedTop(27).reduced(12, 6);
    outer.removeFromLeft(10);
    auto rightCol = outer.withTrimmedTop(27).reduced(12, 5);

    if (tzIntegrated != nullptr)
    {
        const int loudH = static_cast<int>(leftCol.getHeight() * 0.45f);
        const int peakH = static_cast<int>(leftCol.getHeight() * 0.30f);
        auto loudRow = leftCol.removeFromTop(loudH);
        leftCol.removeFromTop(5);
        auto peakRow = leftCol.removeFromTop(peakH);
        leftCol.removeFromTop(5);
        auto histRow = leftCol;

        auto topMeters = loudRow.removeFromTop(static_cast<int>(loudRow.getHeight() * 0.66f));
        tzIntegrated->setBounds(topMeters.removeFromLeft(static_cast<int>(topMeters.getWidth() * 0.48f)));
        topMeters.removeFromLeft(8);
        tzMomentary->setBounds(topMeters.removeFromLeft(topMeters.getWidth() / 2));
        tzShortTerm->setBounds(topMeters);
        tzLraPsr->setBounds(loudRow);

        tzTruePeak->setBounds(peakRow.removeFromTop(peakRow.getHeight() / 2));
        tzSamplePeak->setBounds(peakRow);
        tzHistory->setBounds(histRow);

        const int bandsH  = static_cast<int>(rightCol.getHeight() * 0.62f);
        const int stereoH = static_cast<int>(rightCol.getHeight() * 0.21f);
        tzBands->setBounds(rightCol.removeFromTop(bandsH));
        rightCol.removeFromTop(4);
        auto stereoArea = rightCol.removeFromTop(stereoH);
        rightCol.removeFromTop(4);
        tzCorr->setBounds(stereoArea.removeFromLeft(stereoArea.getWidth() / 2));
        tzSide->setBounds(stereoArea);
        tzPlateau->setBounds(rightCol.removeFromLeft(rightCol.getWidth() / 2));
        tzSilence->setBounds(rightCol);
    }

    if (settingsOverlay != nullptr)
        settingsOverlay->setBounds(getLocalBounds());

    updateBadge.setBounds(w - 148, h - 24, 132, 20);
}

} // namespace plf
