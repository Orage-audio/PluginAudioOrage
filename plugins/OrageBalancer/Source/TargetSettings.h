#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <cmath>

namespace plf
{

// Modalita operativa del plugin rispetto al limiter sul Master
enum class Mode
{
    Master = 0, // Dopo il limiter: giudizio su LUFS Integrato e True Peak Max
    Mix    = 1  // Prima del limiter: giudizio su Sample Peak Max (headroom)
};

// Finestra di integrazione per le bande spettrali e la correlazione stereo
enum class IntegrationWindow
{
    Sec3       = 0,
    Sec10      = 1, // Default: ideale per confrontare sezioni e brani completi
    SinceReset = 2
};

// Macro-generi di riferimento per il Bilanciamento Tonale (ispirati al workflow Tonal Balance)
enum class ReferenceCurve
{
    AllPurpose   = 0, // Curvatura originale bilanciata moderna / elettronica
    ModernPop    = 1, // Pop contemporaneo, Indie, R&B
    ClubBass     = 2, // Club, EDM, Techno, House, Trap, Hip-Hop
    RockAlt      = 3, // Rock, Alternative, Metal, band dal vivo
    AcousticJazz = 4, // Acustica, Cantautore, Jazz, ensemble naturale
    LoFiWarm     = 5, // Lo-Fi, Chill, Ambient caldo analogico
    Orchestral   = 6, // Orchestrale, Cinematic, colonne sonore
    Count        = 7
};

// Vista principale del display Tonal Balance
enum class TonalViewMode
{
    Fine  = 0, // Corridoio continuo 20 Hz - 20 kHz + spettro misurato del master
    Broad = 1  // 4 macro-bande (LOW / LOW-MID / HIGH-MID / HIGH) con finestre target
};

// Profilo spettrale e dinamico di una curva di riferimento
struct ReferenceCurveProfile
{
    ReferenceCurve id = ReferenceCurve::AllPurpose;
    const char* name = "All-Purpose";
    const char* shortDesc = "Bilanciamento moderno versatile";

    // Target energetico ideale sulle 8 bande dell'Adaptive EQ (somma = 100%)
    // [0] SUB 20-60 | [1] BASSI L 60-140 | [2] BASSI H 140-250 | [3] LOW-MID 250-500
    // [4] MEDI L 500-1.2k | [5] MEDI H 1.2k-2.5k | [6] ARIA 2.5k-8k | [7] ARIA A. 8k-20k
    std::array<double, 8> bandTargetPct {};
    // Ampiezza +/- dB del corridoio di tolleranza verde/target su ciascuna banda
    std::array<double, 8> bandTolDb {};

    // Soglie coerenti per i semafori bande e loudness MASTER
    double lufsGreenMin = -13.5, lufsGreenMax = -11.5;
    double lufsYellowMin = -15.0, lufsYellowMax = -11.0;

