#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <array>
#include <atomic>

namespace DaMA
{

//==============================================================================
// Simple Biquad Filter (Realtime-Safe, Zero-Allocation, NaN-Protected)
//==============================================================================
struct SafeBiquad
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
    float a1 = 0.0f, a2 = 0.0f;
    float z1L = 0.0f, z2L = 0.0f;
    float z1R = 0.0f, z2R = 0.0f;

    void reset() noexcept
    {
        z1L = z2L = z1R = z2R = 0.0f;
    }

    void setHighPass (double sampleRate, float freqHz, float q = 0.7071f) noexcept
    {
        freqHz = juce::jlimit (15.0f, static_cast<float> (sampleRate * 0.44), freqHz);
        q      = juce::jlimit (0.2f, 10.0f, q);
        const float w0 = juce::MathConstants<float>::twoPi * freqHz / static_cast<float> (sampleRate);
        const float cosW = std::cos (w0);
        const float sinW = std::sin (w0);
        const float alpha = sinW / (2.0f * q);
        const float a0Inv = 1.0f / (1.0f + alpha);

        b0 = ((1.0f + cosW) * 0.5f) * a0Inv;
        b1 = -(1.0f + cosW) * a0Inv;
        b2 = ((1.0f + cosW) * 0.5f) * a0Inv;
        a1 = (-2.0f * cosW) * a0Inv;
        a2 = (1.0f - alpha) * a0Inv;
    }

    void setLowPass (double sampleRate, float freqHz, float q = 0.7071f) noexcept
    {
        freqHz = juce::jlimit (40.0f, static_cast<float> (sampleRate * 0.44), freqHz);
        q      = juce::jlimit (0.2f, 10.0f, q);
        const float w0 = juce::MathConstants<float>::twoPi * freqHz / static_cast<float> (sampleRate);
        const float cosW = std::cos (w0);
        const float sinW = std::sin (w0);
        const float alpha = sinW / (2.0f * q);
        const float a0Inv = 1.0f / (1.0f + alpha);

        b0 = ((1.0f - cosW) * 0.5f) * a0Inv;
        b1 = (1.0f - cosW) * a0Inv;
        b2 = ((1.0f - cosW) * 0.5f) * a0Inv;
        a1 = (-2.0f * cosW) * a0Inv;
        a2 = (1.0f - alpha) * a0Inv;
    }

    void setHighShelf (double sampleRate, float freqHz, float gainDb, float q = 0.7071f) noexcept
    {
        freqHz = juce::jlimit (200.0f, static_cast<float> (sampleRate * 0.44), freqHz);
        gainDb = juce::jlimit (-24.0f, 24.0f, gainDb);
        const float A = std::pow (10.0f, gainDb / 40.0f);
        const float w0 = juce::MathConstants<float>::twoPi * freqHz / static_cast<float> (sampleRate);
        const float cosW = std::cos (w0);
        const float sinW = std::sin (w0);
        const float alpha = sinW / (2.0f * q);
        const float twoSqrtAAlpha = 2.0f * std::sqrt (A) * alpha;

        const float a0 = (A + 1.0f) - (A - 1.0f) * cosW + twoSqrtAAlpha;
        const float a0Inv = 1.0f / a0;

        b0 = (A * ((A + 1.0f) + (A - 1.0f) * cosW + twoSqrtAAlpha)) * a0Inv;
        b1 = (-2.0f * A * ((A - 1.0f) + (A + 1.0f) * cosW)) * a0Inv;
        b2 = (A * ((A + 1.0f) + (A - 1.0f) * cosW - twoSqrtAAlpha)) * a0Inv;
        a1 = (2.0f * ((A - 1.0f) - (A + 1.0f) * cosW)) * a0Inv;
        a2 = ((A + 1.0f) - (A - 1.0f) * cosW - twoSqrtAAlpha) * a0Inv;
    }

