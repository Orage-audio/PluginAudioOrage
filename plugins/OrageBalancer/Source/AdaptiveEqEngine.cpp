#include "AdaptiveEqEngine.h"
#include <algorithm>
#include <cmath>

namespace plf
{

namespace
{
constexpr double kPi = 3.14159265358979323846;

struct BandSpec
{
    const char* label;
    double      freqHz;
    double      q;
    bool        isHighShelf;
};

constexpr std::array<BandSpec, AdaptiveEqEngine::kNumBands> kBandSpecs = {{
    { "SUB",      38.0,    0.80, false }, // 0: 20 - 60 Hz
    { "BASSI L",  95.0,    0.85, false }, // 1: 60 - 140 Hz
    { "BASSI H",  190.0,   0.90, false }, // 2: 140 - 250 Hz
    { "LOW-MID",  360.0,   0.95, false }, // 3: 250 - 500 Hz
    { "MEDI L",   850.0,   0.90, false }, // 4: 500 - 1200 Hz
    { "MEDI H",   1800.0,  0.90, false }, // 5: 1200 - 2500 Hz
    { "ARIA",     4200.0,  0.85, false }, // 6: 2500 - 8000 Hz
    { "ARIA A.",  10000.0, 0.70, true  }  // 7: > 8000 Hz (High Shelf)
}};

int classifyFreqToSubBand(double freqHz) noexcept
{
    if (freqHz < 60.0)   return 0;
    if (freqHz < 140.0)  return 1;
    if (freqHz < 250.0)  return 2;
    if (freqHz < 500.0)  return 3;
    if (freqHz < 1200.0) return 4;
    if (freqHz < 2500.0) return 5;
    if (freqHz < 8000.0) return 6;
    return 7;
}
} // namespace

const char* AdaptiveEqEngine::getBandLabel(int bandIndex) noexcept
{
    if (bandIndex < 0 || bandIndex >= kNumBands)
        return "";
    return kBandSpecs[static_cast<size_t>(bandIndex)].label;
}

double AdaptiveEqEngine::getBandCenterHz(int bandIndex) noexcept
{
    if (bandIndex < 0 || bandIndex >= kNumBands)
        return 1000.0;
    return kBandSpecs[static_cast<size_t>(bandIndex)].freqHz;
}

AdaptiveEqEngine::AdaptiveEqEngine()
    : hannWindow(static_cast<size_t>(kFftSize), 0.0f),
      ringL(static_cast<size_t>(kFftSize), 0.0f),
      ringR(static_cast<size_t>(kFftSize), 0.0f),
      fftWorkspace(static_cast<size_t>(kFftSize * 2), 0.0f),
      frameBinPower(static_cast<size_t>(kFftSize / 2 + 1), 0.0)
{
    for (int i = 0; i < kFftSize; ++i)
    {
        hannWindow[static_cast<size_t>(i)] =
            static_cast<float>(0.5 * (1.0 - std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(kFftSize))));
    }

    for (auto& g : atomicTargetGainDb)
        g.store(0.0f, std::memory_order_relaxed);

    buildSpectrumBuckets();
}

void AdaptiveEqEngine::prepare(double newSampleRate, bool monoInput, bool initialEqActive)
{
    sampleRate = (newSampleRate > 1000.0) ? newSampleRate : 48000.0;
    isMono     = monoInput;

    for (int b = 0; b < kNumBands; ++b)
    {
        stateL[static_cast<size_t>(b)].reset();
        stateR[static_cast<size_t>(b)].reset();
        audioCurrentGainDb[static_cast<size_t>(b)] = atomicTargetGainDb[static_cast<size_t>(b)].load(std::memory_order_relaxed);
        audioCoeffs[static_cast<size_t>(b)] = computeBandCoeffs(b, 0.0, sampleRate);
    }

    audioCurrentAutoGainDb     = 0.0f;
    audioCurrentAutoGainLin    = 1.0f;
    audioCurrentLoudnessTrimDb = 0.0f;
    audioCurrentLoudnessLin    = 1.0f;
    bypassMix                  = initialEqActive ? 1.0f : 0.0f;

    limHistL.fill(0.0);
    limHistR.fill(0.0);
    limiterGain      = 1.0;
    limiterEnvHold   = 0.0;
    limiterFastRel   = std::exp(-1.0 / (0.040 * sampleRate)); // 40 ms
    limiterSlowRel   = std::exp(-1.0 / (0.200 * sampleRate)); // 200 ms
    audioLimiterGrDb = 0.0f;
    atomicLimiterGrDb.store(0.0f, std::memory_order_relaxed);

    std::fill(ringL.begin(), ringL.end(), 0.0f);
    std::fill(ringR.begin(), ringR.end(), 0.0f);
    ringWriteIdx     = 0;
    hopCounter       = 0;
    totalSamplesSeen = 0;

    buildSpectrumBuckets();
}

void AdaptiveEqEngine::resetAll()
{
    for (int b = 0; b < kNumBands; ++b)
    {
        stateL[static_cast<size_t>(b)].reset();
        stateR[static_cast<size_t>(b)].reset();
        audioCurrentGainDb[static_cast<size_t>(b)] = 0.0f;
        audioCoeffs[static_cast<size_t>(b)] = computeBandCoeffs(b, 0.0, sampleRate);
    }
    audioCurrentAutoGainDb     = 0.0f;
    audioCurrentAutoGainLin    = 1.0f;
    audioCurrentLoudnessTrimDb = 0.0f;
    audioCurrentLoudnessLin    = 1.0f;
    bypassMix                  = 0.0f;

    limHistL.fill(0.0);
    limHistR.fill(0.0);
    limiterGain      = 1.0;
    limiterEnvHold   = 0.0;
    audioLimiterGrDb = 0.0f;
    atomicLimiterGrDb.store(0.0f, std::memory_order_relaxed);

    resetLearnedCurve();
}

void AdaptiveEqEngine::resetLearnedCurve()
{
    std::fill(ringL.begin(), ringL.end(), 0.0f);
    std::fill(ringR.begin(), ringR.end(), 0.0f);
    ringWriteIdx     = 0;
    hopCounter       = 0;
    totalSamplesSeen = 0;

    for (auto& b : buckets)
        b.avgPower = 0.0;

    learnedFrames          = 0;
    learnedSeconds         = 0.0;
    solverRawGainsDb.fill(0.0);
    smoothedGainsDb.fill(0.0);
    smoothedAutoGainDb     = 0.0;
    eqKWeightShiftDb       = 0.0;
    slowFeedbackTrimDb     = 0.0;
    smoothedLoudnessTrimDb = 0.0;
    dynTickAccumSec        = 0.0;
    dynBlockPeakMaxLin     = 0.0;
    mixPeakEmaDb           = -24.0;

    {
        const juce::SpinLock::ScopedLockType sl(curveReadLock);
        publishedSpectrumValid = false;
        publishedPreOctPower.fill(0.0f);
    }

    publishAtomicGains();
}

void AdaptiveEqEngine::reSolveForSettings(const TargetSettings& cfg)
{
    updateCeilingForSettings(cfg);
    if (learnedFrames > 0)
    {
        solveTargetCurve(cfg);
        publishAtomicGains();
    }
}

