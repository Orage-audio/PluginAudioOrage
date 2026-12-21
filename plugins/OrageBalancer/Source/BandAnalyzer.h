#pragma once

#include "AnalysisSnapshot.h"
#include "TargetSettings.h"
#include <juce_dsp/juce_dsp.h>
#include <array>

namespace plf
{

// Analizzatore spettrale a 7 bande basato su FFT 8192 punti con finestra di Hann e overlap 75%.
// Calcola la distribuzione percentuale di potenza (SUB + BASSI + LOW-MID + MEDI + ARIA = 100%).
class BandAnalyzer
{
public:
    BandAnalyzer();

    void prepare(double newSampleRate, bool monoInput);
    void reset();

    // Elabora nuovi campioni; usa shortTermLufs e settings per il controllo "drop senza aria"
    void processSamples(const float* left,
                        const float* right,
                        int numSamples,
                        double shortTermLufs,
                        const TargetSettings& settings);

    void writeToSnapshot(AnalysisSnapshot& out, IntegrationWindow window) const;

private:
    static constexpr int kFftOrder  = 13;            // 2^13 = 8192 punti
    static constexpr int kFftSize   = 1 << kFftOrder;
    static constexpr int kHopSize   = kFftSize / 4;  // 2048 campioni (75% overlap)
    static constexpr int kMaxFrames = 512;           // > 10 s anche a 96 kHz

    struct BandEnergyFrame
    {
        double sub      = 0.0; // 20 - 60 Hz
        double bassi    = 0.0; // 60 - 250 Hz
        double lowMid   = 0.0; // 250 - 500 Hz
        double medi     = 0.0; // 500 Hz - 2 kHz
        double aria     = 0.0; // > 2 kHz
        double ariaAlta = 0.0; // > 8 kHz (sotto-banda di sola lettura)
    };

    void computeFftFrame(double shortTermLufs, const TargetSettings& settings);
    BandEnergyFrame accumulateWindow(IntegrationWindow window) const;

    double sampleRate = 48000.0;
    bool   isMono     = false;

    juce::dsp::FFT fft { kFftOrder };

    std::array<float, kFftSize>     hannWindow{};
    std::array<float, kFftSize>     ringL{};
    std::array<float, kFftSize>     ringR{};
    std::array<float, kFftSize * 2> fftWorkspace{};

    int ringWriteIdx = 0;
    int hopCounter   = 0;
    uint64_t totalSamplesSeen = 0;

    // Ring buffer dei frame energetici recenti + cumulativo dall'ultimo reset
    std::array<BandEnergyFrame, kMaxFrames> frameRing{};
    int      frameWriteIdx = 0;
    uint64_t totalFrames   = 0;
    BandEnergyFrame totalSinceReset{};

    // Tracking regola "drop senza aria"
    double dropNoAirSeconds = 0.0;
    bool   dropNoAirLatched = false;
};

} // namespace plf
