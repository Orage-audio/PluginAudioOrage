#pragma once

#include "AnalysisSnapshot.h"
#include "TargetSettings.h"
#include <array>

namespace plf
{

// Analizzatore di correlazione stereo (-1 .. +1) e rapporto Mid/Side ("Side %").
// Include il rilevamento di incompatibilità mono sostenuta (< 0 per più di 2 secondi).
class StereoAnalyzer
{
public:
    StereoAnalyzer() = default;

    void prepare(double newSampleRate, bool monoInput);
    void reset();

    void processSamples(const float* left, const float* right, int numSamples, const TargetSettings& settings);
    void writeToSnapshot(AnalysisSnapshot& out, IntegrationWindow window) const;

private:
    static constexpr int kMaxSubBlocks = 100; // 100 x 100 ms = 10.0 s

    struct StereoBlock
    {
        double sumLR = 0.0;
        double sumL2 = 0.0;
        double sumR2 = 0.0;
        double sumM2 = 0.0;
        double sumS2 = 0.0;
    };

    void commitSubBlock(const TargetSettings& settings);
    static double computeCorrelation(const StereoBlock& b) noexcept;
    static double computeSidePct(const StereoBlock& b) noexcept;
    StereoBlock sumLastBlocks(int numBlocks) const noexcept;

    double sampleRate = 48000.0;
    bool   isMono     = false;

    int         hopSamples = 4800;
    int         hopCounter = 0;
    StereoBlock curAccum{};

    std::array<StereoBlock, kMaxSubBlocks> ring{};
    int      ringWriteIdx   = 0;
    uint64_t totalSubBlocks = 0;
    StereoBlock totalSinceReset{};

    double currentCorr1s     = 1.0;
    double negCorrSeconds    = 0.0;
    bool   monoWarningActive = false;
    bool   monoWarningLatched = false;
};

} // namespace plf