    double subGreenMin = 15.0, subGreenMax = 25.0, subYellowLow = 10.0, subRedMax = 35.0;
    double under250YellowLow = 60.0, under250GreenMin = 70.0, under250GreenMax = 80.0, under250RedMax = 85.0;
    double ariaGreenMin = 2.0, ariaRedMin = 1.0;
};

inline const ReferenceCurveProfile& getReferenceCurveProfile(ReferenceCurve curve) noexcept
{
    static constexpr std::array<ReferenceCurveProfile, static_cast<size_t>(ReferenceCurve::Count)> kProfiles = {{
        // 0: All-Purpose (curvatura originale del plugin: elettronica / moderno bilanciato)
        {
            ReferenceCurve::AllPurpose,
            "All-Purpose",
            "Bilanciamento moderno versatile (sub saldo, medi puliti, aria controllata)",
            { 20.0, 33.0, 22.0, 8.0, 7.2, 5.8, 2.8, 1.2 },
            { 3.4,  3.0,  2.8,  2.6, 2.5, 2.6, 3.0, 3.6 },
            -13.5, -11.5, -15.0, -11.0,
            15.0, 25.0, 10.0, 35.0,
            60.0, 70.0, 80.0, 85.0,
            2.0, 1.0
        },
        // 1: Modern Pop / Indie
        {
            ReferenceCurve::ModernPop,
            "Modern Pop / Indie",
            "Voce e presenza in primo piano, basso teso, aria aperta per streaming",
            { 16.0, 27.0, 19.0, 11.0, 10.5, 8.5, 5.8, 2.2 },
            { 3.2,  2.8,  2.6,  2.4,  2.4,  2.5, 2.8, 3.4 },
            -11.0, -8.5, -12.5, -7.5,
            12.0, 20.0, 8.0, 28.0,
            50.0, 56.0, 68.0, 76.0,
            4.5, 2.5
        },
        // 2: Club / Bass Heavy (EDM, Techno, House, Trap, Hip-Hop)
        {
            ReferenceCurve::ClubBass,
            "Club / Bass Heavy",
            "Sub profondo da impianto club, medio-bassi asciutti e transienti nitidi",
            { 27.0, 34.0, 18.0, 5.5, 5.5, 5.0, 3.4, 1.6 },
            { 3.5,  3.0,  2.8,  2.6, 2.6, 2.7, 3.0, 3.6 },
            -10.0, -7.5, -11.5, -6.5,
            22.0, 32.0, 16.0, 42.0,
            66.0, 74.0, 84.0, 90.0,
            2.5, 1.2
        },
        // 3: Rock / Alternative / Metal
        {
            ReferenceCurve::RockAlt,
            "Rock / Alternative",
            "Sub controllato, punch sui bassi, grande densita su chitarre e medi",
            { 11.0, 22.0, 20.0, 14.0, 13.0, 11.0, 6.8, 2.2 },
            { 3.2,  2.8,  2.6,  2.4,  2.4,  2.5,  2.8, 3.5 },
            -11.5, -9.0, -13.0, -8.0,
            7.0, 15.0, 4.0, 24.0,
            40.0, 46.0, 60.0, 70.0,
            5.0, 2.5
        },
        // 4: Acoustic / Cantautore / Jazz
        {
            ReferenceCurve::AcousticJazz,
            "Acoustic / Jazz",
            "Basse organiche, calore medio naturale, aria setosa e dinamica ampia",
            { 8.0, 20.0, 21.0, 16.0, 14.5, 11.5, 6.8, 2.2 },
            { 3.6, 2.9,  2.6,  2.5,  2.4,  2.6,  3.0, 3.8 },
            -15.5, -12.5, -17.5, -11.0,
            4.0, 12.0, 2.0, 20.0,
            35.0, 42.0, 56.0, 66.0,
            4.5, 2.0
        },
        // 5: Lo-Fi / Warm / Ambient
        {
            ReferenceCurve::LoFiWarm,
            "Lo-Fi / Warm",
            "Basse morbide, medio-bassi avvolgenti e alte smussate stile nastro",
            { 19.0, 30.0, 22.0, 12.0, 8.5, 5.5, 2.2, 0.8 },
            { 3.4,  3.0,  2.8,  2.7,  2.6, 2.8, 3.2, 3.8 },
            -14.5, -11.5, -16.5, -10.5,
            14.0, 24.0, 9.0, 34.0,
            56.0, 65.0, 77.0, 84.0,
            1.5, 0.7
        },
        // 6: Orchestral / Cinematic
        {
            ReferenceCurve::Orchestral,
            "Orchestral / Cinematic",
            "Spettro classico ricco sui medi e medio-bassi con ampia escursione",
            { 13.0, 21.0, 21.0, 16.0, 13.5, 9.5, 4.5, 1.5 },
            { 3.8,  3.0,  2.7,  2.5,  2.5,  2.7, 3.1, 4.0 },
            -18.0, -14.0, -21.0, -12.5,
            8.0, 18.0, 4.0, 26.0,
            40.0, 48.0, 62.0, 72.0,
            3.0, 1.2
        }
    }};

    const int idx = juce::jlimit(0, static_cast<int>(ReferenceCurve::Count) - 1, static_cast<int>(curve));
    return kProfiles[static_cast<size_t>(idx)];
}

// Stato del semaforo associato a ogni metrica
enum class TrafficLight
{
    Inactive = 0,
    Green    = 1,
    Yellow   = 2,
    Red      = 3
};

struct LightEvaluation
{
    TrafficLight light = TrafficLight::Inactive;
    juce::String statusLabel;
    juce::String reason;
};

struct TargetSettings
{
    Mode mode = Mode::Master;
    IntegrationWindow window = IntegrationWindow::Sec10;
    ReferenceCurve referenceCurve = ReferenceCurve::AllPurpose;
    TonalViewMode tonalView = TonalViewMode::Fine;
    bool showSpectrumPre  = true;
    bool showSpectrumPost = true;
    bool showSpectrumRef  = true;
    int editorWidth = 1180;
    int editorHeight = 840;