    void setPeaking (double sampleRate, float freqHz, float q, float gainDb) noexcept
    {
        freqHz = juce::jlimit (80.0f, static_cast<float> (sampleRate * 0.44), freqHz);
        q      = juce::jlimit (0.2f, 10.0f, q);
        gainDb = juce::jlimit (-24.0f, 24.0f, gainDb);
        const float A = std::pow (10.0f, gainDb / 40.0f);
        const float w0 = juce::MathConstants<float>::twoPi * freqHz / static_cast<float> (sampleRate);
        const float cosW = std::cos (w0);
        const float sinW = std::sin (w0);
        const float alpha = sinW / (2.0f * q);
        const float a0Inv = 1.0f / (1.0f + alpha / A);

        b0 = (1.0f + alpha * A) * a0Inv;
        b1 = (-2.0f * cosW) * a0Inv;
        b2 = (1.0f - alpha * A) * a0Inv;
        a1 = (-2.0f * cosW) * a0Inv;
        a2 = (1.0f - alpha / A) * a0Inv;
    }

    inline float processL (float x) noexcept
    {
        float y = b0 * x + z1L;
        z1L = b1 * x - a1 * y + z2L;
        z2L = b2 * x - a2 * y;
        if (! std::isfinite (y)) { y = 0.0f; z1L = z2L = 0.0f; }
        return y;
    }

    inline float processR (float x) noexcept
    {
        float y = b0 * x + z1R;
        z1R = b1 * x - a1 * y + z2R;
        z2R = b2 * x - a2 * y;
        if (! std::isfinite (y)) { y = 0.0f; z1R = z2R = 0.0f; }
        return y;
    }
};

//==============================================================================
// One-Pole Dynamic High-Shelf Tamer (Zero-Zipper Sample-by-Sample Filter Tamer)
//==============================================================================
struct DynamicHighMidTamer
{
    float lpStateL = 0.0f;
    float lpStateR = 0.0f;
    float lpCoeff  = 0.1f;

    void prepare (double sampleRate, float crossoverHz = 1150.0f) noexcept
    {
        crossoverHz = juce::jlimit (300.0f, static_cast<float> (sampleRate * 0.40), crossoverHz);
        const float w = juce::MathConstants<float>::twoPi * crossoverHz / static_cast<float> (sampleRate);
        lpCoeff = juce::jlimit (0.005f, 0.99f, 1.0f - std::exp (-w));
        lpStateL = 0.0f;
        lpStateR = 0.0f;
    }

    void reset() noexcept
    {
        lpStateL = 0.0f;
        lpStateR = 0.0f;
    }

    // Attenuates only the upper-mid / high frequency band (> crossoverHz) by highGainLinear (0..1)
    // while keeping the warm low/mid fundamental 100% intact!
    inline void processStereo (float& left, float& right, float highBandGainLinear) noexcept
    {
        lpStateL += lpCoeff * (left - lpStateL);
        lpStateR += lpCoeff * (right - lpStateR);

        const float highL = left - lpStateL;
        const float highR = right - lpStateR;

        left  = lpStateL + highL * highBandGainLinear;
        right = lpStateR + highR * highBandGainLinear;
    }
};

//==============================================================================
// DaMA LevelGuard DSP Engine
// Perceived Loudness Ceiling & Filter-Sweep Guard for Hardware Synths
//==============================================================================
class LevelGuardEngine
{
public:
    enum SynthProfile
    {
        ProfileMinilogue = 0, // Poly / Chords / 2-4 Pole Filter
        ProfileCrave     = 1, // Mono / 24dB Moog Ladder / Acid Resonance
        ProfilePresetJam = 2, // Instant Preset-Jump Guard
        ProfileSynthBus  = 3  // Smooth Master / Synth Group Glue
    };

