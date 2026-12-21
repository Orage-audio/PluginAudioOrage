#include "StereoAnalyzer.h"
#include <algorithm>
#include <cmath>

namespace plf
{

namespace
{
constexpr double kStereoEnergyFloor = 1.0e-12;
} // namespace

void StereoAnalyzer::prepare(double newSampleRate, bool monoInput)
{
    sampleRate = (newSampleRate > 1000.0) ? newSampleRate : 48000.0;
    isMono = monoInput;
    hopSamples = std::max(1, static_cast<int>(std::llround(0.1 * sampleRate)));
    reset();
}

void StereoAnalyzer::reset()
{
    hopCounter = 0;
    curAccum   = StereoBlock{};
    for (auto& b : ring)
        b = StereoBlock{};
    ringWriteIdx   = 0;
    totalSubBlocks = 0;
    totalSinceReset = StereoBlock{};

    currentCorr1s      = 1.0;
    negCorrSeconds     = 0.0;
    monoWarningActive  = false;
    monoWarningLatched = false;
}

void StereoAnalyzer::processSamples(const float* left,
                                    const float* right,
                                    int numSamples,
                                    const TargetSettings& settings)
{
    if (left == nullptr || numSamples <= 0)
        return;

    const float* chR = (isMono || right == nullptr) ? left : right;

    for (int i = 0; i < numSamples; ++i)
    {
        const double l = static_cast<double>(left[i]);
        const double r = isMono ? l : static_cast<double>(chR[i]);

        const double m = 0.5 * (l + r);
        const double s = 0.5 * (l - r);

        curAccum.sumLR += l * r;
        curAccum.sumL2 += l * l;
        curAccum.sumR2 += r * r;
        curAccum.sumM2 += m * m;
        curAccum.sumS2 += s * s;

        if (++hopCounter >= hopSamples)
            commitSubBlock(settings);
    }
}

void StereoAnalyzer::commitSubBlock(const TargetSettings& settings)
{
    ring[static_cast<size_t>(ringWriteIdx)] = curAccum;
    ringWriteIdx = (ringWriteIdx + 1) % kMaxSubBlocks;
    ++totalSubBlocks;

    totalSinceReset.sumLR += curAccum.sumLR;
    totalSinceReset.sumL2 += curAccum.sumL2;
    totalSinceReset.sumR2 += curAccum.sumR2;
    totalSinceReset.sumM2 += curAccum.sumM2;
    totalSinceReset.sumS2 += curAccum.sumS2;

    const double blockEnergy = curAccum.sumL2 + curAccum.sumR2;
    curAccum = StereoBlock{};
    hopCounter = 0;

    if (isMono)
    {
        currentCorr1s     = 1.0;
        negCorrSeconds    = 0.0;
        monoWarningActive = false;
        return;
    }

    // Correlazione smussata su ~1 secondo (10 sotto-blocchi da 100 ms)
    const StereoBlock blk1s = sumLastBlocks(10);
    currentCorr1s = computeCorrelation(blk1s);

    // Verifica avviso compatibilità mono (correlazione < 0 sostenuta su segnale attivo)
    const bool signalPresent = (blockEnergy / static_cast<double>(hopSamples)) > kStereoEnergyFloor;
    if (signalPresent && currentCorr1s < 0.0)
    {
        negCorrSeconds += 0.1;
        if (negCorrSeconds >= settings.monoWarnSeconds)
        {
            monoWarningActive  = true;
            monoWarningLatched = true;
        }
    }
    else
    {
        negCorrSeconds    = 0.0;
        monoWarningActive = false;
    }
}

StereoAnalyzer::StereoBlock StereoAnalyzer::sumLastBlocks(int numBlocks) const noexcept
{
    const int count = static_cast<int>(std::min<uint64_t>(totalSubBlocks, static_cast<uint64_t>(numBlocks)));
    StereoBlock s{};
    for (int k = 1; k <= count; ++k)
    {
        const int idx = (ringWriteIdx - k + kMaxSubBlocks) % kMaxSubBlocks;
        const auto& b = ring[static_cast<size_t>(idx)];
        s.sumLR += b.sumLR;
        s.sumL2 += b.sumL2;
        s.sumR2 += b.sumR2;
        s.sumM2 += b.sumM2;
        s.sumS2 += b.sumS2;
    }
    return s;
}

double StereoAnalyzer::computeCorrelation(const StereoBlock& b) noexcept
{
    const double denom = std::sqrt(b.sumL2 * b.sumR2);
    if (denom <= kStereoEnergyFloor)
        return 1.0; // Silenzio o mono degenere: neutro a +1
    return juce::jlimit(-1.0, 1.0, b.sumLR / denom);
}

double StereoAnalyzer::computeSidePct(const StereoBlock& b) noexcept
{
    const double total = b.sumM2 + b.sumS2;
    if (total <= kStereoEnergyFloor)
        return 0.0;
    return juce::jlimit(0.0, 100.0, 100.0 * (b.sumS2 / total));
}

void StereoAnalyzer::writeToSnapshot(AnalysisSnapshot& out, IntegrationWindow window) const
{
    if (isMono)
    {
        out.correlation1s       = 1.0;
        out.correlationWindowed = 1.0;
        out.sidePctWindowed     = 0.0;
        out.monoWarningActive   = false;
        out.monoWarningLatched  = false;
        return;
    }

    StereoBlock winBlk{};
    if (window == IntegrationWindow::SinceReset)
        winBlk = totalSinceReset;
    else if (window == IntegrationWindow::Sec3)
        winBlk = sumLastBlocks(30);
    else
        winBlk = sumLastBlocks(100);

    out.correlation1s       = currentCorr1s;
    out.correlationWindowed = computeCorrelation(winBlk);
    out.sidePctWindowed     = computeSidePct(winBlk);
    out.monoWarningActive   = monoWarningActive;
    out.monoWarningLatched  = monoWarningLatched;
}

} // namespace plf