void AdaptiveEqEngine::computeTargetCorridor(const TargetSettings& cfg,
                                             std::array<float, kCurvePoints>& outCenterDb,
                                             std::array<float, kCurvePoints>& outMinDb,
                                             std::array<float, kCurvePoints>& outMaxDb) noexcept
{
    const auto& prof = getReferenceCurveProfile(cfg.referenceCurve);

    // 8 bande coerenti con AdaptiveEqEngine (20-60, 60-140, 140-250, 250-500, 500-1.2k, 1.2k-2.5k, 2.5k-8k, 8k-20k)
    static constexpr std::array<double, kNumBands> kLowHz  = { 20.0,  60.0,  140.0, 250.0, 500.0,  1200.0, 2500.0, 8000.0 };
    static constexpr std::array<double, kNumBands> kHighHz = { 60.0,  140.0, 250.0, 500.0, 1200.0, 2500.0, 8000.0, 20000.0 };
    static constexpr std::array<double, kNumBands> kLogCtr = {
        1.544068, // ~35 Hz
        1.963788, // ~92 Hz
        2.271842, // ~187 Hz
        2.549003, // ~354 Hz
        2.889302, // ~775 Hz
        3.238548, // ~1732 Hz
        3.650502, // ~4472 Hz
        4.102091  // ~12650 Hz
    };

    // Usa le soglie eventualmente personalizzate dall'utente per SUB / SOTTO 250 / ARIA
    std::array<double, kNumBands> pct = prof.bandTargetPct;
    const double subMid  = juce::jlimit(2.0, 50.0, 0.5 * (cfg.subGreenMin + cfg.subGreenMax));
    const double u250Mid = juce::jlimit(subMid + 5.0, 92.0, 0.5 * (cfg.under250GreenMin + cfg.under250GreenMax));
    const double bassSum = std::max(4.0, u250Mid - subMid);
    const double profBassSum = std::max(1.0, prof.bandTargetPct[1] + prof.bandTargetPct[2]);
    pct[0] = subMid;
    pct[1] = bassSum * (prof.bandTargetPct[1] / profBassSum);
    pct[2] = bassSum * (prof.bandTargetPct[2] / profBassSum);

    const double profHighSum = std::max(1.0, prof.bandTargetPct[3] + prof.bandTargetPct[4]
                                           + prof.bandTargetPct[5] + prof.bandTargetPct[6] + prof.bandTargetPct[7]);
    const double remHigh = std::max(4.0, 100.0 - u250Mid);
    for (int b = 3; b < kNumBands; ++b)
        pct[static_cast<size_t>(b)] = remHigh * (prof.bandTargetPct[static_cast<size_t>(b)] / profHighSum);

    std::array<double, kNumBands> anchorDb{};
    for (int b = 0; b < kNumBands; ++b)
    {
        const double octW = std::log2(kHighHz[static_cast<size_t>(b)] / kLowHz[static_cast<size_t>(b)]);
        const double pPerThirdOct = (pct[static_cast<size_t>(b)] / std::max(0.2, octW)) * (1.0 / 3.0);
        anchorDb[static_cast<size_t>(b)] = 10.0 * std::log10(std::max(1.0e-4, pPerThirdOct));
    }

    const double logMin = std::log10(20.0);
    const double logMax = std::log10(20000.0);
    double meanSum = 0.0;
    int meanCnt = 0;

    std::array<double, kCurvePoints> rawCenter{};
    std::array<double, kCurvePoints> rawTol{};

    for (int i = 0; i < kCurvePoints; ++i)
    {
        const double frac = static_cast<double>(i) / static_cast<double>(kCurvePoints - 1);
        const double logF = logMin + frac * (logMax - logMin);
        const double fHz  = std::pow(10.0, logF);

        double val = anchorDb[0];
        double tol = prof.bandTolDb[0];

        if (logF <= kLogCtr[0])
        {
            // Roll-off sub naturale sotto 35 Hz
            const double octBelow = (kLogCtr[0] - logF) / 0.30103;
            val = anchorDb[0] - octBelow * 3.5;
            tol = prof.bandTolDb[0] + octBelow * 0.8;
        }
        else if (logF >= kLogCtr[kNumBands - 1])
        {
            // Roll-off naturale sopra 12.6 kHz
            const double octAbove = (logF - kLogCtr[kNumBands - 1]) / 0.30103;
            val = anchorDb[kNumBands - 1] - octAbove * 4.5;
            tol = prof.bandTolDb[kNumBands - 1] + octAbove * 0.9;
        }
        else
        {
            for (int b = 0; b < kNumBands - 1; ++b)
            {
                if (logF >= kLogCtr[static_cast<size_t>(b)] && logF <= kLogCtr[static_cast<size_t>(b + 1)])
                {
                    const double t = (logF - kLogCtr[static_cast<size_t>(b)])
                                   / (kLogCtr[static_cast<size_t>(b + 1)] - kLogCtr[static_cast<size_t>(b)]);
                    // Cosine smoothstep interpolation for organic tonal envelope
                    const double s = 0.5 - 0.5 * std::cos(kPi * t);
                    val = anchorDb[static_cast<size_t>(b)] + s * (anchorDb[static_cast<size_t>(b + 1)] - anchorDb[static_cast<size_t>(b)]);
                    tol = prof.bandTolDb[static_cast<size_t>(b)] + s * (prof.bandTolDb[static_cast<size_t>(b + 1)] - prof.bandTolDb[static_cast<size_t>(b)]);
                    break;
                }
            }
        }

        rawCenter[static_cast<size_t>(i)] = val;
        rawTol[static_cast<size_t>(i)]    = tol;

        if (fHz >= 40.0 && fHz <= 12000.0)
        {
            meanSum += val;
            ++meanCnt;
        }
    }

    const double meanDb = (meanCnt > 0) ? (meanSum / static_cast<double>(meanCnt)) : 0.0;
    for (int i = 0; i < kCurvePoints; ++i)
    {
        const double c = rawCenter[static_cast<size_t>(i)] - meanDb;
        outCenterDb[static_cast<size_t>(i)] = static_cast<float>(c);
        outMinDb[static_cast<size_t>(i)]    = static_cast<float>(c - rawTol[static_cast<size_t>(i)]);
        outMaxDb[static_cast<size_t>(i)]    = static_cast<float>(c + rawTol[static_cast<size_t>(i)]);
    }
}

void AdaptiveEqEngine::updateCeilingForSettings(const TargetSettings& cfg) noexcept
{
    const double ceilingDb = (cfg.mode == Mode::Master)
                                 ? (cfg.truePeakGreenMax - 0.75) // -1.75 dBTP -> garantisce True Peak 4x <= -1.0 dBTP anche su transienti rapidi
                                 : (cfg.mixPeakGreenMax - 1.20); // -5.20 dBFS -> garantisce headroom verde in MIX
    atomicLimiterCeilingLin.store(static_cast<float>(std::pow(10.0, ceilingDb / 20.0)),
                                  std::memory_order_relaxed);
}