    // --- Equalizzazione & Dinamica Adattiva (disattivata in bypass di default) ---
    bool   eqEnabled            = false;
    bool   eqSpectralEnabled    = true;
    bool   eqDynamicsEnabled    = true;
    bool   eqLocked             = false;
    double eqAmountPct          = 100.0;
    double eqMaxGainDb          = 12.0;
    std::array<double, 8> eqSavedBandGainsDb{};
    double eqSavedAutoGainDb    = 0.0;
    double eqSavedLoudnessTrimDb = 0.0;

    // --- Modalita MASTER: LUFS Integrato ---
    double lufsGreenMin   = -13.5;
    double lufsGreenMax   = -11.5;
    double lufsYellowMin  = -15.0;
    double lufsYellowMax  = -11.0;
    double lufsMinSeconds = 20.0;

    // --- Modalita MASTER: True Peak Max (dBTP) ---
    double truePeakGreenMax     = -1.0;
    double truePeakRedThreshold = -0.5;

    // --- Modalita MIX: Sample Peak Max (dBFS) ---
    double mixPeakGreenMin     = -9.0;
    double mixPeakGreenMax     = -4.0;
    double mixPeakRedThreshold = -1.0;

    // --- Bande Spettrali (% energia totale) ---
    double bandGateLufs      = -35.0;
    double subGreenMin       = 15.0;
    double subGreenMax       = 25.0;
    double subYellowLow      = 10.0;
    double subRedMax         = 35.0;

    double under250YellowLow = 60.0;
    double under250GreenMin  = 70.0;
    double under250GreenMax  = 80.0;
    double under250RedMax    = 85.0;

    double ariaGreenMin      = 2.0;
    double ariaRedMin        = 1.0;
    double dropNoAirLufs     = -16.0;
    double dropNoAirSeconds  = 10.0;

    // --- Immagine Stereo ---
    double corrGreenMin    = 0.3;
    double corrYellowMin   = 0.0;
    double monoWarnSeconds = 2.0;

    // --- Rilevatore Silenzio / Coda ---
    double silenceThresholdDb = -50.0;
    double silenceSeconds     = 2.0;

    // --- Rilevatore Plateau (indicativo) ---
    double plateauLufsTolDb     = 1.5;
    double plateauBandTolPct    = 4.0;
    double plateauYellowSeconds = 30.0;
    double plateauRedSeconds    = 40.0;

