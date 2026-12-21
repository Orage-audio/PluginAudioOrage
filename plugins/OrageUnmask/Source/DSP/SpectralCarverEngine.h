#pragma once
#include "BiquadFilter.h"
#include "EnvelopeFollower.h"
#include <array>
#include <atomic>
#include <algorithm>

namespace orage_unmask
{

struct TelemetryData
{
    std::array<float, 4> bandCutsDb { 0.0f, 0.0f, 0.0f, 0.0f };
    std::array<float, 4> bandFreqs { 280.0f, 720.0f, 2200.0f, 4800.0f };
    float maxHeadroomGainedDb { 0.0f };
    float sidechainRmsDb { -100.0f };
    float backgroundRmsDb { -100.0f };
    bool isSidechainActive { false };
    bool isTransientProtected { false };
    int activeConflictsCount { 0 };
};

class SpectralCarverEngine
{
public:
    static constexpr int NumBands = 4;
    static constexpr int ProbesPerBand = 3;

    SpectralCarverEngine()
    {
        // 4 Dynamic Macro-Zones
        bandCenterFreqs[0] = 280.0f;  // Zone 1: Low-Mid (140 - 420 Hz)
        bandCenterFreqs[1] = 720.0f;  // Zone 2: Mid-Body (450 - 1400 Hz)
        bandCenterFreqs[2] = 2200.0f; // Zone 3: Vocal Clarity & Formant (1.4 - 4.2 kHz)
        bandCenterFreqs[3] = 4800.0f; // Zone 4: Presence & Sibilance (4.2 - 12 kHz)

        bandQs[0] = 2.2f;
        bandQs[1] = 2.4f;
        bandQs[2] = 2.5f;
        bandQs[3] = 2.2f;

        // Sub-probe anchor frequencies for adaptive spectral tracking
        probeFreqs[0] = { 180.0f, 280.0f, 380.0f };
        probeFreqs[1] = { 550.0f, 800.0f, 1200.0f };
        probeFreqs[2] = { 1600.0f, 2400.0f, 3600.0f };
        probeFreqs[3] = { 4600.0f, 6800.0f, 9500.0f };
    }

    void prepare(float newSampleRate, int /*samplesPerBlock*/)
    {
        sampleRate = std::max(8000.0f, newSampleRate);

        scHpFilterL.setSampleRate(sampleRate);
        scHpFilterR.setSampleRate(sampleRate);
        scHpFilterL.configureHighPass(scHpFreq);
        scHpFilterR.configureHighPass(scHpFreq);

        transientDetectorL.setSampleRate(sampleRate);
        transientDetectorR.setSampleRate(sampleRate);

        for (int b = 0; b < NumBands; ++b)
        {
            carveFilterL[b].setSampleRate(sampleRate);
            carveFilterL[b].configurePeaking(bandCenterFreqs[b], bandQs[b], 0.0f);

            carveFilterR[b].setSampleRate(sampleRate);
            carveFilterR[b].configurePeaking(bandCenterFreqs[b], bandQs[b], 0.0f);

            currentGainDb[b] = 0.0f;
            targetGainDb[b] = 0.0f;

            for (int p = 0; p < ProbesPerBand; ++p)
            {
                scProbes[b][p].setSampleRate(sampleRate);
                scProbes[b][p].configureBandPass(probeFreqs[b][p], 2.8f);

                bgProbes[b][p].setSampleRate(sampleRate);
                bgProbes[b][p].configureBandPass(probeFreqs[b][p], 2.8f);

                scProbeEnv[b][p].setSampleRate(sampleRate);
                scProbeEnv[b][p].setAttackTime(3.0f);
                scProbeEnv[b][p].setReleaseTime(releaseMs);

                bgProbeEnv[b][p].setSampleRate(sampleRate);
                bgProbeEnv[b][p].setAttackTime(6.0f);
                bgProbeEnv[b][p].setReleaseTime(releaseMs * 0.8f);
            }
        }

        reset();
    }

    void reset()
    {
        scHpFilterL.reset();
        scHpFilterR.reset();
        transientDetectorL.reset();
        transientDetectorR.reset();

        for (int b = 0; b < NumBands; ++b)
        {
            carveFilterL[b].reset();
            carveFilterR[b].reset();
            currentGainDb[b] = 0.0f;
            targetGainDb[b] = 0.0f;

            for (int p = 0; p < ProbesPerBand; ++p)
            {
                scProbes[b][p].reset();
                bgProbes[b][p].reset();
                scProbeEnv[b][p].reset();
                bgProbeEnv[b][p].reset();
            }
        }

        telemetry.store(TelemetryData{});
    }

