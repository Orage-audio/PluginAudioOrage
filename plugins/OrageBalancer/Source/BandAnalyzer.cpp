#include "BandAnalyzer.h"
#include <algorithm>
#include <cmath>

namespace plf
{

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kMinPowerFloor = 1.0e-18;
} // namespace

BandAnalyzer::BandAnalyzer()
{
    for (int i = 0; i < kFftSize; ++i)
    {
        hannWindow[static_cast<size_t>(i)] =
            static_cast<float>(0.5 * (1.0 - std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(kFftSize))));
    }
}

void BandAnalyzer::prepare(double newSampleRate, bool monoInput)
{
    sampleRate = (newSampleRate > 1000.0) ? newSampleRate : 48000.0;
    isMono = monoInput;
    reset();
}

void BandAnalyzer::reset()
{
    ringL.fill(0.0f);
    ringR.fill(0.0f);
    fftWorkspace.fill(0.0f);
    ringWriteIdx = 0;
    hopCounter   = 0;
    totalSamplesSeen = 0;

    for (auto& f : frameRing)
        f = BandEnergyFrame{};
    frameWriteIdx = 0;
    totalFrames   = 0;
    totalSinceReset = BandEnergyFrame{};

    dropNoAirSeconds = 0.0;
    dropNoAirLatched = false;
}

void BandAnalyzer::processSamples(const float* left,
                                  const float* right,
                                  int numSamples,
                                  double shortTermLufs,
                                  const TargetSettings& settings)
{
    if (left == nullptr || numSamples <= 0)
        return;

    const float* chR = (isMono || right == nullptr) ? left : right;

    for (int i = 0; i < numSamples; ++i)
    {
        ringL[static_cast<size_t>(ringWriteIdx)] = left[i];
        ringR[static_cast<size_t>(ringWriteIdx)] = isMono ? 0.0f : chR[i];
        ringWriteIdx = (ringWriteIdx + 1) % kFftSize;
        ++totalSamplesSeen;

        if (++hopCounter >= kHopSize)
        {
            hopCounter = 0;
            // Elabora il frame FFT appena abbiamo almeno un blocco completo o al primo hop significativo
            if (totalSamplesSeen >= static_cast<uint64_t>(kHopSize))
                computeFftFrame(shortTermLufs, settings);
        }
    }
}

void BandAnalyzer::computeFftFrame(double shortTermLufs, const TargetSettings& settings)
{
    auto accumulateChannelFft = [&](const std::array<float, kFftSize>& ring, bool addToBins)
    {
        fftWorkspace.fill(0.0f);
        for (int n = 0; n < kFftSize; ++n)
        {
            const int srcIdx = (ringWriteIdx + n) % kFftSize;
            fftWorkspace[static_cast<size_t>(n)] = ring[static_cast<size_t>(srcIdx)] * hannWindow[static_cast<size_t>(n)];
        }
        fft.performRealOnlyForwardTransform(fftWorkspace.data(), true);
        (void) addToBins;
    };

    BandEnergyFrame frame{};
    const double binHz = sampleRate / static_cast<double>(kFftSize);
    const int numBins  = kFftSize / 2;

    auto addSpectrumToFrame = [&]()
    {
        for (int k = 1; k <= numBins; ++k)
        {
            const double freq = static_cast<double>(k) * binHz;
            if (freq < 20.0)
                continue;

            const double re = static_cast<double>(fftWorkspace[static_cast<size_t>(2 * k)]);
            const double im = static_cast<double>(fftWorkspace[static_cast<size_t>(2 * k + 1)]);
            // I bin interni (1..N/2-1) hanno energia speculare doppia nello spettro reale
            const double weight = (k == numBins) ? 1.0 : 2.0;
            const double p = weight * (re * re + im * im);

            if (freq < 60.0)
                frame.sub += p;
            else if (freq < 250.0)
                frame.bassi += p;
            else if (freq < 500.0)
                frame.lowMid += p;
            else if (freq < 2000.0)
                frame.medi += p;
            else
                frame.aria += p;

            if (freq >= 8000.0)
                frame.ariaAlta += p;
        }
    };

    accumulateChannelFft(ringL, false);
    addSpectrumToFrame();

    if (!isMono)
    {
        accumulateChannelFft(ringR, true);
        addSpectrumToFrame();
    }

    frameRing[static_cast<size_t>(frameWriteIdx)] = frame;
    frameWriteIdx = (frameWriteIdx + 1) % kMaxFrames;
    ++totalFrames;

    totalSinceReset.sub      += frame.sub;
    totalSinceReset.bassi    += frame.bassi;
    totalSinceReset.lowMid   += frame.lowMid;
    totalSinceReset.medi     += frame.medi;
    totalSinceReset.aria     += frame.aria;
    totalSinceReset.ariaAlta += frame.ariaAlta;

    // Verifica regola "drop senza aria" sulla finestra selezionata
    const double frameSec = static_cast<double>(kHopSize) / sampleRate;
    const BandEnergyFrame winSum = accumulateWindow(settings.window);
    const double totalWinPower = winSum.sub + winSum.bassi + winSum.lowMid + winSum.medi + winSum.aria;

    if (totalWinPower > kMinPowerFloor && std::isfinite(shortTermLufs) && shortTermLufs > settings.dropNoAirLufs)
    {
        const double ariaPct = 100.0 * (winSum.aria / totalWinPower);
        if (ariaPct < settings.ariaRedMin)
        {
            dropNoAirSeconds += frameSec;
            if (dropNoAirSeconds >= settings.dropNoAirSeconds)
                dropNoAirLatched = true;
        }
        else
        {
            dropNoAirSeconds = 0.0;
        }
    }
    else
    {
        dropNoAirSeconds = 0.0;
    }
}

