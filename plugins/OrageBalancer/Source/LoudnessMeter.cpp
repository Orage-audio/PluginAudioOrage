#include "LoudnessMeter.h"
#include <algorithm>
#include <cmath>

namespace plf
{

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kEnergyFloor = 1.0e-12; // Sotto -120 LUFS consideriamo silenzio assoluto (-inf)
} // namespace

void LoudnessMeter::prepare(double newSampleRate, bool monoInput)
{
    sampleRate = (newSampleRate > 1000.0) ? newSampleRate : 48000.0;
    isMono = monoInput;
    hopSamples = std::max(1, static_cast<int>(std::llround(0.1 * sampleRate)));
    computeKWeightingCoefficients();
    reset();
}

void LoudnessMeter::computeKWeightingCoefficients()
{
    // Stadio 1: Filtro High-Shelf (modellazione acustica della testa secondo ITU-R BS.1770-4)
    {
        constexpr double f0 = 1681.974450955533;
        constexpr double G  = 3.999843853973347;
        constexpr double Q  = 0.7071752369554196;

        const double K  = std::tan(kPi * std::min(f0, 0.45 * sampleRate) / sampleRate);
        const double Vh = std::pow(10.0, G / 20.0);
        const double Vb = std::pow(Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;

        shelfL.b0 = (Vh + Vb * K / Q + K * K) / a0;
        shelfL.b1 = 2.0 * (K * K - Vh) / a0;
        shelfL.b2 = (Vh - Vb * K / Q + K * K) / a0;
        shelfL.a1 = 2.0 * (K * K - 1.0) / a0;
        shelfL.a2 = (1.0 - K / Q + K * K) / a0;

        shelfR = shelfL;
    }

    // Stadio 2: Filtro RLB High-Pass (ponderazione basse frequenze ITU-R BS.1770-4)
    {
        constexpr double f0 = 38.13547087602444;
        constexpr double Q  = 0.5003270373238773;

        const double K  = std::tan(kPi * std::min(f0, 0.45 * sampleRate) / sampleRate);
        const double a0 = 1.0 + K / Q + K * K;

        hpfL.b0 = 1.0 / a0;
        hpfL.b1 = -2.0 / a0;
        hpfL.b2 = 1.0 / a0;
        hpfL.a1 = 2.0 * (K * K - 1.0) / a0;
        hpfL.a2 = (1.0 - K / Q + K * K) / a0;

        hpfR = hpfL;
    }
}

void LoudnessMeter::reset()
{
    shelfL.reset();
    shelfR.reset();
    hpfL.reset();
    hpfR.reset();

    hopCounter = 0;
    accumL2 = 0.0;
    accumR2 = 0.0;

    subBlocks.fill(0.0);
    subBlockWriteIdx = 0;
    totalSubBlocks = 0;

    for (auto& bin : intHist)
    {
        bin.count = 0;
        bin.sumZ  = 0.0;
    }
    lraHist.fill(0);
    totalLraBlocks = 0;

    stHistory.fill(-std::numeric_limits<float>::infinity());
    stHistoryWriteIdx = 0;

    currentMomentaryLufs  = -std::numeric_limits<double>::infinity();
    currentShortTermLufs  = -std::numeric_limits<double>::infinity();
    currentIntegratedLufs = -std::numeric_limits<double>::infinity();
    currentLraLu          = 0.0;
    shortTermMin          = std::numeric_limits<double>::infinity();
    shortTermMax          = -std::numeric_limits<double>::infinity();
    activeAudioSeconds    = 0.0;
    elapsedSeconds        = 0.0;
}

double LoudnessMeter::energyToLufs(double z) noexcept
{
    if (z <= kEnergyFloor)
        return -std::numeric_limits<double>::infinity();

    return -0.691 + 10.0 * std::log10(z);
}

void LoudnessMeter::processSamples(const float* left, const float* right, int numSamples)
{
    if (left == nullptr || numSamples <= 0)
        return;

    const float* chR = (isMono || right == nullptr) ? left : right;

    for (int i = 0; i < numSamples; ++i)
    {
        const double lFiltered = hpfL.process(shelfL.process(static_cast<double>(left[i])));
        accumL2 += lFiltered * lFiltered;

        if (!isMono)
        {
            const double rFiltered = hpfR.process(shelfR.process(static_cast<double>(chR[i])));
            accumR2 += rFiltered * rFiltered;
        }

        if (++hopCounter >= hopSamples)
            commitSubBlock();
    }
}

void LoudnessMeter::commitSubBlock()
{
    const double invHop = 1.0 / static_cast<double>(hopSamples);
    // Per stereo: G_L = G_R = 1.0; per mono: singolo canale
    const double z100ms = isMono ? (accumL2 * invHop) : ((accumL2 + accumR2) * invHop);

    accumL2 = 0.0;
    accumR2 = 0.0;
    hopCounter = 0;

    subBlocks[static_cast<size_t>(subBlockWriteIdx)] = z100ms;
    subBlockWriteIdx = (subBlockWriteIdx + 1) % kShortTermBlocks;
    ++totalSubBlocks;
    elapsedSeconds += 0.1;

    // 1. Momentary LUFS (400 ms = ultimi 4 sotto-blocchi da 100 ms)
    if (totalSubBlocks >= static_cast<uint64_t>(kMomentaryBlocks))
    {
        double sumM = 0.0;
        for (int k = 1; k <= kMomentaryBlocks; ++k)
        {
            const int idx = (subBlockWriteIdx - k + kShortTermBlocks) % kShortTermBlocks;
            sumM += subBlocks[static_cast<size_t>(idx)];
        }
        const double zM = sumM / static_cast<double>(kMomentaryBlocks);
        currentMomentaryLufs = energyToLufs(zM);

        // Aggiunge il blocco da 400 ms all'istogramma Integrated se supera il gate assoluto (-70 LUFS)
        if (std::isfinite(currentMomentaryLufs) && currentMomentaryLufs >= kIntHistMinLu)
        {
            activeAudioSeconds += 0.1;
            const int binIdx = juce::jlimit(
                0,
                kIntHistBins - 1,
                static_cast<int>(std::floor((currentMomentaryLufs - kIntHistMinLu) / kIntHistStepLu)));
            intHist[static_cast<size_t>(binIdx)].count += 1;
            intHist[static_cast<size_t>(binIdx)].sumZ  += zM;
        }
    }
    else
    {
        // Nei primissimi 300 ms usa la media disponibile per evitare scatti
        double sumM = 0.0;
        const int count = static_cast<int>(totalSubBlocks);
        for (int k = 1; k <= count; ++k)
        {
            const int idx = (subBlockWriteIdx - k + kShortTermBlocks) % kShortTermBlocks;
            sumM += subBlocks[static_cast<size_t>(idx)];
        }
        currentMomentaryLufs = energyToLufs(sumM / static_cast<double>(std::max(1, count)));
    }

    // 2. Short-Term LUFS (3.0 s = ultimi 30 sotto-blocchi da 100 ms)
    const int stCount = static_cast<int>(std::min<uint64_t>(totalSubBlocks, static_cast<uint64_t>(kShortTermBlocks)));
    if (stCount > 0)
    {
        double sumS = 0.0;
        for (int k = 1; k <= stCount; ++k)
        {
            const int idx = (subBlockWriteIdx - k + kShortTermBlocks) % kShortTermBlocks;
            sumS += subBlocks[static_cast<size_t>(idx)];
        }
        const double zS = sumS / static_cast<double>(stCount);
        currentShortTermLufs = energyToLufs(zS);

        // Registra nello storico a 60 s
        stHistory[static_cast<size_t>(stHistoryWriteIdx)] = static_cast<float>(currentShortTermLufs);
        stHistoryWriteIdx = (stHistoryWriteIdx + 1) % AnalysisSnapshot::kHistoryPoints;

        // Aggiorna min/max e istogramma LRA solo dopo una finestra piena da 3 s e sopra -70 LUFS
        if (totalSubBlocks >= static_cast<uint64_t>(kShortTermBlocks) &&
            std::isfinite(currentShortTermLufs) &&
            currentShortTermLufs >= kLraHistMinLu)
        {
            if (currentShortTermLufs < shortTermMin) shortTermMin = currentShortTermLufs;
            if (currentShortTermLufs > shortTermMax) shortTermMax = currentShortTermLufs;

            const int lraBin = juce::jlimit(
                0,
                kLraHistBins - 1,
                static_cast<int>(std::floor((currentShortTermLufs - kLraHistMinLu) / kLraHistStepLu)));
            lraHist[static_cast<size_t>(lraBin)] += 1;
            ++totalLraBlocks;
        }
    }

    updateIntegratedAndLra();
}

void LoudnessMeter::updateIntegratedAndLra()
{
    // --- Integrated LUFS con doppio gate (assoluto -70 LUFS + relativo -10 LU) ---
    uint64_t totalCount = 0;
    double   totalSumZ  = 0.0;
    for (const auto& bin : intHist)
    {
        totalCount += bin.count;
        totalSumZ  += bin.sumZ;
    }

    if (totalCount == 0)
    {
        currentIntegratedLufs = -std::numeric_limits<double>::infinity();
    }
    else
    {
        const double ungatedLu  = energyToLufs(totalSumZ / static_cast<double>(totalCount));
        const double relGateLu  = ungatedLu - 10.0;
        const int    startBin   = std::max(0, static_cast<int>(std::floor((relGateLu - kIntHistMinLu) / kIntHistStepLu)));

        uint64_t gatedCount = 0;
        double   gatedSumZ  = 0.0;
        for (int b = startBin; b < kIntHistBins; ++b)
        {
            const auto& bin = intHist[static_cast<size_t>(b)];
            if (bin.count == 0)
                continue;
            const double binCenterLu = kIntHistMinLu + (static_cast<double>(b) + 0.5) * kIntHistStepLu;
            if (binCenterLu >= relGateLu)
            {
                gatedCount += bin.count;
                gatedSumZ  += bin.sumZ;
            }
        }

        if (gatedCount > 0)
            currentIntegratedLufs = energyToLufs(gatedSumZ / static_cast<double>(gatedCount));
        else
            currentIntegratedLufs = -std::numeric_limits<double>::infinity();
    }

    // --- Loudness Range (LRA, EBU Tech 3342: percentili 10° e 95° dopo gate -20 LU) ---
    if (totalLraBlocks < 2)
    {
        currentLraLu = 0.0;
        return;
    }

    // Potenza media dei blocchi Short-Term sopra -70 LUFS
    double sumLraZ = 0.0;
    for (int b = 0; b < kLraHistBins; ++b)
    {
        const uint64_t c = lraHist[static_cast<size_t>(b)];
        if (c == 0)
            continue;
        const double lu = kLraHistMinLu + (static_cast<double>(b) + 0.5) * kLraHistStepLu;
        const double z  = std::pow(10.0, (lu + 0.691) / 10.0);
        sumLraZ += z * static_cast<double>(c);
    }

    const double lraUngatedLu = energyToLufs(sumLraZ / static_cast<double>(totalLraBlocks));
    const double lraRelGateLu = lraUngatedLu - 20.0;
    const int    lraStartBin  = std::max(0, static_cast<int>(std::floor((lraRelGateLu - kLraHistMinLu) / kLraHistStepLu)));

    uint64_t gatedLraCount = 0;
    for (int b = lraStartBin; b < kLraHistBins; ++b)
    {
        const double binLu = kLraHistMinLu + (static_cast<double>(b) + 0.5) * kLraHistStepLu;
        if (binLu >= lraRelGateLu)
            gatedLraCount += lraHist[static_cast<size_t>(b)];
    }

    if (gatedLraCount < 2)
    {
        currentLraLu = 0.0;
        return;
    }

    const double p10Target = 0.10 * static_cast<double>(gatedLraCount);
    const double p95Target = 0.95 * static_cast<double>(gatedLraCount);
    double p10Lu = 0.0;
    double p95Lu = 0.0;
    bool   gotP10 = false;
    bool   gotP95 = false;

    uint64_t running = 0;
    for (int b = lraStartBin; b < kLraHistBins; ++b)
    {
        const double binLu = kLraHistMinLu + (static_cast<double>(b) + 0.5) * kLraHistStepLu;
        if (binLu < lraRelGateLu)
            continue;

        running += lraHist[static_cast<size_t>(b)];
        if (!gotP10 && static_cast<double>(running) >= p10Target)
        {
            p10Lu = binLu;
            gotP10 = true;
        }
        if (!gotP95 && static_cast<double>(running) >= p95Target)
        {
            p95Lu = binLu;
            gotP95 = true;
            break;
        }
    }

    currentLraLu = (gotP10 && gotP95) ? std::max(0.0, p95Lu - p10Lu) : 0.0;
}

void LoudnessMeter::writeToSnapshot(AnalysisSnapshot& out) const
{
    out.elapsedSeconds     = elapsedSeconds;
    out.activeAudioSeconds = activeAudioSeconds;
    out.sampleRate         = sampleRate;
    out.isMonoInput        = isMono;
    out.momentaryLufs      = currentMomentaryLufs;
    out.shortTermLufs      = currentShortTermLufs;
    out.integratedLufs     = currentIntegratedLufs;
    out.lraLu              = currentLraLu;
    out.shortTermMin       = shortTermMin;
    out.shortTermMax       = shortTermMax;

    // Copia lo storico in ordine cronologico (0 = -60 s, 599 = adesso)
    for (int i = 0; i < AnalysisSnapshot::kHistoryPoints; ++i)
    {
        const int srcIdx = (stHistoryWriteIdx + i) % AnalysisSnapshot::kHistoryPoints;
        out.shortTermHistory[static_cast<size_t>(i)] = stHistory[static_cast<size_t>(srcIdx)];
    }
}

} // namespace plf
