#pragma once

#include "AnalysisSnapshot.h"
#include <array>

namespace plf
{

// Misuratore True Peak con sovracampionamento 4x tramite filtro FIR polifase (12 tap x 4 fasi = 48 tap)
// conforme alle specifiche ITU-R BS.1770, più Sample Peak e tracking True Peak sui 3 secondi per il PSR.
class TruePeakMeter
{
public:
    TruePeakMeter() = default;

    void prepare(double newSampleRate, bool monoInput);
    void reset();

    void processSamples(const float* left, const float* right, int numSamples, double overThresholdDb);

    void writeToSnapshot(AnalysisSnapshot& out) const;

    double getShortTermTruePeakMaxDb() const;

private:
    static constexpr int kOversampleFactor = 4;
    static constexpr int kTapsPerPhase     = 12;
    static constexpr int kRollBlocks3s     = 30; // 30 x 100 ms = 3.0 s per PSR
    static constexpr double kMinLinear     = 1.0e-7; // -140 dB

    struct ChannelDelayLine
    {
        std::array<float, kTapsPerPhase> buf{};
        int writeIdx = 0;

        void reset()
        {
            buf.fill(0.0f);
            writeIdx = 0;
        }
    };

    void buildPolyphaseCoefficients();
    float evaluateChannelTruePeak(ChannelDelayLine& dl, float x) noexcept;
    static double linearToDb(double lin) noexcept;

    double sampleRate = 48000.0;
    bool   isMono     = false;

    // Coefficienti polifase [fase 0..3][tap 0..11]
    std::array<std::array<float, kTapsPerPhase>, kOversampleFactor> phases{};
    ChannelDelayLine delayL, delayR;

    // Decadimento morbido istantaneo + max hold dall'ultimo reset
    double releaseCoeff = 0.999;
    double tpInstLin    = 0.0;
    double tpMaxLin     = 0.0;
    double spInstLin    = 0.0;
    double spMaxLin     = 0.0;
    bool   overLatched  = false;

    // Ring buffer 3 s (blocchi da 100 ms) per calcolo PSR (True Peak 3 s - Short-Term LUFS)
    int    hopSamples = 4800;
    int    hopCounter = 0;
    double curBlockTpMaxLin = 0.0;
    std::array<double, kRollBlocks3s> roll3sTpMax{};
    int rollWriteIdx = 0;
};

} // namespace plf