void AdaptiveEqEngine::loadSavedCurve(const std::array<double, kNumBands>& bandGainsDb,
                                      double autoGainDb,
                                      double loudnessTrimDb)
{
    smoothedGainsDb        = bandGainsDb;
    solverRawGainsDb       = bandGainsDb;
    smoothedAutoGainDb     = autoGainDb;
    smoothedLoudnessTrimDb = loudnessTrimDb;
    slowFeedbackTrimDb     = 0.0;

    bool hasNonZero = (std::abs(autoGainDb) > 1.0e-4 || std::abs(loudnessTrimDb) > 1.0e-4);
    for (double g : bandGainsDb)
    {
        if (std::abs(g) > 1.0e-4)
            hasNonZero = true;
    }
    if (hasNonZero && learnedSeconds < 15.0)
        learnedSeconds = 15.0;

    publishAtomicGains();
}

void AdaptiveEqEngine::publishAtomicGains() noexcept
{
    for (int b = 0; b < kNumBands; ++b)
        atomicTargetGainDb[static_cast<size_t>(b)].store(static_cast<float>(smoothedGainsDb[static_cast<size_t>(b)]),
                                                         std::memory_order_relaxed);
    atomicTargetAutoGainDb.store(static_cast<float>(smoothedAutoGainDb), std::memory_order_relaxed);
    atomicTargetLoudnessTrimDb.store(static_cast<float>(smoothedLoudnessTrimDb), std::memory_order_relaxed);

    const juce::SpinLock::ScopedLockType sl(curveReadLock);
    publishedGainsDb        = smoothedGainsDb;
    publishedAutoGainDb     = smoothedAutoGainDb;
    publishedLoudnessTrimDb = smoothedLoudnessTrimDb;
    publishedLearnedSec     = learnedSeconds;
}

AdaptiveEqEngine::BiquadCoeffs AdaptiveEqEngine::computeBandCoeffs(int bandIdx, double gainDb, double sr) noexcept
{
    if (std::abs(gainDb) < 1.0e-4)
        return BiquadCoeffs{};

    const auto& spec = kBandSpecs[static_cast<size_t>(bandIdx)];
    const double fc  = std::min(spec.freqHz, 0.44 * sr);
    const double w0  = 2.0 * kPi * fc / sr;
    const double cosW = std::cos(w0);
    const double sinW = std::sin(w0);
    const double A    = std::pow(10.0, gainDb / 40.0);
    const double alpha = sinW / (2.0 * spec.q);

    BiquadCoeffs c;
    if (!spec.isHighShelf)
    {
        const double a0 = 1.0 + alpha / A;
        c.b0 = (1.0 + alpha * A) / a0;
        c.b1 = (-2.0 * cosW) / a0;
        c.b2 = (1.0 - alpha * A) / a0;
        c.a1 = (-2.0 * cosW) / a0;
        c.a2 = (1.0 - alpha / A) / a0;
    }
    else
    {
        const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;
        const double a0 = (A + 1.0) - (A - 1.0) * cosW + twoSqrtAAlpha;
        c.b0 = (A * ((A + 1.0) + (A - 1.0) * cosW + twoSqrtAAlpha)) / a0;
        c.b1 = (-2.0 * A * ((A - 1.0) + (A + 1.0) * cosW)) / a0;
        c.b2 = (A * ((A + 1.0) + (A - 1.0) * cosW - twoSqrtAAlpha)) / a0;
        c.a1 = (2.0 * ((A - 1.0) - (A + 1.0) * cosW)) / a0;
        c.a2 = ((A + 1.0) - (A - 1.0) * cosW - twoSqrtAAlpha) / a0;
    }
    return c;
}

double AdaptiveEqEngine::evalBiquadMagSq(const BiquadCoeffs& c, const SpectrumBucket& b) noexcept
{
    const double numRe = c.b0 + c.b1 * b.cosW + c.b2 * b.cos2W;
    const double numIm = -(c.b1 * b.sinW + c.b2 * b.sin2W);
    const double denRe = 1.0 + c.a1 * b.cosW + c.a2 * b.cos2W;
    const double denIm = -(c.a1 * b.sinW + c.a2 * b.sin2W);
    const double den   = std::max(1.0e-24, denRe * denRe + denIm * denIm);
    return (numRe * numRe + numIm * numIm) / den;
}

double AdaptiveEqEngine::evalBiquadMagSqAtFreq(const BiquadCoeffs& c, double freqHz, double sr) noexcept
{
    const double w = 2.0 * kPi * std::min(freqHz, 0.49 * sr) / sr;
    SpectrumBucket tmp;
    tmp.cosW  = std::cos(w);
    tmp.cos2W = std::cos(2.0 * w);
    tmp.sinW  = std::sin(w);
    tmp.sin2W = std::sin(2.0 * w);
    return evalBiquadMagSq(c, tmp);
}

double AdaptiveEqEngine::evalTruePeak4xZeroLatency(const std::array<double, 4>& hist) noexcept
{
    // Interpolazione cubica di Lagrange a 4 punti sui nodi {-3, -2, -1, 0}
    // valutata nell'ultimo intervallo [-1, 0] (u = -0.75, -0.50, -0.25) -> ZERO latenza.
    const double x0 = hist[0];
    const double x1 = hist[1];
    const double x2 = hist[2];
    const double x3 = hist[3];

    const double pA = std::abs(0.0390625 * x0 - 0.2109375 * x1 + 1.0546875 * x2 + 0.1171875 * x3);
    const double pB = std::abs(0.0625    * x0 - 0.3125    * x1 + 0.9375    * x2 + 0.3125    * x3);
    const double pC = std::abs(0.0546875 * x0 - 0.2578125 * x1 + 0.59765625 * x2 + 0.60546875 * x3);

    return std::max({ std::abs(x3), pA, pB, pC });
}

