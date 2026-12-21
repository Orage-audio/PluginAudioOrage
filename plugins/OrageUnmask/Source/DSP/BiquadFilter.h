#pragma once
#include <cmath>
#include <algorithm>

namespace orage_unmask
{

class BiquadFilter
{
public:
    enum class FilterType
    {
        PeakingEQ,
        HighPass,
        BandPass
    };

    BiquadFilter() = default;

    void reset()
    {
        z1 = 0.0f;
        z2 = 0.0f;
    }

    void setSampleRate(float newSampleRate)
    {
        sampleRate = std::max(8000.0f, newSampleRate);
        updateCoefficients();
    }

    void configurePeaking(float frequencyHz, float qFactor, float gainDb)
    {
        type = FilterType::PeakingEQ;
        freq = std::clamp(frequencyHz, 20.0f, sampleRate * 0.44f);
        q = std::clamp(qFactor, 0.1f, 10.0f);
        gain = gainDb;
        updateCoefficients();
    }

    void configureHighPass(float frequencyHz, float qFactor = 0.7071f)
    {
        type = FilterType::HighPass;
        freq = std::clamp(frequencyHz, 10.0f, sampleRate * 0.44f);
        q = std::clamp(qFactor, 0.1f, 5.0f);
        gain = 0.0f;
        updateCoefficients();
    }

    void configureBandPass(float frequencyHz, float qFactor = 1.4f)
    {
        type = FilterType::BandPass;
        freq = std::clamp(frequencyHz, 20.0f, sampleRate * 0.44f);
        q = std::clamp(qFactor, 0.1f, 10.0f);
        gain = 0.0f;
        updateCoefficients();
    }

    void setGainDb(float gainDb)
    {
        if (std::abs(gain - gainDb) > 0.01f)
        {
            gain = gainDb;
            updateCoefficients();
        }
    }

    inline float processSample(float input)
    {
        // Direct Form II Transposed for low roundoff noise
        float output = b0 * input + z1;
        z1 = b1 * input - a1 * output + z2;
        z2 = b2 * input - a2 * output;
        if (!std::isfinite(output))
        {
            reset();
            return 0.0f;
        }
        return output;
    }

private:
    void updateCoefficients()
    {
        const float omega = 2.0f * 3.14159265358979323846f * freq / sampleRate;
        const float sinOmega = std::sin(omega);
        const float cosOmega = std::cos(omega);
        const float alpha = sinOmega / (2.0f * q);

        switch (type)
        {
            case FilterType::PeakingEQ:
            {
                const float A = std::pow(10.0f, gain / 40.0f);
                const float a0 = 1.0f + alpha / A;
                b0 = (1.0f + alpha * A) / a0;
                b1 = (-2.0f * cosOmega) / a0;
                b2 = (1.0f - alpha * A) / a0;
                a1 = (-2.0f * cosOmega) / a0;
                a2 = (1.0f - alpha / A) / a0;
                break;
            }
            case FilterType::HighPass:
            {
                const float a0 = 1.0f + alpha;
                b0 = ((1.0f + cosOmega) * 0.5f) / a0;
                b1 = (-(1.0f + cosOmega)) / a0;
                b2 = ((1.0f + cosOmega) * 0.5f) / a0;
                a1 = (-2.0f * cosOmega) / a0;
                a2 = (1.0f - alpha) / a0;
                break;
            }
            case FilterType::BandPass:
            {
                const float a0 = 1.0f + alpha;
                b0 = (sinOmega * 0.5f) / a0;
                b1 = 0.0f;
                b2 = (-sinOmega * 0.5f) / a0;
                a1 = (-2.0f * cosOmega) / a0;
                a2 = (1.0f - alpha) / a0;
                break;
            }
        }
    }

    FilterType type { FilterType::PeakingEQ };
    float sampleRate { 44100.0f };
    float freq { 1000.0f };
    float q { 1.414f };
    float gain { 0.0f };

    float b0 { 1.0f }, b1 { 0.0f }, b2 { 0.0f };
    float a1 { 0.0f }, a2 { 0.0f };
    float z1 { 0.0f }, z2 { 0.0f };
};

} // namespace orage_unmask