    void setParameters(float focusPercent, float thresholdDbVal, float releaseMsVal,
                       bool transientSafeVal, float scHpFreqVal, bool bypassVal)
    {
        focus = std::clamp(focusPercent, 0.0f, 100.0f) * 0.01f;
        thresholdDb = thresholdDbVal;
        transientSafe = transientSafeVal;
        bypass = bypassVal;

        if (std::abs(releaseMs - releaseMsVal) > 1.0f)
        {
            releaseMs = releaseMsVal;
            for (int b = 0; b < NumBands; ++b)
            {
                for (int p = 0; p < ProbesPerBand; ++p)
                {
                    scProbeEnv[b][p].setReleaseTime(releaseMs);
                    bgProbeEnv[b][p].setReleaseTime(releaseMs * 0.8f);
                }
            }
        }

        if (std::abs(scHpFreq - scHpFreqVal) > 1.0f)
        {
            scHpFreq = scHpFreqVal;
            scHpFilterL.configureHighPass(scHpFreq);
            scHpFilterR.configureHighPass(scHpFreq);
        }
    }

    void process(float* const* mainChannels, int numMainChannels,
                 const float* const* scChannels, int numScChannels,
                 int numSamples)
    {
        if (numSamples <= 0 || numMainChannels <= 0)
            return;

        if (bypass)
        {
            TelemetryData tData {};
            telemetry.store(tData);
            return;
        }

        const bool hasSidechain = (scChannels != nullptr && numScChannels > 0 && scChannels[0] != nullptr);
        float* mainL = mainChannels[0];
        float* mainR = (numMainChannels > 1 && mainChannels[1] != nullptr) ? mainChannels[1] : mainChannels[0];

        const float* scL = hasSidechain ? scChannels[0] : nullptr;
        const float* scR = (hasSidechain && numScChannels > 1 && scChannels[1] != nullptr) ? scChannels[1] : scL;

        float maxCutInBlock = 0.0f;
        float scEnergySum = 0.0f;
        float bgEnergySum = 0.0f;
        float maxTransient = 0.0f;
        int activeConflicts = 0;

        for (int s = 0; s < numSamples; ++s)
        {
            float bgInL = mainL[s];
            float bgInR = mainR[s];
            float bgMono = (bgInL + bgInR) * 0.5f;

            bgEnergySum += bgMono * bgMono;

            float transL = transientDetectorL.processSample(bgInL);
            float transR = transientDetectorR.processSample(bgInR);
            float currentTransient = std::max(transL, transR);
            if (currentTransient > maxTransient)
                maxTransient = currentTransient;

            float scMono = 0.0f;
            if (hasSidechain && scL != nullptr)
            {
                float scInL = scHpFilterL.processSample(scL[s]);
                float scInR = scHpFilterR.processSample(scR[s]);
                scMono = (scInL + scInR) * 0.5f;
                scEnergySum += scMono * scMono;
            }

            if ((s & 15) == 0)
            {
                for (int b = 0; b < NumBands; ++b)
                {
                    float totalWeight = 0.0f;
                    float weightedFreqSum = 0.0f;
                    float maxScDbInBand = -100.0f;
                    float maxBgDbInBand = -100.0f;

                    for (int p = 0; p < ProbesPerBand; ++p)
                    {
                        float scFiltered = scProbes[b][p].processSample(scMono);
                        float bgFiltered = bgProbes[b][p].processSample(bgMono);

                        float scLvl = scProbeEnv[b][p].processSample(scFiltered);
                        float bgLvl = bgProbeEnv[b][p].processSample(bgFiltered);

                        float scDb = (scLvl > 0.00001f) ? (20.0f * std::log10(scLvl)) : -100.0f;
                        float bgDb = (bgLvl > 0.00001f) ? (20.0f * std::log10(bgLvl)) : -100.0f;

                        if (scDb > maxScDbInBand) maxScDbInBand = scDb;
                        if (bgDb > maxBgDbInBand) maxBgDbInBand = bgDb;

                        if (scDb > thresholdDb && bgDb > -55.0f)
                        {
                            float collision = (scDb - thresholdDb) * (bgDb + 55.0f);
                            if (collision > 0.0f)
                            {
                                totalWeight += collision;
                                weightedFreqSum += collision * probeFreqs[b][p];
                            }
                        }
                    }

                    if (totalWeight > 0.001f)
                    {
                        float targetCenterFreq = weightedFreqSum / totalWeight;
                        bandCenterFreqs[b] += 0.035f * (targetCenterFreq - bandCenterFreqs[b]);
                        carveFilterL[b].configurePeaking(bandCenterFreqs[b], bandQs[b], currentGainDb[b]);
                        carveFilterR[b].configurePeaking(bandCenterFreqs[b], bandQs[b], currentGainDb[b]);
                    }

                    float cutDb = 0.0f;
                    if (hasSidechain && maxScDbInBand > thresholdDb && maxBgDbInBand > -55.0f)
                    {
                        float delta = maxScDbInBand - thresholdDb;
                        float maxCarve = focus * 18.0f;
                        cutDb = -std::clamp(delta * 0.85f * focus, 0.0f, maxCarve);

                        if (transientSafe && currentTransient > 0.1f)
                        {
                            float protectAmount = std::min(1.0f, currentTransient * 1.25f);
                            cutDb *= (1.0f - protectAmount * 0.85f);
                        }
                    }

                    targetGainDb[b] = cutDb;
                }
            }

            for (int b = 0; b < NumBands; ++b)
            {
                currentGainDb[b] += 0.005f * (targetGainDb[b] - currentGainDb[b]);
                carveFilterL[b].setGainDb(currentGainDb[b]);
                carveFilterR[b].setGainDb(currentGainDb[b]);

                bgInL = carveFilterL[b].processSample(bgInL);
                bgInR = carveFilterR[b].processSample(bgInR);

                float absCut = std::abs(currentGainDb[b]);
                if (absCut > maxCutInBlock)
                    maxCutInBlock = absCut;

                if (absCut > 0.5f)
                    activeConflicts++;
            }

            mainL[s] = std::isfinite(bgInL) ? bgInL : 0.0f;
            if (numMainChannels > 1 && mainChannels[1] != nullptr)
                mainR[s] = std::isfinite(bgInR) ? bgInR : 0.0f;
        }

        TelemetryData tData;
        for (int b = 0; b < NumBands; ++b)
        {
            tData.bandCutsDb[b] = currentGainDb[b];
            tData.bandFreqs[b] = bandCenterFreqs[b];
        }
        tData.maxHeadroomGainedDb = maxCutInBlock;
        tData.isSidechainActive = hasSidechain && (scEnergySum > 0.000001f);
        tData.isTransientProtected = transientSafe && (maxTransient > 0.15f);
        tData.activeConflictsCount = std::min(4, activeConflicts / 16);

        float bgRms = std::sqrt(bgEnergySum / static_cast<float>(numSamples));
        float scRms = std::sqrt(scEnergySum / static_cast<float>(numSamples));
        tData.backgroundRmsDb = (bgRms > 0.00001f) ? (20.0f * std::log10(bgRms)) : -100.0f;
        tData.sidechainRmsDb = (scRms > 0.00001f) ? (20.0f * std::log10(scRms)) : -100.0f;

        telemetry.store(tData);
    }