void AdaptiveEqEngine::buildSpectrumBuckets()
{
    buckets.clear();
    const double binHz = sampleRate / static_cast<double>(kFftSize);
    const int    maxK  = kFftSize / 2;

    // Coefficienti K-weighting ITU-R BS.1770 per stimare lo spostamento di loudness dell'EQ
    BiquadCoeffs kShelf;
    {
        constexpr double f0 = 1681.974450955533;
        constexpr double G  = 3.999843853973347;
        constexpr double Q  = 0.7071752369554196;
        const double K  = std::tan(kPi * std::min(f0, 0.45 * sampleRate) / sampleRate);
        const double Vh = std::pow(10.0, G / 20.0);
        const double Vb = std::pow(Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        kShelf.b0 = (Vh + Vb * K / Q + K * K) / a0;
        kShelf.b1 = 2.0 * (K * K - Vh) / a0;
        kShelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
        kShelf.a1 = 2.0 * (K * K - 1.0) / a0;
        kShelf.a2 = (1.0 - K / Q + K * K) / a0;
    }

    BiquadCoeffs kHpf;
    {
        constexpr double f0 = 38.13547087602444;
        constexpr double Q  = 0.5003270373238773;
        const double K  = std::tan(kPi * std::min(f0, 0.45 * sampleRate) / sampleRate);
        const double a0 = 1.0 + K / Q + K * K;
        kHpf.b0 = 1.0 / a0;
        kHpf.b1 = -2.0 / a0;
        kHpf.b2 = 1.0 / a0;
        kHpf.a1 = 2.0 * (K * K - 1.0) / a0;
        kHpf.a2 = (1.0 - K / Q + K * K) / a0;
    }

    std::vector<std::pair<int, int>> ranges;
    for (int k = 1; k <= maxK; ++k)
    {
        const double f = static_cast<double>(k) * binHz;
        if (f < 20.0)
            continue;
        if (f <= 600.0)
        {
            ranges.emplace_back(k, k);
        }
        else
        {
            int kEnd = k;
            const double targetNext = f * 1.06;
            while (kEnd < maxK && (static_cast<double>(kEnd + 1) * binHz) < targetNext)
                ++kEnd;
            ranges.emplace_back(k, kEnd);
            k = kEnd;
        }
    }

    buckets.reserve(ranges.size());
    for (const auto& r : ranges)
    {
        const double fMid = 0.5 * (static_cast<double>(r.first + r.second)) * binHz;
        const double w    = 2.0 * kPi * std::min(fMid, 0.49 * sampleRate) / sampleRate;
        SpectrumBucket sb;
        sb.freqHz       = fMid;
        sb.cosW         = std::cos(w);
        sb.cos2W        = std::cos(2.0 * w);
        sb.sinW         = std::sin(w);
        sb.sin2W        = std::sin(2.0 * w);
        sb.kWeightMagSq = evalBiquadMagSq(kShelf, sb) * evalBiquadMagSq(kHpf, sb);
        sb.subBand      = classifyFreqToSubBand(fMid);
        sb.avgPower     = 0.0;
        buckets.push_back(sb);
    }
}

void AdaptiveEqEngine::processAudioBlock(juce::AudioBuffer<float>& buffer,
                                         bool eqActive,
                                         bool spectralActive,
                                         bool dynamicsActive,
                                         float amount01) noexcept
{
    // Pass-through rigorosamente BIT-IDENTICO quando il correttore è in bypass e la rampa è conclusa
    if (!eqActive && bypassMix <= 1.0e-5f)
        return;

    const int numSamples  = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples <= 0 || numChannels <= 0)
        return;

    const float clampedAmount = juce::jlimit(0.0f, 1.0f, amount01);
    const float rampStep      = 1.0f / static_cast<float>(std::max(1.0, 0.015 * sampleRate)); // ~15 ms

    const float gainSmoothAlpha = 1.0f - std::exp(-static_cast<float>(numSamples) / static_cast<float>(std::max(1.0, 0.060 * sampleRate)));
    for (int b = 0; b < kNumBands; ++b)
    {
        const float rawT    = spectralActive ? atomicTargetGainDb[static_cast<size_t>(b)].load(std::memory_order_relaxed) : 0.0f;
        const float targetG = rawT * clampedAmount;
        const float prevG   = audioCurrentGainDb[static_cast<size_t>(b)];
        const float nextG   = prevG + gainSmoothAlpha * (targetG - prevG);
        if (std::abs(nextG - prevG) > 0.005f)
        {
            audioCurrentGainDb[static_cast<size_t>(b)] = nextG;
            audioCoeffs[static_cast<size_t>(b)] = computeBandCoeffs(b, static_cast<double>(nextG), sampleRate);
        }
    }

    const float targetAuto = spectralActive ? (atomicTargetAutoGainDb.load(std::memory_order_relaxed) * clampedAmount) : 0.0f;
    audioCurrentAutoGainDb += gainSmoothAlpha * (targetAuto - audioCurrentAutoGainDb);
    audioCurrentAutoGainLin = std::pow(10.0f, audioCurrentAutoGainDb / 20.0f);

    const float targetLoudTrim = dynamicsActive ? (atomicTargetLoudnessTrimDb.load(std::memory_order_relaxed) * clampedAmount) : 0.0f;
    audioCurrentLoudnessTrimDb += gainSmoothAlpha * (targetLoudTrim - audioCurrentLoudnessTrimDb);
    audioCurrentLoudnessLin = std::pow(10.0f, audioCurrentLoudnessTrimDb / 20.0f);

    const double ceilingLin = static_cast<double>(atomicLimiterCeilingLin.load(std::memory_order_relaxed));
    const double headMargin = ceilingLin * 0.025; // Max asintotico ~ +0.21 dB sopra ceilingLin (-1.53 dBFS in MASTER)

    auto softCeiling = [&](double x) noexcept -> double
    {
        const double ax = std::abs(x);
        if (ax <= ceilingLin)
            return x;
        const double shaped = ceilingLin + headMargin * std::tanh((ax - ceilingLin) / headMargin);
        return (x >= 0.0) ? shaped : -shaped;
    };

    float* chL = buffer.getWritePointer(0);
    float* chR = (numChannels > 1) ? buffer.getWritePointer(1) : nullptr;

    double blockMinLimGain = 1.0;

    for (int i = 0; i < numSamples; ++i)
    {
        if (eqActive)
            bypassMix = std::min(1.0f, bypassMix + rampStep);
        else
            bypassMix = std::max(0.0f, bypassMix - rampStep);

        const float dryL = chL[i];
        double wetL = static_cast<double>(dryL);
        if (spectralActive)
        {
            for (int b = 0; b < kNumBands; ++b)
                wetL = stateL[static_cast<size_t>(b)].process(wetL, audioCoeffs[static_cast<size_t>(b)]);
            wetL *= static_cast<double>(audioCurrentAutoGainLin);
        }

        double wetR = (chR != nullptr) ? static_cast<double>(chR[i]) : wetL;
        if (chR != nullptr && spectralActive)
        {
            for (int b = 0; b < kNumBands; ++b)
                wetR = stateR[static_cast<size_t>(b)].process(wetR, audioCoeffs[static_cast<size_t>(b)]);
            wetR *= static_cast<double>(audioCurrentAutoGainLin);
        }

        if (dynamicsActive)
        {
            wetL *= static_cast<double>(audioCurrentLoudnessLin);
            wetR *= static_cast<double>(audioCurrentLoudnessLin);

            // Rilevamento picchi True-Peak zero-latency su L e R
            limHistL[0] = limHistL[1]; limHistL[1] = limHistL[2]; limHistL[2] = limHistL[3]; limHistL[3] = wetL;
            const double tpL = evalTruePeak4xZeroLatency(limHistL);

            double tpR = tpL;
            if (chR != nullptr)
            {
                limHistR[0] = limHistR[1]; limHistR[1] = limHistR[2]; limHistR[2] = limHistR[3]; limHistR[3] = wetR;
                tpR = evalTruePeak4xZeroLatency(limHistR);
            }

            const double detPeak = std::max(tpL, tpR);
            const double reqGain = (detPeak > ceilingLin) ? (ceilingLin / detPeak) : 1.0;

            // Attacco istantaneo, rilascio doppio (lento se compressione prolungata, veloce sui transienti brevi)
            if (reqGain < limiterGain)
            {
                limiterGain    = reqGain;
                limiterEnvHold = std::max(limiterEnvHold, 1.0 - reqGain);
            }
            else
            {
                limiterEnvHold *= 0.9995;
                const double rel = (limiterEnvHold > 0.15) ? limiterSlowRel : limiterFastRel;
                limiterGain = reqGain + rel * (limiterGain - reqGain);
            }

            if (limiterGain < blockMinLimGain)
                blockMinLimGain = limiterGain;

            wetL *= limiterGain;
            wetR *= limiterGain;

            // Protezione C1 morbida finale per evitare ringing di hard-clip e garantire True Peak <= -1.0 dBTP
            wetL = softCeiling(wetL);
            wetR = softCeiling(wetR);
        }

        chL[i] = dryL + bypassMix * (static_cast<float>(wetL) - dryL);
        if (chR != nullptr)
            chR[i] = chR[i] + bypassMix * (static_cast<float>(wetR) - chR[i]);
    }

    const float grNowDb = dynamicsActive ? static_cast<float>(20.0 * std::log10(std::max(1.0e-4, blockMinLimGain))) : 0.0f;
    if (grNowDb < audioLimiterGrDb)
        audioLimiterGrDb = grNowDb;
    else
        audioLimiterGrDb = grNowDb + 0.85f * (audioLimiterGrDb - grNowDb);
    atomicLimiterGrDb.store(audioLimiterGrDb, std::memory_order_relaxed);
}