    // Applica la curvatura di riferimento selezionata aggiornando soglie bande e LUFS in modo coerente
    void applyReferenceCurve(ReferenceCurve curve)
    {
        referenceCurve = curve;
        const auto& p = getReferenceCurveProfile(curve);

        lufsGreenMin      = p.lufsGreenMin;
        lufsGreenMax      = p.lufsGreenMax;
        lufsYellowMin     = p.lufsYellowMin;
        lufsYellowMax     = p.lufsYellowMax;

        subGreenMin       = p.subGreenMin;
        subGreenMax       = p.subGreenMax;
        subYellowLow      = p.subYellowLow;
        subRedMax         = p.subRedMax;

        under250YellowLow = p.under250YellowLow;
        under250GreenMin  = p.under250GreenMin;
        under250GreenMax  = p.under250GreenMax;
        under250RedMax    = p.under250RedMax;

        ariaGreenMin      = p.ariaGreenMin;
        ariaRedMin        = p.ariaRedMin;
    }

    // Ripristina i valori predefiniti della curvatura corrente (o All-Purpose)
    void resetToLaoumDefaults()
    {
        const ReferenceCurve keepCurve = referenceCurve;
        TargetSettings defaults;
        defaults.mode                  = mode;
        defaults.window                = window;
        defaults.tonalView             = tonalView;
        defaults.showSpectrumPre       = showSpectrumPre;
        defaults.showSpectrumPost      = showSpectrumPost;
        defaults.showSpectrumRef       = showSpectrumRef;
        defaults.editorWidth           = editorWidth;
        defaults.editorHeight          = editorHeight;
        defaults.eqEnabled             = eqEnabled;
        defaults.eqSpectralEnabled     = eqSpectralEnabled;
        defaults.eqDynamicsEnabled     = eqDynamicsEnabled;
        defaults.eqLocked              = eqLocked;
        defaults.eqAmountPct           = eqAmountPct;
        defaults.eqSavedBandGainsDb    = eqSavedBandGainsDb;
        defaults.eqSavedAutoGainDb     = eqSavedAutoGainDb;
        defaults.eqSavedLoudnessTrimDb = eqSavedLoudnessTrimDb;
        defaults.applyReferenceCurve(keepCurve);
        *this = defaults;
    }

    std::unique_ptr<juce::XmlElement> toXml() const
    {
        auto xml = std::make_unique<juce::XmlElement>("OrageBalancerSettings");
        xml->setAttribute("version", 2);
        xml->setAttribute("mode", static_cast<int>(mode));
        xml->setAttribute("window", static_cast<int>(window));
        xml->setAttribute("referenceCurve", static_cast<int>(referenceCurve));
        xml->setAttribute("tonalView", static_cast<int>(tonalView));
        xml->setAttribute("showSpectrumPre", showSpectrumPre ? 1 : 0);
        xml->setAttribute("showSpectrumPost", showSpectrumPost ? 1 : 0);
        xml->setAttribute("showSpectrumRef", showSpectrumRef ? 1 : 0);
        xml->setAttribute("editorWidth", editorWidth);
        xml->setAttribute("editorHeight", editorHeight);

        xml->setAttribute("lufsGreenMin", lufsGreenMin);
        xml->setAttribute("lufsGreenMax", lufsGreenMax);
        xml->setAttribute("lufsYellowMin", lufsYellowMin);
        xml->setAttribute("lufsYellowMax", lufsYellowMax);
        xml->setAttribute("lufsMinSeconds", lufsMinSeconds);

        xml->setAttribute("truePeakGreenMax", truePeakGreenMax);
        xml->setAttribute("truePeakRedThreshold", truePeakRedThreshold);

        xml->setAttribute("mixPeakGreenMin", mixPeakGreenMin);
        xml->setAttribute("mixPeakGreenMax", mixPeakGreenMax);
        xml->setAttribute("mixPeakRedThreshold", mixPeakRedThreshold);

        xml->setAttribute("bandGateLufs", bandGateLufs);
        xml->setAttribute("subGreenMin", subGreenMin);
        xml->setAttribute("subGreenMax", subGreenMax);
        xml->setAttribute("subYellowLow", subYellowLow);
        xml->setAttribute("subRedMax", subRedMax);

        xml->setAttribute("under250YellowLow", under250YellowLow);
        xml->setAttribute("under250GreenMin", under250GreenMin);
        xml->setAttribute("under250GreenMax", under250GreenMax);
        xml->setAttribute("under250RedMax", under250RedMax);

        xml->setAttribute("ariaGreenMin", ariaGreenMin);
        xml->setAttribute("ariaRedMin", ariaRedMin);
        xml->setAttribute("dropNoAirLufs", dropNoAirLufs);
        xml->setAttribute("dropNoAirSeconds", dropNoAirSeconds);

        xml->setAttribute("corrGreenMin", corrGreenMin);
        xml->setAttribute("corrYellowMin", corrYellowMin);
        xml->setAttribute("monoWarnSeconds", monoWarnSeconds);

        xml->setAttribute("silenceThresholdDb", silenceThresholdDb);
        xml->setAttribute("silenceSeconds", silenceSeconds);

        xml->setAttribute("plateauLufsTolDb", plateauLufsTolDb);
        xml->setAttribute("plateauBandTolPct", plateauBandTolPct);
        xml->setAttribute("plateauYellowSeconds", plateauYellowSeconds);
        xml->setAttribute("plateauRedSeconds", plateauRedSeconds);

        xml->setAttribute("eqEnabled", eqEnabled ? 1 : 0);
        xml->setAttribute("eqSpectralEnabled", eqSpectralEnabled ? 1 : 0);
        xml->setAttribute("eqDynamicsEnabled", eqDynamicsEnabled ? 1 : 0);
        xml->setAttribute("eqLocked", eqLocked ? 1 : 0);
        xml->setAttribute("eqAmountPct", eqAmountPct);
        xml->setAttribute("eqMaxGainDb", eqMaxGainDb);
        xml->setAttribute("eqSavedAutoGainDb", eqSavedAutoGainDb);
        xml->setAttribute("eqSavedLoudnessTrimDb", eqSavedLoudnessTrimDb);
        for (int i = 0; i < 8; ++i)
            xml->setAttribute("eqBand" + juce::String(i), eqSavedBandGainsDb[static_cast<size_t>(i)]);

        return xml;
    }