    void prepare (double newSampleRate, int /*maxBlockSize*/) noexcept
    {
        sampleRate = (newSampleRate > 8000.0) ? newSampleRate : 44100.0;

        // 1. DC Blocker at 20 Hz
        dcBlocker.setHighPass (sampleRate, 20.0f, 0.7071f);
        dcBlocker.reset();

        // 2. Input K-Weighting + Ear Sensitivity Filter Bank
        updateWeightingFilters (currentProfile);
        inKWeightHP.reset();
        inKWeightShelf.reset();
        inEarPresence.reset();

        // 3. Output K-Weighting + Ear Sensitivity Filter Bank (for accurate post-metering)
        outKWeightHP.reset();
        outKWeightShelf.reset();
        outEarPresence.reset();

        // 4. Filter-Sweep Spectral Detector Filters (High-Mid vs Low-Body)
        filterBandHP.setHighPass (sampleRate, 1100.0f, 0.7071f);
        filterBandBell.setPeaking (sampleRate, 2600.0f, 0.85f, 5.0f);
        lowBodyLP.setLowPass (sampleRate, 600.0f, 0.7071f);
        filterBandHP.reset();
        filterBandBell.reset();
        lowBodyLP.reset();

        // 5. Dynamic High-Mid Tamer
        dynamicTamer.prepare (sampleRate, 1100.0f);
        dynamicTamer.reset();

        // 6. Lookahead delay buffer (~1.5 ms) for zero-overshoot transient protection
        lookaheadSamples = juce::jlimit (16, static_cast<int> (kMaxLookahead - 4),
                                         static_cast<int> (std::round (sampleRate * 0.0015)));
        lookaheadBufferL.fill (0.0f);
        lookaheadBufferR.fill (0.0f);
        lookaheadWritePos = 0;

        // 7. Smoothers
        inGainSmoothed.reset (sampleRate, 0.015);
        ceilingSmoothed.reset (sampleRate, 0.020);
        filterTamerSmoothed.reset (sampleRate, 0.020);
        warmthSmoothed.reset (sampleRate, 0.020);
        outTrimSmoothed.reset (sampleRate, 0.015);
        bypassCrossfade.reset (sampleRate, 0.012);

        inGainSmoothed.setCurrentAndTargetValue (1.0f);
        ceilingSmoothed.setCurrentAndTargetValue (-14.0f);
        filterTamerSmoothed.setCurrentAndTargetValue (0.55f);
        warmthSmoothed.setCurrentAndTargetValue (0.25f);
        outTrimSmoothed.setCurrentAndTargetValue (1.0f);
        bypassCrossfade.setCurrentAndTargetValue (1.0f);

        envFastEnergy = 0.0f;
        envSlowEnergy = 0.0f;
        envOutEnergy  = 0.0f;
        envHighMid    = 0.0f;
        envLowBody    = 0.0f;
        currentRiderGainDb = 0.0f;
        currentTamerGainDb = 0.0f;
        peakLimiterEnv     = 1.0f;
    }