void AdaptiveEqEngine::processPreEqSamples(const float* left,
                                           const float* right,
                                           int numSamples,
                                           double preEqLufs,
                                           double postEqLufs,
                                           double preEqPeakLinear,
                                           bool canLearnNow,
                                           const TargetSettings& cfg)
{
    if (left == nullptr || numSamples <= 0)
        return;

    // Aggiorna sempre il tetto del limiter in base al modo corrente e alle soglie
    updateCeilingForSettings(cfg);

    if (cfg.eqLocked || !canLearnNow)
        return;

    const float* chR = (isMono || right == nullptr) ? left : right;

    if (preEqPeakLinear > dynBlockPeakMaxLin)
        dynBlockPeakMaxLin = preEqPeakLinear;

    const double chunkSec = static_cast<double>(numSamples) / sampleRate;
    dynTickAccumSec += chunkSec;

    for (int i = 0; i < numSamples; ++i)
    {
        ringL[static_cast<size_t>(ringWriteIdx)] = left[i];
        ringR[static_cast<size_t>(ringWriteIdx)] = isMono ? 0.0f : chR[i];
        ringWriteIdx = (ringWriteIdx + 1) % kFftSize;
        ++totalSamplesSeen;

        if (++hopCounter >= kHopSize)
        {
            hopCounter = 0;
            if (totalSamplesSeen >= static_cast<uint64_t>(kFftSize) &&
                std::isfinite(preEqLufs) &&
                preEqLufs > cfg.bandGateLufs)
            {
                analyzeFftFrame(cfg);
            }
        }
    }

    // Aggiorna il controllo adattivo di Loudness / Headroom ogni ~100 ms su segnale attivo
    if (dynTickAccumSec >= 0.1)
    {
        const double dt = dynTickAccumSec;
        dynTickAccumSec = 0.0;
        const double peakHold = dynBlockPeakMaxLin;
        dynBlockPeakMaxLin = 0.0;

        if (std::isfinite(preEqLufs) && preEqLufs > cfg.bandGateLufs)
        {
            updateDynamicsTarget(preEqLufs, postEqLufs, peakHold, dt, cfg);
            publishAtomicGains();
        }
    }
}

void AdaptiveEqEngine::analyzeFftFrame(const TargetSettings& cfg)
{
    const double binHz = sampleRate / static_cast<double>(kFftSize);
    const int    maxK  = kFftSize / 2;

    std::fill(frameBinPower.begin(), frameBinPower.end(), 0.0);

    auto addFftForRing = [&](const std::vector<float>& ring)
    {
        std::fill(fftWorkspace.begin(), fftWorkspace.end(), 0.0f);
        for (int n = 0; n < kFftSize; ++n)
        {
            const int src = (ringWriteIdx + n) % kFftSize;
            fftWorkspace[static_cast<size_t>(n)] = ring[static_cast<size_t>(src)] * hannWindow[static_cast<size_t>(n)];
        }
        fft.performRealOnlyForwardTransform(fftWorkspace.data(), true);

        for (int k = 1; k <= maxK; ++k)
        {
            const double re = static_cast<double>(fftWorkspace[static_cast<size_t>(2 * k)]);
            const double im = static_cast<double>(fftWorkspace[static_cast<size_t>(2 * k + 1)]);
            const double w  = (k == maxK) ? 1.0 : 2.0;
            frameBinPower[static_cast<size_t>(k)] += w * (re * re + im * im);
        }
    };

    addFftForRing(ringL);
    if (!isMono)
        addFftForRing(ringR);

    ++learnedFrames;
    const double frameSec = static_cast<double>(kHopSize) / sampleRate;
    learnedSeconds += frameSec;
    const double windowFrames = std::max(1.0, 60.0 / frameSec);
    const double alpha        = std::max(1.0 / static_cast<double>(learnedFrames), 1.0 / windowFrames);

    size_t bucketIdx = 0;
    for (int k = 1; k <= maxK && bucketIdx < buckets.size(); ++k)
    {
        const double f = static_cast<double>(k) * binHz;
        if (f < 20.0)
            continue;

        double p = 0.0;
        if (f <= 600.0)
        {
            p = frameBinPower[static_cast<size_t>(k)];
        }
        else
        {
            int kEnd = k;
            const double targetNext = f * 1.06;
            while (kEnd < maxK && (static_cast<double>(kEnd + 1) * binHz) < targetNext)
                ++kEnd;
            for (int j = k; j <= kEnd; ++j)
                p += frameBinPower[static_cast<size_t>(j)];
            k = kEnd;
        }

        buckets[bucketIdx].avgPower += alpha * (p - buckets[bucketIdx].avgPower);
        ++bucketIdx;
    }

    solveTargetCurve(cfg);

    // Calcola spettro misurato PRE-EQ in bande da 1/3 d'ottava (constant-Q pink-weighted)
    std::array<float, kCurvePoints> octPower{};
    const double logMin = std::log10(20.0);
    const double logMax = std::log10(20000.0);
    const double halfThirdRatio = std::pow(2.0, 1.0 / 6.0); // +/- 1/6 ottava = finestra 1/3 ottava

    double sumAll = 0.0;
    for (int i = 0; i < kCurvePoints; ++i)
    {
        const double frac = static_cast<double>(i) / static_cast<double>(kCurvePoints - 1);
        const double fc   = std::pow(10.0, logMin + frac * (logMax - logMin));
        const double fLo  = fc / halfThirdRatio;
        const double fHi  = fc * halfThirdRatio;

        double pSum = 0.0;
        double nearestDist = 1.0e9;
        double nearestP = 0.0;

        for (const auto& sb : buckets)
        {
            if (sb.freqHz >= fLo && sb.freqHz <= fHi)
                pSum += sb.avgPower;

            const double d = std::abs(sb.freqHz - fc);
            if (d < nearestDist)
            {
                nearestDist = d;
                nearestP = sb.avgPower;
            }
        }

        // Alle bassissime frequenze (20-45 Hz) garantiamo almeno il bin piu vicino scalato per larghezza
        if (pSum <= 1.0e-18 && nearestP > 0.0)
        {
            const double binW = sampleRate / static_cast<double>(kFftSize);
            const double thirdW = std::max(binW, fHi - fLo);
            pSum = nearestP * (thirdW / binW);
        }

        octPower[static_cast<size_t>(i)] = static_cast<float>(pSum);
        sumAll += pSum;
    }

    {
        const juce::SpinLock::ScopedLockType sl(curveReadLock);
        publishedPreOctPower   = octPower;
        publishedSpectrumValid = (sumAll > 1.0e-16);
    }

    publishAtomicGains();
}

