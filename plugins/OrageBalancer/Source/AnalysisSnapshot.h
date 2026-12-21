#pragma once

#include "TargetSettings.h"
#include <array>
#include <limits>

namespace plf
{

// Istantanea immutabile di tutte le misure pubblicata dal thread di analisi verso la GUI
struct AnalysisSnapshot
{
    static constexpr int kHistoryPoints = 600; // 60 secondi a 10 Hz
    static constexpr int kEqBands       = 8;
    static constexpr int kEqCurvePoints = 160;
    static constexpr int kBroadBands    = 4;   // LOW, LOW-MID, HIGH-MID, HIGH (vista Broad stile TBC)

    // Tempo trascorso dall'ultimo reset e durata audio valido (> -70 LUFS)
    double elapsedSeconds     = 0.0;
    double activeAudioSeconds = 0.0;
    double sampleRate         = 48000.0;
    bool   isMonoInput        = false;

    // Loudness ITU-R BS.1770 / EBU R128
    double momentaryLufs  = -std::numeric_limits<double>::infinity();
    double shortTermLufs  = -std::numeric_limits<double>::infinity();
    double integratedLufs = -std::numeric_limits<double>::infinity();
    double lraLu          = 0.0;
    double shortTermMin   = std::numeric_limits<double>::infinity();
    double shortTermMax   = -std::numeric_limits<double>::infinity();

    std::array<float, kHistoryPoints> shortTermHistory{};

    // Picchi (True Peak 4x polyphase FIR e Sample Peak)
    double truePeakInstDb   = -std::numeric_limits<double>::infinity();
    double truePeakMaxDb    = -std::numeric_limits<double>::infinity();
    double samplePeakInstDb = -std::numeric_limits<double>::infinity();
    double samplePeakMaxDb  = -std::numeric_limits<double>::infinity();
    double psrDb            = 0.0;
    bool   psrValid         = false;
    bool   overLatched      = false;

    // Distribuzione energetica bande (% sul totale nella finestra selezionata)
    double subPct      = 0.0; // 20 - 60 Hz
    double bassiPct    = 0.0; // 60 - 250 Hz
    double under250Pct = 0.0; // 20 - 250 Hz (SUB + BASSI)
    double lowMidPct   = 0.0; // 250 - 500 Hz
    double mediPct     = 0.0; // 500 Hz - 2 kHz
    double ariaPct     = 0.0; // > 2 kHz
    double ariaAltaPct = 0.0; // > 8 kHz
    bool   bandsValid  = false;
    bool   dropNoAirLatched = false;

    // Immagine stereo
    double correlation1s       = 1.0;
    double correlationWindowed = 1.0;
    double sidePctWindowed     = 0.0;
    bool   monoWarningActive   = false;
    bool   monoWarningLatched  = false;

    // Rilevatore plateau
    double plateauSeconds = 0.0;
    TrafficLight plateauLight = TrafficLight::Inactive;

    // Rilevatore silenzio / coda
    bool transportPlaying = false;
    bool silenceTailAlert = false;
    double currentSilenceSeconds = 0.0;

    // Equalizzazione & Dinamica Adattiva
    bool   eqEnabled         = false;
    bool   eqSpectralEnabled = true;
    bool   eqDynamicsEnabled = true;
    bool   eqLocked          = false;
    double eqAmountPct       = 100.0;
    double eqLearnedSeconds  = 0.0;
    double eqPrecisionPct    = 0.0;
    double eqAutoGainDb      = 0.0;
    double eqLoudnessTrimDb  = 0.0;
    double eqLimiterGrDb     = 0.0;
    std::array<double, kEqBands>      eqBandGainsDb{};
    std::array<float, kEqCurvePoints> eqResponseDb{};

    // --- Dati Tonal Balance Control (Vista FINE + Vista BROAD) ---
    // Spazio comune: dB/ottava normalizzati rispetto alla media spettrale (rumore rosa = 0 dB)
    bool  tonalSpectrumValid = false;
    float tonalMatchPct      = 0.0f; // % dei punti spettrali dentro il corridoio target
    std::array<float, kEqCurvePoints> targetCenterDb{};
    std::array<float, kEqCurvePoints> targetMinDb{};
    std::array<float, kEqCurvePoints> targetMaxDb{};
    std::array<float, kEqCurvePoints> measuredPreDb{};
    std::array<float, kEqCurvePoints> measuredPostDb{};

    // 4 Macro-bande per Vista BROAD: [0] LOW (20-250), [1] LOW-MID (250-2k), [2] HIGH-MID (2k-8k), [3] HIGH (8k-20k)
    std::array<float, kBroadBands> broadTargetMinDb{};
    std::array<float, kBroadBands> broadTargetMaxDb{};
    std::array<float, kBroadBands> broadMeasuredPreDb{};
    std::array<float, kBroadBands> broadMeasuredPostDb{};
};

} // namespace plf