    void setParameters (int synthProfile,
                        float inputGainDb,
                        float ceilingDb,
                        float filterTamerNormalized,
                        float speedNormalized,
                        float warmthNormalized,
                        float outputTrimDb,
                        bool isBypassed) noexcept
    {
        if (synthProfile != currentProfile)
        {
            currentProfile = juce::jlimit (0, 3, synthProfile);
            updateWeightingFilters (currentProfile);
        }

        inGainSmoothed.setTargetValue (juce::Decibels::decibelsToGain (juce::jlimit (-18.0f, 24.0f, inputGainDb)));
        ceilingSmoothed.setTargetValue (juce::jlimit (-36.0f, 0.0f, ceilingDb));
        filterTamerSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, filterTamerNormalized));
        warmthSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, warmthNormalized));
        outTrimSmoothed.setTargetValue (juce::Decibels::decibelsToGain (juce::jlimit (-18.0f, 18.0f, outputTrimDb)));
        bypassCrossfade.setTargetValue (isBypassed ? 0.0f : 1.0f);

        // Compute time constants based on Synth Profile + Speed knob (0..1)
        const float spd = juce::jlimit (0.0f, 1.0f, speedNormalized);

        float fastAtkMs = 15.0f;
        float fastRelMs = 160.0f;
        float slowAtkMs = 90.0f;
        float slowRelMs = 320.0f;

        switch (currentProfile)
        {
            case ProfileMinilogue: // Balanced for polyphonic chords & 2/4-pole sweeps
                fastAtkMs = juce::jmap (spd, 28.0f, 4.0f);
                fastRelMs = juce::jmap (spd, 260.0f, 110.0f);
                slowAtkMs = juce::jmap (spd, 140.0f, 45.0f);
                slowRelMs = juce::jmap (spd, 420.0f, 200.0f);
                break;

            case ProfileCrave: // Fast on resonant ladder peaks, steady on mono bass fundamentals
                fastAtkMs = juce::jmap (spd, 18.0f, 2.5f);
                fastRelMs = juce::jmap (spd, 220.0f, 95.0f);
                slowAtkMs = juce::jmap (spd, 110.0f, 35.0f);
                slowRelMs = juce::jmap (spd, 350.0f, 170.0f);
                break;

            case ProfilePresetJam: // Ultra-fast clamp for abrupt preset changes
                fastAtkMs = juce::jmap (spd, 8.0f, 1.2f);
                fastRelMs = juce::jmap (spd, 180.0f, 80.0f);
                slowAtkMs = juce::jmap (spd, 60.0f, 20.0f);
                slowRelMs = juce::jmap (spd, 280.0f, 140.0f);
                break;

            case ProfileSynthBus: // Silky studio bus leveling
            default:
                fastAtkMs = juce::jmap (spd, 38.0f, 8.0f);
                fastRelMs = juce::jmap (spd, 320.0f, 150.0f);
                slowAtkMs = juce::jmap (spd, 180.0f, 65.0f);
                slowRelMs = juce::jmap (spd, 500.0f, 250.0f);
                break;
        }

        fastAtkCoeff = calcCoeff (fastAtkMs);
        fastRelCoeff = calcCoeff (fastRelMs);
        slowAtkCoeff = calcCoeff (slowAtkMs);
        slowRelCoeff = calcCoeff (slowRelMs);

        gainSmoothAtkCoeff = calcCoeff (juce::jmap (spd, 12.0f, 2.0f));
        gainSmoothRelCoeff = calcCoeff (juce::jmap (spd, 140.0f, 55.0f));
    }

    void process (juce::AudioBuffer<float>& buffer) noexcept
    {
        const int numChannels = buffer.getNumChannels();
        const int numSamples  = buffer.getNumSamples();
        if (numChannels == 0 || numSamples <= 0)
            return;

        float* leftChan  = buffer.getWritePointer (0);
        float* rightChan = (numChannels > 1) ? buffer.getWritePointer (1) : nullptr;

        float blockMaxInPerceivedDb  = -70.0f;
        float blockMaxOutPerceivedDb = -70.0f;
        float blockMaxRiderGrDb      = 0.0f;
        float blockMaxTamerGrDb      = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float rawL = leftChan[i];
            const float rawR = (rightChan != nullptr) ? rightChan[i] : rawL;

            const float inGain   = inGainSmoothed.getNextValue();
            const float ceiling  = ceilingSmoothed.getNextValue();
            const float tamerAmt = filterTamerSmoothed.getNextValue();
            const float warmth   = warmthSmoothed.getNextValue();
            const float outTrim  = outTrimSmoothed.getNextValue();
            const float activeMix = bypassCrossfade.getNextValue();

            // 1. Apply DC Blocker + Input Gain
            float sigL = dcBlocker.processL (rawL) * inGain;
            float sigR = dcBlocker.processR (rawR) * inGain;

            // 2. Measure Spectral Balance for Dynamic Filter-Sweep Tamer
            //    (Detects when Cutoff + Resonance open up in the 1.1 kHz - 6 kHz zone)
            const float monoIn = 0.5f * (sigL + sigR);
            const float hiMid  = filterBandBell.processL (filterBandHP.processL (monoIn));
            const float loBody = lowBodyLP.processL (monoIn);

            const float hiMidSq  = hiMid * hiMid;
            const float loBodySq = loBody * loBody;

            envHighMid += ((hiMidSq > envHighMid) ? fastAtkCoeff : fastRelCoeff) * (hiMidSq - envHighMid);
            envLowBody += ((loBodySq > envLowBody) ? slowAtkCoeff : slowRelCoeff) * (loBodySq - envLowBody);

            const float hiMidDb  = 10.0f * std::log10 (envHighMid + 1.0e-12f);
            const float loBodyDb = 10.0f * std::log10 (envLowBody + 1.0e-12f);

            // Dynamic Filter Tamer triggers ONLY when high-mid energy surges close to/above ceiling
            // OR significantly exceeds the warm body while loud!
            float targetTamerDb = 0.0f;
            if (tamerAmt > 0.001f)
            {
                // How much does the high-mid resonant band exceed the ceiling threshold?
                const float hiExcessOverCeiling = hiMidDb - (ceiling - 3.0f);
                // Also check spectral tilt excess (when filter opens wide, hiMid >> loBody)
                const float spectralExcess = (hiMidDb - loBodyDb) - 2.0f;

                float triggerDb = 0.0f;
                if (hiExcessOverCeiling > 0.0f)
                    triggerDb = hiExcessOverCeiling * 0.75f;
                if (hiMidDb > (ceiling - 8.0f) && spectralExcess > 0.0f)
                    triggerDb = juce::jmax (triggerDb, spectralExcess * 0.55f);

                targetTamerDb = -juce::jlimit (0.0f, 12.0f, triggerDb * tamerAmt);
            }

            const float tamerCoeff = (targetTamerDb < currentTamerGainDb) ? gainSmoothAtkCoeff : gainSmoothRelCoeff;
            currentTamerGainDb += tamerCoeff * (targetTamerDb - currentTamerGainDb);
            const float tamerLinear = juce::Decibels::decibelsToGain (currentTamerGainDb);

            // Apply Dynamic High-Mid Filter Tamer (> 1.1 kHz) so bass stays full when filter opens!
            float tamedL = sigL;
            float tamedR = sigR;
            dynamicTamer.processStereo (tamedL, tamedR, tamerLinear);

            // 3. Psychoacoustic Perceived Loudness Detection (ITU-R BS.1770 K-Weighting + Ear Curve)
            //    We measure perceived loudness both pre-tamer (for UI input curve) and post-tamer (for rider)
            const float kwL = inEarPresence.processL (inKWeightShelf.processL (inKWeightHP.processL (tamedL)));
            const float kwR = inEarPresence.processR (inKWeightShelf.processR (inKWeightHP.processR (tamedR)));

            // Instantaneous K-weighted stereo energy (calibrated so a 1kHz sine at -14 dBFS reads -14 dB Perceived)
            const float instEnergy = 0.5f * (kwL * kwL + kwR * kwR) * kCalibrationFactor;

            envFastEnergy += ((instEnergy > envFastEnergy) ? fastAtkCoeff : fastRelCoeff) * (instEnergy - envFastEnergy);
            envSlowEnergy += ((instEnergy > envSlowEnergy) ? slowAtkCoeff : slowRelCoeff) * (instEnergy - envSlowEnergy);

            // Effective Perceived Loudness combines fast spike detection & smooth momentary window
            const float effectiveEnergy = juce::jmax (envFastEnergy, envSlowEnergy);
            const float perceivedInDb   = juce::jlimit (-70.0f, 12.0f, 10.0f * std::log10 (effectiveEnergy + 1.0e-12f));

            // Also include pre-tamer loudness for accurate Input Perceived meter display
            const float displayInDb = juce::jlimit (-70.0f, 12.0f, perceivedInDb - currentTamerGainDb * 0.65f);

            // 4. Unidirectional Downward Perceived Loudness Clamp ("One-Way Ceiling Rider")
            //    - Below ceiling: 0.0 dB gain reduction! Signal is 100% free to drop in volume.
            //    - Above ceiling: Clamps perceived loudness to `ceiling` with a musical soft knee.
            constexpr float kneeWidthDb = 3.0f;
            constexpr float halfKnee    = kneeWidthDb * 0.5f;
            const float overDb = perceivedInDb - ceiling;

            float targetRiderGrDb = 0.0f;
            if (overDb <= -halfKnee)
            {
                // Strictly below threshold -> ZERO action! Free downward dynamics.
                targetRiderGrDb = 0.0f;
            }
            else if (overDb < halfKnee)
            {
                // Soft quadratic knee right approaching the ceiling
                const float x = overDb + halfKnee;
                targetRiderGrDb = -(x * x) / (2.0f * kneeWidthDb);
            }
            else
            {
                // Above ceiling -> 1:Infinity Perceived Loudness Lock!
                targetRiderGrDb = -overDb;
            }

            targetRiderGrDb = juce::jlimit (-30.0f, 0.0f, targetRiderGrDb);

            const float riderCoeff = (targetRiderGrDb < currentRiderGainDb) ? gainSmoothAtkCoeff : gainSmoothRelCoeff;
            currentRiderGainDb += riderCoeff * (targetRiderGrDb - currentRiderGainDb);
            const float riderGainLinear = juce::Decibels::decibelsToGain (currentRiderGainDb);

            // 5. Lookahead Delay Line so rapid hardware preset jumps are caught with zero overshoot
            const int readPos = (lookaheadWritePos + kMaxLookahead - lookaheadSamples) & (kMaxLookahead - 1);
            const float delayedL = lookaheadBufferL[static_cast<size_t> (readPos)];
            const float delayedR = lookaheadBufferR[static_cast<size_t> (readPos)];

            lookaheadBufferL[static_cast<size_t> (lookaheadWritePos)] = tamedL;
            lookaheadBufferR[static_cast<size_t> (lookaheadWritePos)] = tamedR;
            lookaheadWritePos = (lookaheadWritePos + 1) & (kMaxLookahead - 1);

            // Apply Perceived Loudness Rider Gain
            float outL = delayedL * riderGainLinear;
            float outR = delayedR * riderGainLinear;

            // 6. True-Peak Safety Shield & Optional Analog Warmth at Ceiling
            //    Guarantees that even a 1-sample hardware click never exceeds the ceiling peak budget
            const float peakCeilingLinear = juce::Decibels::decibelsToGain (juce::jmin (0.0f, ceiling + 3.5f));
            if (warmth > 0.01f && peakCeilingLinear > 0.001f)
            {
                // Smooth progressive analog saturation only as peaks approach the ceiling
                const float drive = 1.0f + warmth * 0.65f;
                const float normDrive = 1.0f / std::tanh (drive);
                outL = peakCeilingLinear * std::tanh ((outL / peakCeilingLinear) * drive) * normDrive;
                outR = peakCeilingLinear * std::tanh ((outR / peakCeilingLinear) * drive) * normDrive;
            }

            // Fast Brickwall Safety Envelope
            const float absPeak = juce::jmax (std::abs (outL), std::abs (outR));
            const float targetLim = (absPeak > peakCeilingLinear && absPeak > 1.0e-6f)
                                        ? (peakCeilingLinear / absPeak)
                                        : 1.0f;
            if (targetLim < peakLimiterEnv)
                peakLimiterEnv = targetLim; // Instant attack on sample peaks
            else
                peakLimiterEnv += 0.002f * (1.0f - peakLimiterEnv);

            outL *= peakLimiterEnv;
            outR *= peakLimiterEnv;

            // 7. Measure Output Perceived Loudness (pre-Output Trim so it directly compares to Ceiling!)
            const float outKwL = outEarPresence.processL (outKWeightShelf.processL (outKWeightHP.processL (outL)));
            const float outKwR = outEarPresence.processR (outKWeightShelf.processR (outKWeightHP.processR (outR)));
            const float outInstEnergy = 0.5f * (outKwL * outKwL + outKwR * outKwR) * kCalibrationFactor;
            envOutEnergy += ((outInstEnergy > envOutEnergy) ? fastAtkCoeff : fastRelCoeff) * (outInstEnergy - envOutEnergy);
            const float perceivedOutDb = juce::jlimit (-70.0f, 12.0f, 10.0f * std::log10 (envOutEnergy + 1.0e-12f));

            // 8. Apply Output Trim & Bypass Crossfade + Anti-NaN Safety Guard
            outL *= outTrim;
            outR *= outTrim;

            float finalL = rawL + activeMix * (outL - rawL);
            float finalR = rawR + activeMix * (outR - rawR);

            if (! std::isfinite (finalL)) finalL = 0.0f;
            if (! std::isfinite (finalR)) finalR = 0.0f;

            leftChan[i] = finalL;
            if (rightChan != nullptr)
                rightChan[i] = finalR;

            // Track block maxima for UI meters
            if (displayInDb > blockMaxInPerceivedDb)   blockMaxInPerceivedDb  = displayInDb;
            if (perceivedOutDb > blockMaxOutPerceivedDb) blockMaxOutPerceivedDb = perceivedOutDb;
            if (currentRiderGainDb < blockMaxRiderGrDb)  blockMaxRiderGrDb      = currentRiderGainDb;
            if (currentTamerGainDb < blockMaxTamerGrDb)  blockMaxTamerGrDb      = currentTamerGainDb;
        }

        // Update atomic telemetry for 60 FPS UI
        measuredInPerceivedDb.store (blockMaxInPerceivedDb, std::memory_order_relaxed);
        measuredOutPerceivedDb.store (blockMaxOutPerceivedDb, std::memory_order_relaxed);
        measuredRiderGrDb.store (blockMaxRiderGrDb, std::memory_order_relaxed);
        measuredTamerGrDb.store (blockMaxTamerGrDb, std::memory_order_relaxed);
    }

    // Telemetry getters for UI & "LOCK LIVE LEVEL" button
    float getInputPerceivedDb() const noexcept  { return measuredInPerceivedDb.load (std::memory_order_relaxed); }
    float getOutputPerceivedDb() const noexcept { return measuredOutPerceivedDb.load (std::memory_order_relaxed); }
    float getRiderGainReductionDb() const noexcept { return measuredRiderGrDb.load (std::memory_order_relaxed); }
    float getTamerGainReductionDb() const noexcept { return measuredTamerGrDb.load (std::memory_order_relaxed); }