    void fromXml(const juce::XmlElement& xml)
    {
        if (!xml.hasTagName("OrageBalancerSettings") && !xml.hasTagName("PLFDetectorSettings"))
            return;

        const int m = xml.getIntAttribute("mode", static_cast<int>(mode));
        mode = (m == 1) ? Mode::Mix : Mode::Master;

        const int w = xml.getIntAttribute("window", static_cast<int>(window));
        if (w == 0) window = IntegrationWindow::Sec3;
        else if (w == 2) window = IntegrationWindow::SinceReset;
        else window = IntegrationWindow::Sec10;

        const int rc = juce::jlimit(0, static_cast<int>(ReferenceCurve::Count) - 1,
                                    xml.getIntAttribute("referenceCurve", static_cast<int>(referenceCurve)));
        referenceCurve = static_cast<ReferenceCurve>(rc);

        const int tv = xml.getIntAttribute("tonalView", static_cast<int>(tonalView));
        tonalView = (tv == 1) ? TonalViewMode::Broad : TonalViewMode::Fine;
        showSpectrumPre  = (xml.getIntAttribute("showSpectrumPre",  showSpectrumPre  ? 1 : 0) != 0);
        showSpectrumPost = (xml.getIntAttribute("showSpectrumPost", showSpectrumPost ? 1 : 0) != 0);
        showSpectrumRef  = (xml.getIntAttribute("showSpectrumRef",  showSpectrumRef  ? 1 : 0) != 0);

        editorWidth  = juce::jlimit(980, 1800, xml.getIntAttribute("editorWidth", editorWidth));
        editorHeight = juce::jlimit(740, 1240, xml.getIntAttribute("editorHeight", editorHeight));

        eqEnabled             = (xml.getIntAttribute("eqEnabled", eqEnabled ? 1 : 0) != 0);
        eqSpectralEnabled     = (xml.getIntAttribute("eqSpectralEnabled", eqSpectralEnabled ? 1 : 0) != 0);
        eqDynamicsEnabled     = (xml.getIntAttribute("eqDynamicsEnabled", eqDynamicsEnabled ? 1 : 0) != 0);
        eqLocked              = (xml.getIntAttribute("eqLocked", eqLocked ? 1 : 0) != 0);
        eqAmountPct           = juce::jlimit(0.0, 100.0, xml.getDoubleAttribute("eqAmountPct", eqAmountPct));
        eqMaxGainDb           = juce::jlimit(1.0, 18.0, xml.getDoubleAttribute("eqMaxGainDb", eqMaxGainDb));
        eqSavedAutoGainDb     = juce::jlimit(-9.0, 9.0, xml.getDoubleAttribute("eqSavedAutoGainDb", eqSavedAutoGainDb));
        eqSavedLoudnessTrimDb = juce::jlimit(-14.0, 16.0, xml.getDoubleAttribute("eqSavedLoudnessTrimDb", eqSavedLoudnessTrimDb));
        for (int i = 0; i < 8; ++i)
            eqSavedBandGainsDb[static_cast<size_t>(i)] = juce::jlimit(-18.0, 18.0, xml.getDoubleAttribute("eqBand" + juce::String(i), 0.0));

        lufsGreenMin   = xml.getDoubleAttribute("lufsGreenMin", lufsGreenMin);
        lufsGreenMax   = xml.getDoubleAttribute("lufsGreenMax", lufsGreenMax);
        lufsYellowMin  = xml.getDoubleAttribute("lufsYellowMin", lufsYellowMin);
        lufsYellowMax  = xml.getDoubleAttribute("lufsYellowMax", lufsYellowMax);
        lufsMinSeconds = juce::jlimit(1.0, 120.0, xml.getDoubleAttribute("lufsMinSeconds", lufsMinSeconds));

        truePeakGreenMax     = xml.getDoubleAttribute("truePeakGreenMax", truePeakGreenMax);
        truePeakRedThreshold = xml.getDoubleAttribute("truePeakRedThreshold", truePeakRedThreshold);

        mixPeakGreenMin     = xml.getDoubleAttribute("mixPeakGreenMin", mixPeakGreenMin);
        mixPeakGreenMax     = xml.getDoubleAttribute("mixPeakGreenMax", mixPeakGreenMax);
        mixPeakRedThreshold = xml.getDoubleAttribute("mixPeakRedThreshold", mixPeakRedThreshold);

        bandGateLufs      = xml.getDoubleAttribute("bandGateLufs", bandGateLufs);
        subGreenMin       = xml.getDoubleAttribute("subGreenMin", subGreenMin);
        subGreenMax       = xml.getDoubleAttribute("subGreenMax", subGreenMax);
        subYellowLow      = xml.getDoubleAttribute("subYellowLow", subYellowLow);
        subRedMax         = xml.getDoubleAttribute("subRedMax", subRedMax);

        under250YellowLow = xml.getDoubleAttribute("under250YellowLow", under250YellowLow);
        under250GreenMin  = xml.getDoubleAttribute("under250GreenMin", under250GreenMin);
        under250GreenMax  = xml.getDoubleAttribute("under250GreenMax", under250GreenMax);
        under250RedMax    = xml.getDoubleAttribute("under250RedMax", under250RedMax);

        ariaGreenMin      = xml.getDoubleAttribute("ariaGreenMin", ariaGreenMin);
        ariaRedMin        = xml.getDoubleAttribute("ariaRedMin", ariaRedMin);
        dropNoAirLufs     = xml.getDoubleAttribute("dropNoAirLufs", dropNoAirLufs);
        dropNoAirSeconds  = juce::jlimit(1.0, 60.0, xml.getDoubleAttribute("dropNoAirSeconds", dropNoAirSeconds));

        corrGreenMin    = juce::jlimit(-1.0, 1.0, xml.getDoubleAttribute("corrGreenMin", corrGreenMin));
        corrYellowMin   = juce::jlimit(-1.0, 1.0, xml.getDoubleAttribute("corrYellowMin", corrYellowMin));
        monoWarnSeconds = juce::jlimit(0.2, 20.0, xml.getDoubleAttribute("monoWarnSeconds", monoWarnSeconds));

        silenceThresholdDb = juce::jlimit(-80.0, -20.0, xml.getDoubleAttribute("silenceThresholdDb", silenceThresholdDb));
        silenceSeconds     = juce::jlimit(0.5, 20.0, xml.getDoubleAttribute("silenceSeconds", silenceSeconds));

        plateauLufsTolDb     = juce::jlimit(0.2, 6.0, xml.getDoubleAttribute("plateauLufsTolDb", plateauLufsTolDb));
        plateauBandTolPct    = juce::jlimit(0.5, 15.0, xml.getDoubleAttribute("plateauBandTolPct", plateauBandTolPct));
        plateauYellowSeconds = juce::jlimit(5.0, 180.0, xml.getDoubleAttribute("plateauYellowSeconds", plateauYellowSeconds));
        plateauRedSeconds    = juce::jlimit(10.0, 240.0, xml.getDoubleAttribute("plateauRedSeconds", plateauRedSeconds));
    }