void AdaptiveEqEngine::solveTargetCurve(const TargetSettings& cfg)
{
    std::array<double, kNumBands> preEnergy{};
    double totalPreEnergy = 0.0;
    for (const auto& b : buckets)
    {
        preEnergy[static_cast<size_t>(b.subBand)] += b.avgPower;
        totalPreEnergy += b.avgPower;
    }

    if (totalPreEnergy <= 1.0e-18)
        return;

    const double invTot   = 100.0 / totalPreEnergy;
    const double preB1    = preEnergy[1] * invTot;
    const double preB2    = preEnergy[2] * invTot;
    const double preBassi = preB1 + preB2;
    const double preM1    = preEnergy[4] * invTot;
    const double preM2    = preEnergy[5] * invTot;
    const double preMedi  = preM1 + preM2;
    const double preA1    = preEnergy[6] * invTot;
    const double preA2    = preEnergy[7] * invTot;
    const double preAria  = preA1 + preA2;

    std::array<double, kNumBands> targetPct{};

    if (cfg.referenceCurve == ReferenceCurve::AllPurpose)
    {
        // Curvatura All-Purpose originale: conserva la risposta esatta gia calibrata
        const double subTarget   = 0.5 * (cfg.subGreenMin + cfg.subGreenMax);
        const double u250Target  = 0.5 * (cfg.under250GreenMin + cfg.under250GreenMax);
        const double bassiTarget = std::max(5.0, u250Target - subTarget);

        const double b1Ratio = (preBassi > 1.0e-6) ? juce::jlimit(0.35, 0.78, preB1 / preBassi) : 0.60;
        const double b1Target = bassiTarget * b1Ratio;
        const double b2Target = bassiTarget * (1.0 - b1Ratio);

        const double ariaFloor  = std::max(cfg.ariaGreenMin * 1.6, 3.2);
        const double ariaCeil   = 14.0;
        const double ariaTarget = (preAria < ariaFloor) ? ariaFloor : (preAria > ariaCeil ? ariaCeil : preAria);
        const double a2Ratio    = (preAria > 1.0e-6) ? juce::jlimit(0.18, 0.45, preA2 / preAria) : 0.30;
        const double a1Target   = ariaTarget * (1.0 - a2Ratio);
        const double a2Target   = ariaTarget * a2Ratio;

        const double remTarget  = std::max(4.0, 100.0 - u250Target - ariaTarget);
        const double lmTarget   = remTarget * 0.38;
        const double mediTarget = remTarget * 0.62;
        const double m1Ratio    = (preMedi > 1.0e-6) ? juce::jlimit(0.35, 0.70, preM1 / preMedi) : 0.55;
        const double m1Target   = mediTarget * m1Ratio;
        const double m2Target   = mediTarget * (1.0 - m1Ratio);

        targetPct = { subTarget, b1Target, b2Target, lmTarget, m1Target, m2Target, a1Target, a2Target };
    }
    else
    {
        // Macro-generi dedicati: segue il profilo musicale del genere selezionato rispettando
        // leggermente le micro-proporzioni naturali interne del brano
        const auto& prof = getReferenceCurveProfile(cfg.referenceCurve);
        const double subTarget   = juce::jlimit(2.0, 50.0, 0.5 * (cfg.subGreenMin + cfg.subGreenMax));
        const double u250Target  = juce::jlimit(subTarget + 5.0, 92.0, 0.5 * (cfg.under250GreenMin + cfg.under250GreenMax));
        const double bassiTarget = std::max(4.0, u250Target - subTarget);

        const double profBassSum = std::max(1.0, prof.bandTargetPct[1] + prof.bandTargetPct[2]);
        const double profB1Ratio = prof.bandTargetPct[1] / profBassSum;
        const double trackB1Ratio = (preBassi > 1.0e-6) ? juce::jlimit(0.30, 0.78, preB1 / preBassi) : profB1Ratio;
        const double b1Ratio = 0.70 * profB1Ratio + 0.30 * trackB1Ratio;

        const double profHighSum = std::max(1.0, prof.bandTargetPct[3] + prof.bandTargetPct[4]
                                               + prof.bandTargetPct[5] + prof.bandTargetPct[6] + prof.bandTargetPct[7]);
        const double remHigh = std::max(4.0, 100.0 - u250Target);

        const double lmTarget   = remHigh * (prof.bandTargetPct[3] / profHighSum);
        const double mediTarget = remHigh * ((prof.bandTargetPct[4] + prof.bandTargetPct[5]) / profHighSum);
        const double ariaTarget = remHigh * ((prof.bandTargetPct[6] + prof.bandTargetPct[7]) / profHighSum);

        const double profM1Ratio = prof.bandTargetPct[4] / std::max(0.5, prof.bandTargetPct[4] + prof.bandTargetPct[5]);
        const double trackM1Ratio = (preMedi > 1.0e-6) ? juce::jlimit(0.32, 0.72, preM1 / preMedi) : profM1Ratio;
        const double m1Ratio = 0.70 * profM1Ratio + 0.30 * trackM1Ratio;

        const double profA2Ratio = prof.bandTargetPct[7] / std::max(0.2, prof.bandTargetPct[6] + prof.bandTargetPct[7]);
        const double trackA2Ratio = (preAria > 1.0e-6) ? juce::jlimit(0.15, 0.48, preA2 / preAria) : profA2Ratio;
        const double a2Ratio = 0.70 * profA2Ratio + 0.30 * trackA2Ratio;

        targetPct = {
            subTarget,
            bassiTarget * b1Ratio,
            bassiTarget * (1.0 - b1Ratio),
            lmTarget,
            mediTarget * m1Ratio,
            mediTarget * (1.0 - m1Ratio),
            ariaTarget * (1.0 - a2Ratio),
            ariaTarget * a2Ratio
        };
    }

    std::array<double, kNumBands> gains = solverRawGainsDb;
    const double maxGain = cfg.eqMaxGainDb;

    for (int iter = 0; iter < 5; ++iter)
    {
        std::array<BiquadCoeffs, kNumBands> cList{};
        for (int b = 0; b < kNumBands; ++b)
            cList[static_cast<size_t>(b)] = computeBandCoeffs(b, gains[static_cast<size_t>(b)], sampleRate);

        std::array<double, kNumBands> predEnergy{};
        double totalPred = 0.0;
        for (const auto& sb : buckets)
        {
            double magSq = 1.0;
            for (int b = 0; b < kNumBands; ++b)
                magSq *= evalBiquadMagSq(cList[static_cast<size_t>(b)], sb);

            const double pe = sb.avgPower * magSq;
            predEnergy[static_cast<size_t>(sb.subBand)] += pe;
            totalPred += pe;
        }

        if (totalPred <= 1.0e-18)
            break;

        double meanG = 0.0;
        for (int b = 0; b < kNumBands; ++b)
        {
            const double predPct = 100.0 * (predEnergy[static_cast<size_t>(b)] / totalPred);
            const double errDb   = 10.0 * std::log10(std::max(0.05, targetPct[static_cast<size_t>(b)]) / std::max(0.05, predPct));
            const double stepGain = (b == 3 || b == 4 || b == 5) ? 0.38 : 0.55;
            gains[static_cast<size_t>(b)] = juce::jlimit(-maxGain, maxGain, gains[static_cast<size_t>(b)] + stepGain * errDb);
            meanG += gains[static_cast<size_t>(b)];
        }
        meanG /= static_cast<double>(kNumBands);

        for (int b = 0; b < kNumBands; ++b)
            gains[static_cast<size_t>(b)] = juce::jlimit(-maxGain, maxGain, gains[static_cast<size_t>(b)] - 0.35 * meanG);
    }

    solverRawGainsDb = gains;

    std::array<BiquadCoeffs, kNumBands> finalC{};
    for (int b = 0; b < kNumBands; ++b)
        finalC[static_cast<size_t>(b)] = computeBandCoeffs(b, gains[static_cast<size_t>(b)], sampleRate);

    double totalPost  = 0.0;
    double kPreTotal  = 0.0;
    double kPostTotal = 0.0;
    for (const auto& sb : buckets)
    {
        double magSq = 1.0;
        for (int b = 0; b < kNumBands; ++b)
            magSq *= evalBiquadMagSq(finalC[static_cast<size_t>(b)], sb);
        totalPost  += sb.avgPower * magSq;
        kPreTotal  += sb.avgPower * sb.kWeightMagSq;
        kPostTotal += sb.avgPower * magSq * sb.kWeightMagSq;
    }

    double rawAutoGain = 0.0;
    if (totalPost > 1.0e-18 && totalPreEnergy > 1.0e-18)
        rawAutoGain = juce::jlimit(-6.0, 6.0, 10.0 * std::log10(totalPreEnergy / totalPost));

    // Stima esatta dello spostamento K-weighted prodotto dall'EQ + Auto-Gain
    if (kPreTotal > 1.0e-18 && kPostTotal > 1.0e-18)
        eqKWeightShiftDb = 10.0 * std::log10(kPostTotal / kPreTotal) + rawAutoGain;
    else
        eqKWeightShiftDb = 0.0;

    const double confidence = juce::jlimit(0.15, 1.0, learnedSeconds / 4.0);
    const double tempAlpha  = 0.14;
    for (int b = 0; b < kNumBands; ++b)
    {
        const double targetG = gains[static_cast<size_t>(b)] * confidence;
        smoothedGainsDb[static_cast<size_t>(b)] += tempAlpha * (targetG - smoothedGainsDb[static_cast<size_t>(b)]);
    }
    smoothedAutoGainDb += tempAlpha * ((rawAutoGain * confidence) - smoothedAutoGainDb);
}