private:
    float calcCoeff (float timeMs) const noexcept
    {
        if (timeMs <= 0.1f) return 1.0f;
        return 1.0f - std::exp (-1.0f / (static_cast<float> (sampleRate) * (timeMs * 0.001f)));
    }

    void updateWeightingFilters (int profile) noexcept
    {
        // Configure ITU-R BS.1770 K-Weighting + Fletcher-Munson Ear-Sensitivity Curve per Synth Profile
        float hpFreq        = 65.0f;
        float shelfGainDb   = 4.0f;
        float earBellFreqHz = 2400.0f;
        float earBellGainDb = 4.5f;

        if (profile == ProfileCrave)
        {
            // Crave (Moog 24dB Ladder): Higher sub-bass immunity + stronger sensitivity to 1.5k-4k resonant peaks
            hpFreq        = 85.0f;
            shelfGainDb   = 4.5f;
            earBellFreqHz = 2200.0f;
            earBellGainDb = 5.5f;
        }
        else if (profile == ProfileMinilogue)
        {
            // Minilogue (Poly / 2-4 Pole): Balanced across warm chords and upper-mid filter sweeps
            hpFreq        = 65.0f;
            shelfGainDb   = 4.0f;
            earBellFreqHz = 2500.0f;
            earBellGainDb = 4.5f;
        }
        else if (profile == ProfilePresetJam)
        {
            // Preset Guard: Wideband fast perceptual detection
            hpFreq        = 55.0f;
            shelfGainDb   = 4.2f;
            earBellFreqHz = 2400.0f;
            earBellGainDb = 5.0f;
        }
        else // ProfileSynthBus
        {
            hpFreq        = 50.0f;
            shelfGainDb   = 3.8f;
            earBellFreqHz = 2600.0f;
            earBellGainDb = 3.5f;
        }

        inKWeightHP.setHighPass (sampleRate, hpFreq, 0.5f);
        inKWeightShelf.setHighShelf (sampleRate, 1500.0f, shelfGainDb, 0.7071f);
        inEarPresence.setPeaking (sampleRate, earBellFreqHz, 0.75f, earBellGainDb);

        outKWeightHP.setHighPass (sampleRate, hpFreq, 0.5f);
        outKWeightShelf.setHighShelf (sampleRate, 1500.0f, shelfGainDb, 0.7071f);
        outEarPresence.setPeaking (sampleRate, earBellFreqHz, 0.75f, earBellGainDb);
    }

    double sampleRate = 44100.0;
    int currentProfile = ProfileMinilogue;

    // Calibration factor so perceived dB matches intuitive LUFS / RMS dB scale
    static constexpr float kCalibrationFactor = 1.15f;

    SafeBiquad dcBlocker;
    SafeBiquad inKWeightHP, inKWeightShelf, inEarPresence;
    SafeBiquad outKWeightHP, outKWeightShelf, outEarPresence;
    SafeBiquad filterBandHP, filterBandBell, lowBodyLP;
    DynamicHighMidTamer dynamicTamer;

    static constexpr int kMaxLookahead = 256; // Power of 2 for bitmask wrap
    std::array<float, kMaxLookahead> lookaheadBufferL { 0.0f };
    std::array<float, kMaxLookahead> lookaheadBufferR { 0.0f };
    int lookaheadWritePos = 0;
    int lookaheadSamples  = 64;

    juce::SmoothedValue<float> inGainSmoothed;
    juce::SmoothedValue<float> ceilingSmoothed;
    juce::SmoothedValue<float> filterTamerSmoothed;
    juce::SmoothedValue<float> warmthSmoothed;
    juce::SmoothedValue<float> outTrimSmoothed;
    juce::SmoothedValue<float> bypassCrossfade;

    float fastAtkCoeff = 0.01f, fastRelCoeff = 0.001f;
    float slowAtkCoeff = 0.002f, slowRelCoeff = 0.0005f;
    float gainSmoothAtkCoeff = 0.02f, gainSmoothRelCoeff = 0.001f;

    float envFastEnergy = 0.0f;
    float envSlowEnergy = 0.0f;
    float envOutEnergy  = 0.0f;
    float envHighMid    = 0.0f;
    float envLowBody    = 0.0f;

    float currentRiderGainDb = 0.0f;
    float currentTamerGainDb = 0.0f;
    float peakLimiterEnv     = 1.0f;

    std::atomic<float> measuredInPerceivedDb  { -70.0f };
    std::atomic<float> measuredOutPerceivedDb { -70.0f };
    std::atomic<float> measuredRiderGrDb      { 0.0f };
    std::atomic<float> measuredTamerGrDb      { 0.0f };
};

} // namespace DaMA