    // --- Funzioni di valutazione semaforo ---
    LightEvaluation evaluateIntegratedLufs(double integratedLufs, double activeAudioSeconds) const
    {
        if (mode == Mode::Mix)
            return { TrafficLight::Inactive, "SOLO LETTURA", "Modalita MIX" };

        if (!std::isfinite(integratedLufs) || activeAudioSeconds < lufsMinSeconds)
        {
            const int rem = static_cast<int>(std::ceil(juce::jmax(0.0, lufsMinSeconds - activeAudioSeconds)));
            return { TrafficLight::Inactive, "IN ATTESA", "Ancora " + juce::String(rem) + " s di audio" };
        }

        const double targetCenter = 0.5 * (lufsGreenMin + lufsGreenMax);
        if (integratedLufs >= lufsGreenMin && integratedLufs <= lufsGreenMax)
            return { TrafficLight::Green, "OK", "Target " + juce::String(targetCenter, 1) };

        if (integratedLufs > lufsYellowMax)
            return { TrafficLight::Red, "FUORI TARGET", "schiacciato" };

        if (integratedLufs < lufsYellowMin)
            return { TrafficLight::Red, "FUORI TARGET", "timido" };

        return { TrafficLight::Yellow, "ATTENZIONE", integratedLufs > lufsGreenMax ? "Quasi al limite alto" : "Leggermente basso" };
    }