    TelemetryData getTelemetry() const
    {
        return telemetry.load();
    }

private:
    float sampleRate { 44100.0f };
    float focus { 0.6f };
    float thresholdDb { -24.0f };
    float releaseMs { 45.0f };
    bool transientSafe { true };
    float scHpFreq { 80.0f };
    bool bypass { false };

    std::array<float, NumBands> bandCenterFreqs {};
    std::array<float, NumBands> bandQs {};
    std::array<std::array<float, ProbesPerBand>, NumBands> probeFreqs {};

    BiquadFilter scHpFilterL;
    BiquadFilter scHpFilterR;

    TransientDetector transientDetectorL;
    TransientDetector transientDetectorR;

    std::array<std::array<BiquadFilter, ProbesPerBand>, NumBands> scProbes;
    std::array<std::array<BiquadFilter, ProbesPerBand>, NumBands> bgProbes;
    std::array<std::array<EnvelopeFollower, ProbesPerBand>, NumBands> scProbeEnv;
    std::array<std::array<EnvelopeFollower, ProbesPerBand>, NumBands> bgProbeEnv;

    std::array<BiquadFilter, NumBands> carveFilterL;
    std::array<BiquadFilter, NumBands> carveFilterR;

    std::array<float, NumBands> currentGainDb {};
    std::array<float, NumBands> targetGainDb {};

    std::atomic<TelemetryData> telemetry;
};

} // namespace orage_unmask