BandAnalyzer::BandEnergyFrame BandAnalyzer::accumulateWindow(IntegrationWindow window) const
{
    if (window == IntegrationWindow::SinceReset)
        return totalSinceReset;

    const double windowSec = (window == IntegrationWindow::Sec3) ? 3.0 : 10.0;
    const double frameSec  = static_cast<double>(kHopSize) / sampleRate;
    const int wantedFrames = juce::jlimit(1, kMaxFrames, static_cast<int>(std::llround(windowSec / frameSec)));
    const int count        = static_cast<int>(std::min<uint64_t>(totalFrames, static_cast<uint64_t>(wantedFrames)));

    BandEnergyFrame sum{};
    for (int k = 1; k <= count; ++k)
    {
        const int idx = (frameWriteIdx - k + kMaxFrames) % kMaxFrames;
        const auto& f = frameRing[static_cast<size_t>(idx)];
        sum.sub      += f.sub;
        sum.bassi    += f.bassi;
        sum.lowMid   += f.lowMid;
        sum.medi     += f.medi;
        sum.aria     += f.aria;
        sum.ariaAlta += f.ariaAlta;
    }
    return sum;
}

void BandAnalyzer::writeToSnapshot(AnalysisSnapshot& out, IntegrationWindow window) const
{
    const BandEnergyFrame sum = accumulateWindow(window);
    const double totalPower   = sum.sub + sum.bassi + sum.lowMid + sum.medi + sum.aria;

    out.dropNoAirLatched = dropNoAirLatched;

    if (totalPower <= kMinPowerFloor || totalFrames == 0)
    {
        out.subPct      = 0.0;
        out.bassiPct    = 0.0;
        out.under250Pct = 0.0;
        out.lowMidPct   = 0.0;
        out.mediPct     = 0.0;
        out.ariaPct     = 0.0;
        out.ariaAltaPct = 0.0;
        out.bandsValid  = false;
        return;
    }

    const double invTotal = 100.0 / totalPower;
    out.subPct      = sum.sub * invTotal;
    out.bassiPct    = sum.bassi * invTotal;
    out.under250Pct = out.subPct + out.bassiPct;
    out.lowMidPct   = sum.lowMid * invTotal;
    out.mediPct     = sum.medi * invTotal;
    out.ariaPct     = sum.aria * invTotal;
    out.ariaAltaPct = sum.ariaAlta * invTotal;
    out.bandsValid  = true;
}

} // namespace plf