    LightEvaluation evaluateTruePeakMax(double truePeakMaxDb, bool overLatched) const
    {
        if (mode == Mode::Mix)
            return { TrafficLight::Inactive, "DISATTIVO", "Giudizio attivo in MASTER" };

        if (!std::isfinite(truePeakMaxDb))
            return { TrafficLight::Inactive, "IN ATTESA", "Nessun segnale" };

        if (overLatched || truePeakMaxDb > truePeakRedThreshold)
            return { TrafficLight::Red, "FUORI TARGET", "OVER (> -0.5 dBTP)" };

        if (truePeakMaxDb <= truePeakGreenMax)
            return { TrafficLight::Green, "OK", "Margine sicuro <= -1.0" };

        return { TrafficLight::Yellow, "ATTENZIONE", "Tra -1.0 e -0.5 dBTP" };
    }

    LightEvaluation evaluateMixSamplePeakMax(double samplePeakMaxDb) const
    {
        if (mode == Mode::Master)
            return { TrafficLight::Inactive, "SOLO LETTURA", "Giudizio attivo in MIX" };

        if (!std::isfinite(samplePeakMaxDb))
            return { TrafficLight::Inactive, "IN ATTESA", "Nessun segnale" };

        if (samplePeakMaxDb > mixPeakRedThreshold)
            return { TrafficLight::Red, "FUORI TARGET", "Nessun headroom per limiter" };

        if (samplePeakMaxDb >= mixPeakGreenMin && samplePeakMaxDb <= mixPeakGreenMax)
            return { TrafficLight::Green, "OK", "Headroom ottimale (~ -6 dB)" };

        if (samplePeakMaxDb > mixPeakGreenMax)
            return { TrafficLight::Yellow, "ATTENZIONE", "Headroom ridotto (-4..-1 dBFS)" };

        return { TrafficLight::Yellow, "ATTENZIONE", "Picco molto basso (< -9 dBFS)" };
    }

