#include "TruePeakMeter.h"
#include <algorithm>
#include <cmath>

namespace plf
{

namespace
{
constexpr double kPi = 3.14159265358979323846;

// Funzione di Bessel modificata di ordine zero I0(x) per finestra di Kaiser
double besselI0(double x) noexcept
{
    double sum  = 1.0;
    double term = 1.0;
    const double halfX = 0.5 * x;
    for (int k = 1; k <= 24; ++k)
    {
        const double ratio = halfX / static_cast<double>(k);
        term *= ratio * ratio;
        sum += term;
        if (term < 1.0e-15 * sum)
            break;
    }
    return sum;
}
} // namespace

void TruePeakMeter::prepare(double newSampleRate, bool monoInput)
{
    sampleRate = (newSampleRate > 1000.0) ? newSampleRate : 48000.0;
    isMono = monoInput;
    hopSamples = std::max(1, static_cast<int>(std::llround(0.1 * sampleRate)));
    // Rilascio istantaneo ~300 ms per lettura visiva fluida
    releaseCoeff = std::exp(-1.0 / (0.30 * sampleRate));
    buildPolyphaseCoefficients();
    reset();
}

void TruePeakMeter::buildPolyphaseCoefficients()
{
    // Filtro prototipo sinc con finestra di Kaiser (beta = 6.5) su 48 tap (12 tap x 4 fasi).
    // Centro esattamente sul campione p = 0, tap m = 5 (indice complessivo 23 -> t = 0).
    constexpr int totalTaps = kOversampleFactor * kTapsPerPhase; // 48
    constexpr double center = 23.0;
    constexpr double beta   = 6.5;
    const double invI0Beta  = 1.0 / besselI0(beta);

    for (int p = 0; p < kOversampleFactor; ++p)
    {
        double phaseSum = 0.0;
        std::array<double, kTapsPerPhase> temp{};

        for (int m = 0; m < kTapsPerPhase; ++m)
        {
            const int n = m * kOversampleFactor + p;
            // Offset in campioni di ingresso rispetto al centro della fase
            const double t = (static_cast<double>(n) - center) / static_cast<double>(kOversampleFactor);
            double h = 0.0;
            if (std::abs(t) < 1.0e-12)
            {
                h = 1.0;
            }
            else
            {
                const double x = kPi * t;
                h = std::sin(x) / x;
            }

            // Finestra di Kaiser centrata sull'intera lunghezza del prototipo
            const double normPos = (2.0 * static_cast<double>(n) / static_cast<double>(totalTaps - 1)) - 1.0;
            const double arg     = beta * std::sqrt(std::max(0.0, 1.0 - normPos * normPos));
            const double win     = besselI0(arg) * invI0Beta;

            temp[static_cast<size_t>(m)] = h * win;
            phaseSum += temp[static_cast<size_t>(m)];
        }

        // Normalizza ciascuna fase a guadagno unitario DC (somma = 1.0)
        const double invSum = (std::abs(phaseSum) > 1.0e-12) ? (1.0 / phaseSum) : 1.0;
        for (int m = 0; m < kTapsPerPhase; ++m)
            phases[static_cast<size_t>(p)][static_cast<size_t>(m)] = static_cast<float>(temp[static_cast<size_t>(m)] * invSum);
    }
}

void TruePeakMeter::reset()
{
    delayL.reset();
    delayR.reset();
    tpInstLin = 0.0;
    tpMaxLin  = 0.0;
    spInstLin = 0.0;
    spMaxLin  = 0.0;
    overLatched = false;

    hopCounter = 0;
    curBlockTpMaxLin = 0.0;
    roll3sTpMax.fill(0.0);
    rollWriteIdx = 0;
}

float TruePeakMeter::evaluateChannelTruePeak(ChannelDelayLine& dl, float x) noexcept
{
    // Inserisce il nuovo campione nella linea di ritardo circolare
    dl.buf[static_cast<size_t>(dl.writeIdx)] = x;

    // Fase 0 corrisponde esattamente al campione centrale (tap m = 5)
    const int centerIdx = (dl.writeIdx - 5 + kTapsPerPhase) % kTapsPerPhase;
    float maxAbs = std::abs(dl.buf[static_cast<size_t>(centerIdx)]);

    // Calcola le 3 fasi inter-campione (p = 1, 2, 3)
    for (int p = 1; p < kOversampleFactor; ++p)
    {
        float acc = 0.0f;
        const auto& coeffs = phases[static_cast<size_t>(p)];
        for (int m = 0; m < kTapsPerPhase; ++m)
        {
            const int idx = (dl.writeIdx - m + kTapsPerPhase) % kTapsPerPhase;
            acc += dl.buf[static_cast<size_t>(idx)] * coeffs[static_cast<size_t>(m)];
        }
        const float absVal = std::abs(acc);
        if (absVal > maxAbs)
            maxAbs = absVal;
    }

    dl.writeIdx = (dl.writeIdx + 1) % kTapsPerPhase;
    return maxAbs;
}

void TruePeakMeter::processSamples(const float* left, const float* right, int numSamples, double overThresholdDb)
{
    if (left == nullptr || numSamples <= 0)
        return;

    const float* chR = (isMono || right == nullptr) ? left : right;
    const double overThreshLin = std::pow(10.0, overThresholdDb / 20.0);

    for (int i = 0; i < numSamples; ++i)
    {
        const float l = left[i];
        const float r = chR[i];

        const double spL = static_cast<double>(std::abs(l));
        const double spR = isMono ? 0.0 : static_cast<double>(std::abs(r));
        const double sp  = std::max(spL, spR);

        const double tpL = static_cast<double>(evaluateChannelTruePeak(delayL, l));
        const double tpR = isMono ? 0.0 : static_cast<double>(evaluateChannelTruePeak(delayR, r));
        const double tp  = std::max({ sp, tpL, tpR });

        spInstLin = std::max(sp, spInstLin * releaseCoeff);
        tpInstLin = std::max(tp, tpInstLin * releaseCoeff);

        if (sp > spMaxLin) spMaxLin = sp;
        if (tp > tpMaxLin) tpMaxLin = tp;

        if (tp > overThreshLin)
            overLatched = true;

        if (tp > curBlockTpMaxLin)
            curBlockTpMaxLin = tp;

        if (++hopCounter >= hopSamples)
        {
            roll3sTpMax[static_cast<size_t>(rollWriteIdx)] = curBlockTpMaxLin;
            rollWriteIdx = (rollWriteIdx + 1) % kRollBlocks3s;
            curBlockTpMaxLin = 0.0;
            hopCounter = 0;
        }
    }
}

double TruePeakMeter::linearToDb(double lin) noexcept
{
    if (lin <= kMinLinear)
        return -std::numeric_limits<double>::infinity();
    return 20.0 * std::log10(lin);
}

double TruePeakMeter::getShortTermTruePeakMaxDb() const
{
    double m = curBlockTpMaxLin;
    for (double v : roll3sTpMax)
    {
        if (v > m) m = v;
    }
    return linearToDb(m);
}

void TruePeakMeter::writeToSnapshot(AnalysisSnapshot& out) const
{
    out.truePeakInstDb   = linearToDb(tpInstLin);
    out.truePeakMaxDb    = linearToDb(tpMaxLin);
    out.samplePeakInstDb = linearToDb(spInstLin);
    out.samplePeakMaxDb  = linearToDb(spMaxLin);
    out.overLatched      = overLatched;

    const double stTpDb = getShortTermTruePeakMaxDb();
    if (std::isfinite(stTpDb) && std::isfinite(out.shortTermLufs) && out.shortTermLufs > -70.0)
    {
        out.psrDb    = stTpDb - out.shortTermLufs;
        out.psrValid = true;
    }
    else
    {
        out.psrDb    = 0.0;
        out.psrValid = false;
    }
}

} // namespace plf