void AdaptiveEqEngine::updateDynamicsTarget(double preEqLufs,
                                            double postEqLufs,
                                            double preEqPeakLinear,
                                            double dtSec,
                                            const TargetSettings& cfg)
{
    double desiredTrimDb = 0.0;

    if (cfg.mode == Mode::Master)
    {
        const double targetLufs    = 0.5 * (cfg.lufsGreenMin + cfg.lufsGreenMax); // -12.5 LUFS
        const double eqShift       = cfg.eqSpectralEnabled ? eqKWeightShiftDb : 0.0;
        const double predPostLufs  = preEqLufs + eqShift;
        const double ffTrim        = targetLufs - predPostLufs;

        // Correzione lenta in feedback SOLO quando il correttore è attivo: compensa eventuali dB persi nel limiter
        if (cfg.eqEnabled && cfg.eqDynamicsEnabled && std::isfinite(postEqLufs) && postEqLufs > -70.0)
        {
            const double errPost = targetLufs - postEqLufs;
            const double fbAlpha = 1.0 - std::exp(-dtSec / 1.8);
            slowFeedbackTrimDb   = juce::jlimit(-5.0, 5.0, slowFeedbackTrimDb + fbAlpha * errPost);
        }
        else
        {
            slowFeedbackTrimDb = 0.0;
        }

        desiredTrimDb = juce::jlimit(-12.0, 14.0, ffTrim + slowFeedbackTrimDb);
    }
    else
    {
        // Modalità MIX: mantieni il picco attorno al centro verde (-6.5 dBFS) senza alzare il rumore di fondo
        const double peakDb = (preEqPeakLinear > 1.0e-6) ? (20.0 * std::log10(preEqPeakLinear)) : -60.0;
        if (peakDb > mixPeakEmaDb)
            mixPeakEmaDb = peakDb;
        else
            mixPeakEmaDb += (1.0 - std::exp(-dtSec / 1.5)) * (peakDb - mixPeakEmaDb);

        const double targetPeakDb = 0.5 * (cfg.mixPeakGreenMin + cfg.mixPeakGreenMax); // -6.5 dBFS
        if (mixPeakEmaDb > cfg.mixPeakGreenMax)
            desiredTrimDb = juce::jlimit(-12.0, 0.0, targetPeakDb - mixPeakEmaDb);
        else if (mixPeakEmaDb < cfg.mixPeakGreenMin - 1.5 && mixPeakEmaDb > -40.0)
            desiredTrimDb = juce::jlimit(0.0, 6.0, targetPeakDb - mixPeakEmaDb);
        else
            desiredTrimDb = 0.0;
        slowFeedbackTrimDb = 0.0;
    }

    const double confidence = juce::jlimit(0.20, 1.0, std::max(learnedSeconds, 1.0) / 3.0);
    const double alpha      = 1.0 - std::exp(-dtSec / 0.8);
    smoothedLoudnessTrimDb += alpha * ((desiredTrimDb * confidence) - smoothedLoudnessTrimDb);
}

std::array<double, AdaptiveEqEngine::kNumBands> AdaptiveEqEngine::getLearnedBandGainsDb() const
{
    const juce::SpinLock::ScopedLockType sl(curveReadLock);
    return publishedGainsDb;
}

double AdaptiveEqEngine::getLearnedAutoGainDb() const
{
    const juce::SpinLock::ScopedLockType sl(curveReadLock);
    return publishedAutoGainDb;
}

double AdaptiveEqEngine::getLearnedLoudnessTrimDb() const
{
    const juce::SpinLock::ScopedLockType sl(curveReadLock);
    return publishedLoudnessTrimDb;
}

