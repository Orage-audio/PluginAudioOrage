#pragma once
#include <cmath>
#include <algorithm>

namespace orage_unmask
{

class EnvelopeFollower
{
public:
    EnvelopeFollower() = default;

    void setSampleRate(float newSampleRate)
    {
        sampleRate = std::max(8000.0f, newSampleRate);
        updateCoeffs();
    }

    void setAttackTime(float attackMs)
    {
        attackTimeMs = std::max(0.1f, attackMs);
        updateCoeffs();
    }

    void setReleaseTime(float releaseMs)
    {
        releaseTimeMs = std::max(1.0f, releaseMs);
        updateCoeffs();
    }

    void reset()
    {
        envelope = 0.0f;
    }

    inline float processSample(float input)
    {
        float absIn = std::abs(input);
        if (absIn > envelope)
            envelope = attackCoeff * (envelope - absIn) + absIn;
        else
            envelope = releaseCoeff * (envelope - absIn) + absIn;

        return envelope;
    }

    float getEnvelope() const { return envelope; }

    float getEnvelopeDb() const
    {
        if (envelope <= 0.00001f)
            return -100.0f;
        return 20.0f * std::log10(envelope);
    }

private:
    void updateCoeffs()
    {
        attackCoeff = std::exp(-1.0f / (0.001f * attackTimeMs * sampleRate));
        releaseCoeff = std::exp(-1.0f / (0.001f * releaseTimeMs * sampleRate));
    }

    float sampleRate { 44100.0f };
    float attackTimeMs { 5.0f };
    float releaseTimeMs { 100.0f };
    float attackCoeff { 0.0f };
    float releaseCoeff { 0.0f };
    float envelope { 0.0f };
};

class TransientDetector
{
public:
    TransientDetector() = default;

    void setSampleRate(float newSampleRate)
    {
        sampleRate = std::max(8000.0f, newSampleRate);
        fastEnv.setSampleRate(sampleRate);
        fastEnv.setAttackTime(1.0f);
        fastEnv.setReleaseTime(15.0f);

        slowEnv.setSampleRate(sampleRate);
        slowEnv.setAttackTime(20.0f);
        slowEnv.setReleaseTime(120.0f);

        decayFactor = std::exp(-1.0f / (0.001f * holdTimeMs * sampleRate));
    }

    void reset()
    {
        fastEnv.reset();
        slowEnv.reset();
        transientActivity = 0.0f;
    }

    inline float processSample(float input)
    {
        float fast = fastEnv.processSample(input);
        float slow = slowEnv.processSample(input);

        float ratio = (slow > 0.0001f) ? (fast / slow) : 1.0f;

        if (ratio > 1.8f && fast > 0.02f)
            transientActivity = 1.0f;
        else
            transientActivity *= decayFactor;

        return transientActivity;
    }

    float getTransientActivity() const { return transientActivity; }

private:
    float sampleRate { 44100.0f };
    float holdTimeMs { 45.0f };
    float decayFactor { 0.999f };
    float transientActivity { 0.0f };

    EnvelopeFollower fastEnv;
    EnvelopeFollower slowEnv;
};

} // namespace orage_unmask
