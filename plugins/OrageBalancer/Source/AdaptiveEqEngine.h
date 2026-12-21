#pragma once

#include "AnalysisSnapshot.h"
#include "TargetSettings.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <vector>

namespace plf
{

// Motore di correzione adattiva a zero latenza (real-time safe):
// 1) Equalizzatore adattivo a 8 bande con Auto-Gain RMS
// 2) Controllo adattivo Loudness (LUFS) + Limiter True-Peak zero-latency con rilevamento inter-campione
// Quando è in bypass (eqEnabled == false), lascia passare il buffer audio BIT-IDENTICO.
class AdaptiveEqEngine
{
public:
    static constexpr int kNumBands    = AnalysisSnapshot::kEqBands;
    static constexpr int kCurvePoints = AnalysisSnapshot::kEqCurvePoints;

    AdaptiveEqEngine();

    void prepare(double newSampleRate, bool monoInput, bool initialEqActive = false);
    void resetAll();
    void resetLearnedCurve();
    void updateCeilingForSettings(const TargetSettings& cfg) noexcept;
    void reSolveForSettings(const TargetSettings& cfg);

    static void computeTargetCorridor(const TargetSettings& cfg,
                                      std::array<float, kCurvePoints>& outCenterDb,
                                      std::array<float, kCurvePoints>& outMinDb,
                                      std::array<float, kCurvePoints>& outMaxDb) noexcept;

    // Carica una curva salvata (es. da stato progetto Ableton)
    void loadSavedCurve(const std::array<double, kNumBands>& bandGainsDb,
                        double autoGainDb,
                        double loudnessTrimDb);

    // Chiamato ESCLUSIVAMENTE dal thread audio (lock-free, zero allocazioni).
    // Se !eqActive e la rampa di bypass è già a 0, NON tocca il buffer audio (pass-through bit-identico).
    void processAudioBlock(juce::AudioBuffer<float>& buffer,
                           bool eqActive,
                           bool spectralActive,
                           bool dynamicsActive,
                           float amount01) noexcept;

    bool isBypassRampActive() const noexcept { return bypassMix > 1.0e-5f; }

    // Chiamato ESCLUSIVAMENTE dal thread di analisi sui campioni DRY (PRE-EQ).
    void processPreEqSamples(const float* left,
                             const float* right,
                             int numSamples,
                             double preEqLufs,
                             double postEqLufs,
                             double preEqPeakLinear,
                             bool canLearnNow,
                             const TargetSettings& cfg);

    // Scrive i parametri correnti e la curva di risposta a 160 punti nello snapshot UI
    void writeToSnapshot(AnalysisSnapshot& out, const TargetSettings& cfg) const;

    // Restituisce gli ultimi guadagni calcolati per la serializzazione XML
    std::array<double, kNumBands> getLearnedBandGainsDb() const;
    double getLearnedAutoGainDb() const;
    double getLearnedLoudnessTrimDb() const;

    static const char* getBandLabel(int bandIndex) noexcept;
    static double getBandCenterHz(int bandIndex) noexcept;

private:
    static constexpr int kFftOrder = 13;            // 8192 punti
    static constexpr int kFftSize  = 1 << kFftOrder;
    static constexpr int kHopSize  = kFftSize / 4;  // 2048 campioni (75% overlap)

    struct BiquadCoeffs
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0;
        double a1 = 0.0, a2 = 0.0;
    };

    struct BiquadState
    {
        double z1 = 0.0, z2 = 0.0;
        void reset() noexcept { z1 = 0.0; z2 = 0.0; }

        double process(double x, const BiquadCoeffs& c) noexcept
        {
            const double y = c.b0 * x + z1;
            z1 = c.b1 * x - c.a1 * y + z2;
            z2 = c.b2 * x - c.a2 * y;
            return y;
        }
    };

    struct SpectrumBucket
    {
        double freqHz       = 0.0;
        double cosW         = 1.0;
        double cos2W        = 1.0;
        double sinW         = 0.0;
        double sin2W        = 0.0;
        double kWeightMagSq = 1.0;
        int    subBand      = 0; // 0..7
        double avgPower     = 0.0;
    };