void AdaptiveEqEngine::writeToSnapshot(AnalysisSnapshot& out, const TargetSettings& cfg) const
{
    std::array<double, kNumBands> gains{};
    double autoGain   = 0.0;
    double loudTrim   = 0.0;
    double learnedSec = 0.0;
    bool   specValid  = false;
    std::array<float, kCurvePoints> preOctPower{};
    {
        const juce::SpinLock::ScopedLockType sl(curveReadLock);
        gains       = publishedGainsDb;
        autoGain    = publishedAutoGainDb;
        loudTrim    = publishedLoudnessTrimDb;
        learnedSec  = publishedLearnedSec;
        specValid   = publishedSpectrumValid;
        preOctPower = publishedPreOctPower;
    }

    const double amount01 = juce::jlimit(0.0, 1.0, cfg.eqAmountPct / 100.0);

    out.eqEnabled         = cfg.eqEnabled;
    out.eqSpectralEnabled = cfg.eqSpectralEnabled;
    out.eqDynamicsEnabled = cfg.eqDynamicsEnabled;
    out.eqLocked          = cfg.eqLocked;
    out.eqAmountPct       = cfg.eqAmountPct;
    out.eqLearnedSeconds  = learnedSec;
    out.eqPrecisionPct    = 100.0 * (1.0 - std::exp(-learnedSec / 15.0));
    out.eqAutoGainDb      = cfg.eqSpectralEnabled ? (autoGain * amount01) : 0.0;
    out.eqLoudnessTrimDb  = cfg.eqDynamicsEnabled ? (loudTrim * amount01) : 0.0;
    out.eqLimiterGrDb     = (cfg.eqEnabled && cfg.eqDynamicsEnabled)
                                ? static_cast<double>(atomicLimiterGrDb.load(std::memory_order_relaxed))
                                : 0.0;

    std::array<BiquadCoeffs, kNumBands> coeffs{};
    for (int b = 0; b < kNumBands; ++b)
    {
        const double g = cfg.eqSpectralEnabled ? (gains[static_cast<size_t>(b)] * amount01) : 0.0;
        out.eqBandGainsDb[static_cast<size_t>(b)] = g;
        coeffs[static_cast<size_t>(b)] = computeBandCoeffs(b, g, sampleRate);
    }

    // 1. Calcola sempre il Corridoio Target del macro-genere selezionato (visibile anche a fermo!)
    computeTargetCorridor(cfg, out.targetCenterDb, out.targetMinDb, out.targetMaxDb);

    // 2. Risposta curva EQ + spettro misurato PRE-EQ e POST-EQ nello stesso spazio 0 dB-mean
    const double logMin = std::log10(20.0);
    const double logMax = std::log10(20000.0);
    std::array<double, kCurvePoints> eqMagDb{};
    std::array<double, kCurvePoints> rawPreDb{};
    std::array<double, kCurvePoints> rawPostDb{};
    double preMeanSum = 0.0, postMeanSum = 0.0;
    int meanCnt = 0;

    for (int i = 0; i < kCurvePoints; ++i)
    {
        const double frac   = static_cast<double>(i) / static_cast<double>(kCurvePoints - 1);
        const double freqHz = std::pow(10.0, logMin + frac * (logMax - logMin));

        double magSq = 1.0;
        for (int b = 0; b < kNumBands; ++b)
            magSq *= evalBiquadMagSqAtFreq(coeffs[static_cast<size_t>(b)], freqHz, sampleRate);

        const double eqDbNoAuto = 10.0 * std::log10(std::max(1.0e-6, magSq));
        eqMagDb[static_cast<size_t>(i)] = eqDbNoAuto;
        out.eqResponseDb[static_cast<size_t>(i)] = static_cast<float>(eqDbNoAuto + out.eqAutoGainDb);

        if (specValid)
        {
            const double pDb = 10.0 * std::log10(std::max(1.0e-18, static_cast<double>(preOctPower[static_cast<size_t>(i)])));
            const double postDb = (cfg.eqEnabled && cfg.eqSpectralEnabled) ? (pDb + eqDbNoAuto) : pDb;
            rawPreDb[static_cast<size_t>(i)]  = pDb;
            rawPostDb[static_cast<size_t>(i)] = postDb;

            if (freqHz >= 40.0 && freqHz <= 12000.0)
            {
                preMeanSum  += pDb;
                postMeanSum += postDb;
                ++meanCnt;
            }
        }
    }

    out.tonalSpectrumValid = specValid && (meanCnt > 0);
    if (out.tonalSpectrumValid)
    {
        const double preMean  = preMeanSum  / static_cast<double>(meanCnt);
        const double postMean = postMeanSum / static_cast<double>(meanCnt);

        int inCorridor = 0;
        int evalCount  = 0;
        for (int i = 0; i < kCurvePoints; ++i)
        {
            const double frac   = static_cast<double>(i) / static_cast<double>(kCurvePoints - 1);
            const double freqHz = std::pow(10.0, logMin + frac * (logMax - logMin));

            const float preN  = static_cast<float>(juce::jlimit(-24.0, 18.0, rawPreDb[static_cast<size_t>(i)]  - preMean));
            const float postN = static_cast<float>(juce::jlimit(-24.0, 18.0, rawPostDb[static_cast<size_t>(i)] - postMean));
            out.measuredPreDb[static_cast<size_t>(i)]  = preN;
            out.measuredPostDb[static_cast<size_t>(i)] = postN;

            if (freqHz >= 35.0 && freqHz <= 14000.0)
            {
                ++evalCount;
                if (postN >= out.targetMinDb[static_cast<size_t>(i)] && postN <= out.targetMaxDb[static_cast<size_t>(i)])
                    ++inCorridor;
            }
        }
        out.tonalMatchPct = (evalCount > 0) ? (100.0f * static_cast<float>(inCorridor) / static_cast<float>(evalCount)) : 0.0f;
    }
    else
    {
        out.tonalMatchPct = 0.0f;
        out.measuredPreDb.fill(-24.0f);
        out.measuredPostDb.fill(-24.0f);
    }

    // 3. Aggregazione 4 macro-bande per Vista BROAD (LOW 20-250, LOW-MID 250-2k, HIGH-MID 2k-8k, HIGH 8k-20k)
    static constexpr double kBroadLo[4] = { 20.0, 250.0, 2000.0, 8000.0 };
    static constexpr double kBroadHi[4] = { 250.0, 2000.0, 8000.0, 20000.0 };
    for (int bb = 0; bb < AnalysisSnapshot::kBroadBands; ++bb)
    {
        double sumMin = 0.0, sumMax = 0.0, sumPre = 0.0, sumPost = 0.0;
        int cnt = 0;
        for (int i = 0; i < kCurvePoints; ++i)
        {
            const double frac   = static_cast<double>(i) / static_cast<double>(kCurvePoints - 1);
            const double freqHz = std::pow(10.0, logMin + frac * (logMax - logMin));
            if (freqHz >= kBroadLo[bb] && freqHz <= kBroadHi[bb])
            {
                sumMin  += out.targetMinDb[static_cast<size_t>(i)];
                sumMax  += out.targetMaxDb[static_cast<size_t>(i)];
                sumPre  += out.measuredPreDb[static_cast<size_t>(i)];
                sumPost += out.measuredPostDb[static_cast<size_t>(i)];
                ++cnt;
            }
        }
        const double inv = (cnt > 0) ? (1.0 / static_cast<double>(cnt)) : 1.0;
        out.broadTargetMinDb[static_cast<size_t>(bb)]    = static_cast<float>(sumMin  * inv);
        out.broadTargetMaxDb[static_cast<size_t>(bb)]    = static_cast<float>(sumMax  * inv);
        out.broadMeasuredPreDb[static_cast<size_t>(bb)]  = static_cast<float>(sumPre  * inv);
        out.broadMeasuredPostDb[static_cast<size_t>(bb)] = static_cast<float>(sumPost * inv);
    }
}

} // namespace plf