    LightEvaluation evaluateSubBand(double subPct, bool programActive) const
    {
        if (!programActive)
            return { TrafficLight::Inactive, "IN ATTESA", "Segnale sotto -35 LUFS" };

        if (subPct > subRedMax)
            return { TrafficLight::Red, "FUORI TARGET", "Eccesso SUB" };

        if (subPct >= subGreenMin && subPct <= subGreenMax)
            return { TrafficLight::Green, "OK", juce::String(static_cast<int>(subGreenMin)) + "-" + juce::String(static_cast<int>(subGreenMax)) + "%" };

        if (subPct < subYellowLow)
            return { TrafficLight::Yellow, "ATTENZIONE", "SUB scarso" };

        if (subPct > subGreenMax)
            return { TrafficLight::Yellow, "ATTENZIONE", "SUB abbondante" };

        return { TrafficLight::Yellow, "ATTENZIONE", "SUB leggermente basso" };
    }

    LightEvaluation evaluateUnder250Band(double under250Pct, bool programActive) const
    {
        if (!programActive)
            return { TrafficLight::Inactive, "IN ATTESA", "Segnale sotto -35 LUFS" };

        if (under250Pct > under250RedMax)
            return { TrafficLight::Red, "FUORI TARGET", "Eccesso basse" };

        if (under250Pct >= under250GreenMin && under250Pct <= under250GreenMax)
            return { TrafficLight::Green, "OK", juce::String(static_cast<int>(under250GreenMin)) + "-" + juce::String(static_cast<int>(under250GreenMax)) + "%" };

        if (under250Pct > under250GreenMax)
            return { TrafficLight::Yellow, "ATTENZIONE", "Basse dense" };

        if (under250Pct >= under250YellowLow)
            return { TrafficLight::Yellow, "ATTENZIONE", "Basse leggere" };

        return { TrafficLight::Yellow, "ATTENZIONE", "Poche basse" };
    }

    LightEvaluation evaluateAriaBand(double ariaPct, bool programActive) const
    {
        if (!programActive)
            return { TrafficLight::Inactive, "IN ATTESA", "Segnale sotto -35 LUFS" };

        if (ariaPct >= ariaGreenMin)
            return { TrafficLight::Green, "OK", ">= " + juce::String(ariaGreenMin, 1) + "%" };

        if (ariaPct >= ariaRedMin)
            return { TrafficLight::Yellow, "ATTENZIONE", "Aria ridotta" };

        return { TrafficLight::Red, "FUORI TARGET", "Chiuso" };
    }

    LightEvaluation evaluateCorrelation(double corr, bool monoWarningActive, bool programActive) const
    {
        if (!programActive)
            return { TrafficLight::Inactive, "IN ATTESA", "Nessun segnale" };

        if (monoWarningActive || corr < corrYellowMin)
        {
            if (monoWarningActive)
                return { TrafficLight::Red, "FUORI TARGET", "Incompatibilita mono (< 0 per >2s)" };
            return { TrafficLight::Yellow, "ATTENZIONE", "Correlazione negativa" };
        }

        if (corr >= corrGreenMin)
            return { TrafficLight::Green, "OK", "Buona compatibilita mono" };

        return { TrafficLight::Yellow, "ATTENZIONE", "Stereo largo (0..0.3)" };
    }
};

} // namespace plf