    static BiquadCoeffs computeBandCoeffs(int bandIdx, double gainDb, double sr) noexcept;
    static double evalBiquadMagSq(const BiquadCoeffs& c, const SpectrumBucket& b) noexcept;
    static double evalBiquadMagSqAtFreq(const BiquadCoeffs& c, double freqHz, double sr) noexcept;
    static double evalTruePeak4xZeroLatency(const std::array<double, 4>& hist) noexcept;

    void buildSpectrumBuckets();
    void analyzeFftFrame(const TargetSettings& cfg);
    void solveTargetCurve(const TargetSettings& cfg);
    void updateDynamicsTarget(double preEqLufs,
                              double postEqLufs,
                              double preEqPeakLinear,
                              double dtSec,
                              const TargetSettings& cfg);
    void publishAtomicGains() noexcept;

    double sampleRate = 48000.0;
    bool   isMono     = false;

    // --- Stato thread audio (toccato SOLO da processAudioBlock e prepare/reset) ---
    std::array<BiquadCoeffs, kNumBands> audioCoeffs{};
    std::array<BiquadState, kNumBands>  stateL{};
    std::array<BiquadState, kNumBands>  stateR{};
    std::array<float, kNumBands>        audioCurrentGainDb{};
    float                               audioCurrentAutoGainDb     = 0.0f;
    float                               audioCurrentAutoGainLin    = 1.0f;
    float                               audioCurrentLoudnessTrimDb = 0.0f;
    float                               audioCurrentLoudnessLin    = 1.0f;
    float                               bypassMix                  = 0.0f;

    // Stato limiter zero-latency (thread audio)
    std::array<double, 4> limHistL{};
    std::array<double, 4> limHistR{};
    double                limiterGain      = 1.0;
    double                limiterEnvHold   = 0.0;
    double                limiterFastRel   = 0.999;
    double                limiterSlowRel   = 0.9998;
    float                 audioLimiterGrDb = 0.0f;

    // --- Obiettivi atomici pubblicati dal thread di analisi verso il thread audio ---
    std::array<std::atomic<float>, kNumBands> atomicTargetGainDb{};
    std::atomic<float>                        atomicTargetAutoGainDb     { 0.0f };
    std::atomic<float>                        atomicTargetLoudnessTrimDb { 0.0f };
    std::atomic<float>                        atomicLimiterCeilingLin    { 0.87096f }; // -1.2 dBTP
    std::atomic<float>                        atomicLimiterGrDb          { 0.0f };

    // --- Stato thread di analisi (toccato SOLO da processPreEqSamples / solveTargetCurve) ---
    juce::dsp::FFT      fft { kFftOrder };
    std::vector<float>  hannWindow;
    std::vector<float>  ringL;
    std::vector<float>  ringR;
    std::vector<float>  fftWorkspace;
    std::vector<double> frameBinPower;
    int      ringWriteIdx     = 0;
    int      hopCounter       = 0;
    uint64_t totalSamplesSeen = 0;

    std::vector<SpectrumBucket> buckets;
    uint64_t                    learnedFrames  = 0;
    double                      learnedSeconds = 0.0;

    std::array<double, kNumBands> solverRawGainsDb{};
    std::array<double, kNumBands> smoothedGainsDb{};
    double                        smoothedAutoGainDb     = 0.0;
    double                        eqKWeightShiftDb       = 0.0;
    double                        slowFeedbackTrimDb     = 0.0;
    double                        smoothedLoudnessTrimDb = 0.0;
    double                        dynTickAccumSec        = 0.0;
    double                        dynBlockPeakMaxLin     = 0.0;
    double                        mixPeakEmaDb           = -24.0;

    // Copia protetta per lettura snapshot / salvataggio XML fuori dal thread audio
    mutable juce::SpinLock        curveReadLock;
    std::array<double, kNumBands> publishedGainsDb{};
    double                        publishedAutoGainDb     = 0.0;
    double                        publishedLoudnessTrimDb = 0.0;
    double                        publishedLearnedSec     = 0.0;
    bool                          publishedSpectrumValid  = false;
    std::array<float, kCurvePoints> publishedPreOctPower{};
};

} // namespace plf
