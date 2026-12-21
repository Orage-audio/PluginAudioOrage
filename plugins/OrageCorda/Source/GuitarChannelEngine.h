#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>
#include <algorithm>

namespace OrageCordaDSP
{
    static constexpr double kPi    = 3.14159265358979323846;
    static constexpr double kTwoPi = 6.28318530717958647692;

    inline float sanitizeSample (float x) noexcept
    {
        return std::isfinite (x) ? juce::jlimit (-4.0f, 4.0f, x) : 0.0f;
    }

    //==========================================================================
    // Stereo Biquad Filter with analytical magnitude response for OLED EQ curve
    //==========================================================================
    struct StereoBiquad
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double z1L = 0.0, z2L = 0.0, z1R = 0.0, z2R = 0.0;

        void reset() noexcept
        {
            z1L = z2L = z1R = z2R = 0.0;
        }

        void setIdentity() noexcept
        {
            b0 = 1.0; b1 = 0.0; b2 = 0.0; a1 = 0.0; a2 = 0.0;
        }

        void setHighPass (double sr, double freqHz, double q = 0.7071) noexcept
        {
            const double f = juce::jlimit (18.0, sr * 0.44, freqHz);
            const double w0 = kTwoPi * f / sr;
            const double cw = std::cos (w0);
            const double alpha = std::sin (w0) / (2.0 * juce::jmax (0.2, q));
            const double a0 = 1.0 + alpha;
            b0 = ((1.0 + cw) * 0.5) / a0;
            b1 = (-(1.0 + cw)) / a0;
            b2 = ((1.0 + cw) * 0.5) / a0;
            a1 = (-2.0 * cw) / a0;
            a2 = (1.0 - alpha) / a0;
        }

        void setLowPass (double sr, double freqHz, double q = 0.7071) noexcept
        {
            const double f = juce::jlimit (40.0, sr * 0.44, freqHz);
            const double w0 = kTwoPi * f / sr;
            const double cw = std::cos (w0);
            const double alpha = std::sin (w0) / (2.0 * juce::jmax (0.2, q));
            const double a0 = 1.0 + alpha;
            b0 = ((1.0 - cw) * 0.5) / a0;
            b1 = (1.0 - cw) / a0;
            b2 = ((1.0 - cw) * 0.5) / a0;
            a1 = (-2.0 * cw) / a0;
            a2 = (1.0 - alpha) / a0;
        }

        void setBandPass (double sr, double freqHz, double q = 1.4) noexcept
        {
            const double f = juce::jlimit (40.0, sr * 0.44, freqHz);
            const double w0 = kTwoPi * f / sr;
            const double cw = std::cos (w0);
            const double alpha = std::sin (w0) / (2.0 * juce::jmax (0.2, q));
            const double a0 = 1.0 + alpha;
            b0 = alpha / a0;
            b1 = 0.0;
            b2 = -alpha / a0;
            a1 = (-2.0 * cw) / a0;
            a2 = (1.0 - alpha) / a0;
        }

        void setPeak (double sr, double freqHz, double q, double gainDb) noexcept
        {
            if (std::abs (gainDb) < 0.01)
            {
                setIdentity();
                return;
            }
            const double f = juce::jlimit (20.0, sr * 0.44, freqHz);
            const double A = std::pow (10.0, gainDb / 40.0);
            const double w0 = kTwoPi * f / sr;
            const double cw = std::cos (w0);
            const double alpha = std::sin (w0) / (2.0 * juce::jmax (0.2, q));
            const double a0 = 1.0 + alpha / A;
            b0 = (1.0 + alpha * A) / a0;
            b1 = (-2.0 * cw) / a0;
            b2 = (1.0 - alpha * A) / a0;
            a1 = (-2.0 * cw) / a0;
            a2 = (1.0 - alpha / A) / a0;
        }

        void setHighShelf (double sr, double freqHz, double q, double gainDb) noexcept
        {
            if (std::abs (gainDb) < 0.01)
            {
                setIdentity();
                return;
            }
            const double f = juce::jlimit (40.0, sr * 0.44, freqHz);
            const double A = std::pow (10.0, gainDb / 40.0);
            const double w0 = kTwoPi * f / sr;
            const double cw = std::cos (w0);
            const double alpha = std::sin (w0) / (2.0 * juce::jmax (0.2, q));
            const double twoSqrtAAlpha = 2.0 * std::sqrt (A) * alpha;

            const double a0 = (A + 1.0) - (A - 1.0) * cw + twoSqrtAAlpha;
            b0 = (A * ((A + 1.0) + (A - 1.0) * cw + twoSqrtAAlpha)) / a0;
            b1 = (-2.0 * A * ((A - 1.0) + (A + 1.0) * cw)) / a0;
            b2 = (A * ((A + 1.0) + (A - 1.0) * cw - twoSqrtAAlpha)) / a0;
            a1 = (2.0 * ((A - 1.0) - (A + 1.0) * cw)) / a0;
            a2 = ((A + 1.0) - (A - 1.0) * cw - twoSqrtAAlpha) / a0;
        }

        inline void process (float& l, float& r) noexcept
        {
            const double inL = static_cast<double> (l);
            const double yL  = b0 * inL + z1L;
            z1L = b1 * inL - a1 * yL + z2L;
            z2L = b2 * inL - a2 * yL;
            l = static_cast<float> (yL);

            const double inR = static_cast<double> (r);
            const double yR  = b0 * inR + z1R;
            z1R = b1 * inR - a1 * yR + z2R;
            z2R = b2 * inR - a2 * yR;
            r = static_cast<float> (yR);
        }

        inline float processMono (float x) noexcept
        {
            const double in = static_cast<double> (x);
            const double y  = b0 * in + z1L;
            z1L = b1 * in - a1 * y + z2L;
            z2L = b2 * in - a2 * y;
            return static_cast<float> (y);
        }

        double getMagnitudeAt (double sr, double freqHz) const noexcept
        {
            const double w = kTwoPi * freqHz / sr;
            const double cw = std::cos (w);
            const double sw = std::sin (w);
            const double c2w = std::cos (2.0 * w);
            const double s2w = std::sin (2.0 * w);

            const double numRe = b0 + b1 * cw + b2 * c2w;
            const double numIm = -(b1 * sw + b2 * s2w);
            const double denRe = 1.0 + a1 * cw + a2 * c2w;
            const double denIm = -(a1 * sw + a2 * s2w);

            const double numMag2 = numRe * numRe + numIm * numIm;
            const double denMag2 = juce::jmax (1.0e-12, denRe * denRe + denIm * denIm);
            return std::sqrt (numMag2 / denMag2);
        }
    };

    //==========================================================================
    // One-Pole Filter (for smooth feedback damping and DC blocking)
    //==========================================================================
    struct OnePole
    {
        float z = 0.0f;
        void reset() noexcept { z = 0.0f; }

        inline float processLP (float x, float coeff) noexcept
        {
            z += coeff * (x - z);
            return z;
        }

        inline float processHP (float x, float coeff) noexcept
        {
            z += coeff * (x - z);
            return x - z;
        }
    };

    //==========================================================================
    // Channel Parameters Snapshot (passed per block from APVTS)
    //==========================================================================
    struct ChannelParams
    {
        int   guitarSection = 0;      // 0 = Acustica, 1 = Elettrica
        bool  bypassAll     = false;

        // Module 1: Preamp & EQ
        bool  eqOn          = true;
        float warmth        = 0.22f;  // 0..1
        float hpfHz         = 75.0f;  // 20..220 Hz
        float lowMidDb      = -2.0f;  // -10..+8 dB
        float highMidDb     = 1.2f;   // -8..+8 dB
        float airDb         = 2.2f;   // -6..+10 dB
        float silkOrCab     = 0.30f;  // 0..1 (Acustica: Seta Corde dyn cut; Elettrica: Tono Cab LPF)

        // Module 2: Compressor & Output
        bool  compOn        = true;
        float compThreshDb  = -18.0f; // -36..0 dB
        float compAmount    = 0.42f;  // 0..1
        float compAttackMs  = 22.0f;  // 3..45 ms
        float compMix       = 0.80f;  // 0..1
        float outGainDb     = 0.0f;   // -12..+12 dB

        // Module 4: Delay
        bool  delayOn       = true;
        int   delayType     = 2;      // 0=Slap, 1=1/8(or 1/8D), 2=1/4, 3=Stereo Aria
        float delayMix      = 0.16f;  // 0..1
        float delayFeedback = 0.28f;  // 0..0.82
        float delayTone     = 0.55f;  // 0..1
        float delayDuck     = 0.45f;  // 0..1

        // Module 5: Reverb
        bool  reverbOn      = true;
        int   reverbType    = 0;      // Acustica: 0=WoodRoom,1=Plate,2=Chamber,3=Hall | Elettrica: 0=Spring,1=Plate,2=Room,3=Hall
        float reverbMix     = 0.22f;  // 0..1
        float reverbDecay   = 0.36f;  // 0..1
        float reverbPreDel  = 24.0f;  // 0..90 ms
        float reverbTone    = 0.58f;  // 0..1

        double hostBpm      = 96.0;
    };

    //==========================================================================
    // 1. Preamp & Dual-Voiced EQ Engine
    //==========================================================================
    class PreampEqEngine
    {
    public:
        void prepare (double sr)
        {
            sampleRate = (sr > 8000.0) ? sr : 48000.0;
            reset();
            eqMixSmooth.reset (sampleRate, 0.012);
            warmthSmooth.reset (sampleRate, 0.015);
            sectionSmooth.reset (sampleRate, 0.015);
            eqMixSmooth.setCurrentAndTargetValue (1.0f);
            warmthSmooth.setCurrentAndTargetValue (0.2f);
            sectionSmooth.setCurrentAndTargetValue (0.0f);
        }

        void reset() noexcept
        {
            hpf.reset();
            lowMid.reset();
            highMid.reset();
            highShelf.reset();
            cabLpf.reset();
            silkDyn.reset();
            silkDetect.reset();
            dcL.reset(); dcR.reset();
            elecPreL.reset(); elecPreR.reset();
            silkEnv = 0.0f;
            silkGrDbAtom.store (0.0f, std::memory_order_relaxed);
        }

        void updateFilters (const ChannelParams& p) noexcept
        {
            const bool isElec = (p.guitarSection == 1);
            lastIsElec = isElec;
            lastEqOn   = p.eqOn;

            hpf.setHighPass (sampleRate, p.hpfHz, 0.7071);

            if (! isElec)
            {
                // Acoustic voicing (MARO / Pino Daniele nylon & steel)
                lowMid.setPeak      (sampleRate, 195.0,  1.55, p.lowMidDb);
                highMid.setPeak     (sampleRate, 2800.0, 1.15, p.highMidDb);
                highShelf.setHighShelf (sampleRate, 10500.0, 0.65, p.airDb);
                cabLpf.setIdentity();
                silkDetect.setBandPass (sampleRate, 3850.0, 1.35);
            }
            else
            {
                // Electric voicing (Pino Daniele clean / semi-hollow / blues-jazz)
                lowMid.setPeak      (sampleRate, 280.0,  0.95, p.lowMidDb);
                highMid.setPeak     (sampleRate, 1700.0, 1.05, p.highMidDb);
                highShelf.setHighShelf (sampleRate, 5800.0, 0.72, p.airDb);

                // Tono Cab: smooth speaker roll-off from 16 kHz (0%) down to 3.6 kHz (100%)
                const double cabFreq = 16000.0 * std::pow (3600.0 / 16000.0, static_cast<double> (juce::jlimit (0.0f, 1.0f, p.silkOrCab)));
                if (p.silkOrCab > 0.02f)
                    cabLpf.setLowPass (sampleRate, cabFreq, 0.76);
                else
                    cabLpf.setIdentity();

                silkDyn.setIdentity();
            }

            eqMixSmooth.setTargetValue (p.eqOn ? 1.0f : 0.0f);
            warmthSmooth.setTargetValue (juce::jlimit (0.0f, 1.0f, p.warmth));
            sectionSmooth.setTargetValue (isElec ? 1.0f : 0.0f);
            lastSilkAmt = juce::jlimit (0.0f, 1.0f, p.silkOrCab);
        }

        inline void processSample (float& l, float& r) noexcept
        {
            const float dryL = l;
            const float dryR = r;
            const float eqMix = eqMixSmooth.getNextValue();
            const float warmth = warmthSmooth.getNextValue();
            const float sec = sectionSmooth.getNextValue();

            if (eqMix <= 0.0001f)
                return;

            float wl = l;
            float wr = r;

            // 1. Analog Preamp Warmth (Acoustic transformer clean vs Electric tube breakup)
            if (warmth > 0.005f)
            {
                // Acoustic path: subtle warm 2nd harmonic + gentle transformer polish
                const float acDrive = 1.0f + warmth * 1.45f;
                const float acL = std::tanh (wl * acDrive + 0.06f * warmth * wl * wl) / (0.88f + 0.12f * acDrive);
                const float acR = std::tanh (wr * acDrive + 0.06f * warmth * wr * wr) / (0.88f + 0.12f * acDrive);

                // Electric path: warm tube edge-of-breakup with musical asymmetry
                const float elDrive = 1.0f + warmth * 4.4f;
                const float bias = 0.08f * warmth;
                const float elRawL = std::tanh ((wl + bias * wl * wl) * elDrive);
                const float elRawR = std::tanh ((wr + bias * wr * wr) * elDrive);
                const float elComp = 1.0f / (1.0f + warmth * 1.65f);
                const float elL = elecPreL.processLP (elRawL * elComp, 0.72f);
                const float elR = elecPreR.processLP (elRawR * elComp, 0.72f);

                const float satL = acL + sec * (elL - acL);
                const float satR = acR + sec * (elR - acR);

                // DC block after asymmetric saturation
                const float dcCoeff = static_cast<float> (1.0 - std::exp (-kTwoPi * 12.0 / sampleRate));
                wl = dcL.processHP (satL, dcCoeff);
                wr = dcR.processHP (satR, dcCoeff);
            }

            // 2. 4-Band Voiced EQ
            hpf.process (wl, wr);
            lowMid.process (wl, wr);
            highMid.process (wl, wr);
            highShelf.process (wl, wr);

            // 3. Acoustic Dynamic String Silk OR Electric Cab Tone
            if (! lastIsElec && lastSilkAmt > 0.02f)
            {
                const float mono = 0.5f * (wl + wr);
                const float band = std::abs (silkDetect.processMono (mono));
                const float atk = static_cast<float> (1.0 - std::exp (-1.0 / (0.004 * sampleRate)));
                const float rel = static_cast<float> (1.0 - std::exp (-1.0 / (0.065 * sampleRate)));
                silkEnv += (band > silkEnv ? atk : rel) * (band - silkEnv);

                const float envDb = 20.0f * std::log10 (juce::jmax (1.0e-5f, silkEnv));
                const float threshDb = -26.0f - lastSilkAmt * 14.0f;
                const float overDb = juce::jmax (0.0f, envDb - threshDb);
                const float cutDb = -juce::jmin (6.5f, overDb * (0.28f + 0.35f * lastSilkAmt));

                if (++silkUpdateCounter >= 16)
                {
                    silkUpdateCounter = 0;
                    silkDyn.setPeak (sampleRate, 3750.0, 1.8, static_cast<double> (cutDb));
                    silkGrDbAtom.store (cutDb, std::memory_order_relaxed);
                }
                silkDyn.process (wl, wr);
            }
            else
            {
                cabLpf.process (wl, wr);
                silkGrDbAtom.store (0.0f, std::memory_order_relaxed);
            }

            l = dryL + eqMix * (wl - dryL);
            r = dryR + eqMix * (wr - dryR);
        }

        // Exact magnitude in dB for GUI OLED EQ display (safe to call from UI thread)
        static float computeDisplayMagnitudeDb (const ChannelParams& p, double sr, double freqHz) noexcept
        {
            if (! p.eqOn)
                return 0.0f;

            const double safeSr = (sr > 8000.0) ? sr : 48000.0;
            StereoBiquad f1, f2, f3, f4, f5;
            f1.setHighPass (safeSr, p.hpfHz, 0.7071);

            if (p.guitarSection == 0)
            {
                f2.setPeak      (safeSr, 195.0,   1.55, p.lowMidDb);
                f3.setPeak      (safeSr, 2800.0,  1.15, p.highMidDb);
                f4.setHighShelf (safeSr, 10500.0, 0.65, p.airDb);
                f5.setIdentity();
            }
            else
            {
                f2.setPeak      (safeSr, 280.0,  0.95, p.lowMidDb);
                f3.setPeak      (safeSr, 1700.0, 1.05, p.highMidDb);
                f4.setHighShelf (safeSr, 5800.0, 0.72, p.airDb);
                if (p.silkOrCab > 0.02f)
                {
                    const double cabFreq = 16000.0 * std::pow (3600.0 / 16000.0, static_cast<double> (juce::jlimit (0.0f, 1.0f, p.silkOrCab)));
                    f5.setLowPass (safeSr, cabFreq, 0.76);
                }
                else
                {
                    f5.setIdentity();
                }
            }

            const double mag = f1.getMagnitudeAt (safeSr, freqHz)
                             * f2.getMagnitudeAt (safeSr, freqHz)
                             * f3.getMagnitudeAt (safeSr, freqHz)
                             * f4.getMagnitudeAt (safeSr, freqHz)
                             * f5.getMagnitudeAt (safeSr, freqHz);
            return static_cast<float> (20.0 * std::log10 (juce::jmax (1.0e-4, mag)));
        }

        float getSilkReductionDb() const noexcept { return silkGrDbAtom.load (std::memory_order_relaxed); }

    private:
        double sampleRate = 48000.0;
        StereoBiquad hpf, lowMid, highMid, highShelf, cabLpf, silkDyn, silkDetect;
        OnePole dcL, dcR, elecPreL, elecPreR;
        juce::SmoothedValue<float> eqMixSmooth, warmthSmooth, sectionSmooth;
        float silkEnv = 0.0f;
        float lastSilkAmt = 0.0f;
        int silkUpdateCounter = 0;
        bool lastIsElec = false;
        bool lastEqOn = true;
        std::atomic<float> silkGrDbAtom { 0.0f };
    };

    //==========================================================================
    // 2. Dual-Voiced Guitar Compressor (Optical Acoustic / Studio FET Electric)
    //==========================================================================
    class GuitarCompressorEngine
    {
    public:
        void prepare (double sr)
        {
            sampleRate = (sr > 8000.0) ? sr : 48000.0;
            reset();
            onSmooth.reset (sampleRate, 0.012);
            mixSmooth.reset (sampleRate, 0.012);
            onSmooth.setCurrentAndTargetValue (1.0f);
            mixSmooth.setCurrentAndTargetValue (0.8f);
        }

        void reset() noexcept
        {
            envFastDb = -90.0f;
            envSlowDb = -90.0f;
            scHpf.reset();
            scHpf.setHighPass (sampleRate, 110.0, 0.7071);
            grDbAtom.store (0.0f, std::memory_order_relaxed);
        }

        void update (const ChannelParams& p) noexcept
        {
            isElectric = (p.guitarSection == 1);
            threshDb   = juce::jlimit (-36.0f, 0.0f, p.compThreshDb);
            amount     = juce::jlimit (0.0f, 1.0f, p.compAmount);
            attackMs   = juce::jlimit (2.0f, 50.0f, p.compAttackMs);
            onSmooth.setTargetValue  (p.compOn ? 1.0f : 0.0f);
            mixSmooth.setTargetValue (juce::jlimit (0.0f, 1.0f, p.compMix));
        }

        inline void processSample (float& l, float& r) noexcept
        {
            const float on  = onSmooth.getNextValue();
            const float mix = mixSmooth.getNextValue();
            if (on <= 0.0001f || amount <= 0.001f)
            {
                grDbAtom.store (0.0f, std::memory_order_relaxed);
                return;
            }

            const float dryL = l;
            const float dryR = r;

            // Sidechain HPF at 110 Hz so guitar body resonance never pumps the compressor
            const float scMono = scHpf.processMono (0.5f * (l + r));
            const float detLin = juce::jmax (std::abs (scMono), 0.75f * juce::jmax (std::abs (l), std::abs (r)));
            const float inDb   = 20.0f * std::log10 (juce::jmax (1.0e-5f, detLin));

            // Dual-stage musical envelope (Opto has dual-stage release; FET is snappier)
            const float effAtkMs = isElectric ? (attackMs * 0.65f) : (attackMs * 1.15f);
            const float relFastMs = isElectric ? 55.0f : 95.0f;
            const float relSlowMs = isElectric ? 140.0f : 260.0f;

            const float atkCoeff  = std::exp (-1.0f / static_cast<float> (juce::jmax (1.0, effAtkMs * 0.001 * sampleRate)));
            const float relFCoeff = std::exp (-1.0f / static_cast<float> (juce::jmax (1.0, relFastMs * 0.001 * sampleRate)));
            const float relSCoeff = std::exp (-1.0f / static_cast<float> (juce::jmax (1.0, relSlowMs * 0.001 * sampleRate)));

            if (inDb > envFastDb)
                envFastDb = atkCoeff * envFastDb + (1.0f - atkCoeff) * inDb;
            else
                envFastDb = relFCoeff * envFastDb + (1.0f - relFCoeff) * inDb;

            if (inDb > envSlowDb)
                envSlowDb = atkCoeff * envSlowDb + (1.0f - atkCoeff) * inDb;
            else
                envSlowDb = relSCoeff * envSlowDb + (1.0f - relSCoeff) * inDb;

            const float envDb = isElectric ? (0.78f * envFastDb + 0.22f * envSlowDb)
                                           : (0.45f * envFastDb + 0.55f * envSlowDb);

            // Soft-knee gain computer
            const float ratio = isElectric ? (1.8f + amount * 4.7f) : (1.5f + amount * 2.5f);
            const float knee  = isElectric ? 4.5f : 8.5f;
            const float over  = envDb - threshDb;

            float grDb = 0.0f;
            if (over > -knee * 0.5f)
            {
                const float slope = 1.0f - 1.0f / ratio;
                if (over < knee * 0.5f)
                {
                    const float x = over + knee * 0.5f;
                    grDb = -(slope * x * x) / (2.0f * knee);
                }
                else
                {
                    grDb = -slope * over;
                }
            }

            grDb = juce::jlimit (-18.0f, 0.0f, grDb);

            // Musical Auto-Gain compensation (keeps acoustic/electric level matched)
            const float autoMakeupDb = juce::jlimit (0.0f, 6.5f, (-threshDb - 10.0f) * 0.14f * amount);
            const float gainLin = std::pow (10.0f, (grDb + autoMakeupDb) / 20.0f);

            const float compL = dryL * gainLin;
            const float compR = dryR * gainLin;

            const float effMix = on * mix;
            l = dryL + effMix * (compL - dryL);
            r = dryR + effMix * (compR - dryR);

            grDbAtom.store (grDb * effMix, std::memory_order_relaxed);
        }

        float getGainReductionDb() const noexcept { return grDbAtom.load (std::memory_order_relaxed); }

    private:
        double sampleRate = 48000.0;
        StereoBiquad scHpf;
        juce::SmoothedValue<float> onSmooth, mixSmooth;
        float envFastDb = -90.0f, envSlowDb = -90.0f;
        float threshDb = -18.0f, amount = 0.4f, attackMs = 22.0f;
        bool isElectric = false;
        std::atomic<float> grDbAtom { 0.0f };
    };

    //==========================================================================
    // 3. Dedicated Guitar Delay (Tape Slap / 1/8 / 1/4 / Stereo Aria + Ducking)
    //==========================================================================
    class GuitarDelayEngine
    {
    public:
        void prepare (double sr)
        {
            sampleRate = (sr > 8000.0) ? sr : 48000.0;
            // Up to 2.2 seconds stereo delay on HEAP
            maxDelaySamples = static_cast<int> (std::ceil (sampleRate * 2.2)) + 16;
            bufL.assign (static_cast<size_t> (maxDelaySamples), 0.0f);
            bufR.assign (static_cast<size_t> (maxDelaySamples), 0.0f);
            reset();

            onSmooth.reset (sampleRate, 0.015);
            mixSmooth.reset (sampleRate, 0.015);
            timeLSmooth.reset (sampleRate, 0.045);
            timeRSmooth.reset (sampleRate, 0.045);
            fbSmooth.reset (sampleRate, 0.015);

            onSmooth.setCurrentAndTargetValue (1.0f);
            mixSmooth.setCurrentAndTargetValue (0.16f);
            timeLSmooth.setCurrentAndTargetValue (static_cast<float> (sampleRate * 0.35));
            timeRSmooth.setCurrentAndTargetValue (static_cast<float> (sampleRate * 0.36));
            fbSmooth.setCurrentAndTargetValue (0.28f);
        }

        void reset() noexcept
        {
            std::fill (bufL.begin(), bufL.end(), 0.0f);
            std::fill (bufR.begin(), bufR.end(), 0.0f);
            writePos = 0;
            lpfL.reset(); lpfR.reset();
            hpfL.reset(); hpfR.reset();
            duckEnv = 0.0f;
            lfoPhase = 0.0;
        }

        void update (const ChannelParams& p) noexcept
        {
            const double bpm = juce::jlimit (45.0, 220.0, p.hostBpm);
            const double beatSec = 60.0 / bpm;
            const bool isElec = (p.guitarSection == 1);

            double secL = 0.35, secR = 0.36;
            pingPong = false;

            switch (juce::jlimit (0, 3, p.delayType))
            {
                case 0: // Nastro Slap (classic warm slapback)
                    secL = isElec ? 0.105 : 0.088;
                    secR = isElec ? 0.118 : 0.101;
                    break;
                case 1: // Acustica: 1/8 Morbido | Elettrica: 1/8 Puntato (Dotted)
                    secL = isElec ? (beatSec * 0.75) : (beatSec * 0.50);
                    secR = secL * 1.018;
                    break;
                case 2: // 1/4 Cantautore / Blues-Jazz
                    secL = beatSec;
                    secR = beatSec * 1.014;
                    break;
                case 3: // Stereo Aria / Ambient Ping-Pong
                    secL = beatSec * 0.75;
                    secR = beatSec * 1.00;
                    pingPong = true;
                    break;
                default:
                    break;
            }

            const float maxSec = 2.0f;
            const float sampL = static_cast<float> (juce::jlimit (0.015, static_cast<double> (maxSec), secL) * sampleRate);
            const float sampR = static_cast<float> (juce::jlimit (0.015, static_cast<double> (maxSec), secR) * sampleRate);

            onSmooth.setTargetValue    (p.delayOn ? 1.0f : 0.0f);
            mixSmooth.setTargetValue   (juce::jlimit (0.0f, 0.85f, p.delayMix));
            timeLSmooth.setTargetValue (sampL);
            timeRSmooth.setTargetValue (sampR);
            fbSmooth.setTargetValue    (juce::jlimit (0.0f, 0.80f, p.delayFeedback));

            const double lpHz = 1400.0 + static_cast<double> (juce::jlimit (0.0f, 1.0f, p.delayTone)) * 8200.0;
            lpCoeff = static_cast<float> (1.0 - std::exp (-kTwoPi * lpHz / sampleRate));
            hpCoeff = static_cast<float> (1.0 - std::exp (-kTwoPi * 115.0 / sampleRate));
            duckAmt = juce::jlimit (0.0f, 1.0f, p.delayDuck);
        }

        inline void processSample (float& l, float& r) noexcept
        {
            if (maxDelaySamples < 32)
                return;

            const float on  = onSmooth.getNextValue();
            const float mix = mixSmooth.getNextValue();
            const float dL  = timeLSmooth.getNextValue();
            const float dR  = timeRSmooth.getNextValue();
            const float fb  = fbSmooth.getNextValue();

            // Subtle tape wow/flutter modulation (keeps repeats organic, never metallic)
            lfoPhase += 0.42 / sampleRate;
            if (lfoPhase >= 1.0) lfoPhase -= 1.0;
            const float modSamp = static_cast<float> (std::sin (kTwoPi * lfoPhase) * (0.00055 * sampleRate));

            auto readFrac = [&] (const std::vector<float>& b, float delaySamp) noexcept -> float
            {
                const float clamped = juce::jlimit (2.0f, static_cast<float> (maxDelaySamples - 4), delaySamp);
                float rp = static_cast<float> (writePos) - clamped;
                if (rp < 0.0f) rp += static_cast<float> (maxDelaySamples);
                const int i0 = static_cast<int> (rp) % maxDelaySamples;
                const int i1 = (i0 + 1) % maxDelaySamples;
                const float f = rp - std::floor (rp);
                return b[static_cast<size_t> (i0)] + f * (b[static_cast<size_t> (i1)] - b[static_cast<size_t> (i0)]);
            };

            float tapL = readFrac (bufL, dL + modSamp);
            float tapR = readFrac (bufR, dR - modSamp);

            // Warm analog tone filtering inside feedback path
            tapL = lpfL.processLP (hpfL.processHP (tapL, hpCoeff), lpCoeff);
            tapR = lpfR.processLP (hpfR.processHP (tapR, hpCoeff), lpCoeff);

            // Soft tape saturation inside feedback to prevent runaway
            const float feedInL = pingPong ? (0.5f * (l + r) + tapR * fb) : (l + tapL * fb);
            const float feedInR = pingPong ? (tapL * fb)                  : (r + tapR * fb);

            bufL[static_cast<size_t> (writePos)] = std::tanh (sanitizeSample (feedInL) * 0.95f);
            bufR[static_cast<size_t> (writePos)] = std::tanh (sanitizeSample (feedInR) * 0.95f);

            if (++writePos >= maxDelaySamples)
                writePos = 0;

            // Intelligent guitar ducking (keeps chords crystal-clear while playing)
            const float dryLevel = 0.5f * (std::abs (l) + std::abs (r));
            const float dAtk = static_cast<float> (1.0 - std::exp (-1.0 / (0.012 * sampleRate)));
            const float dRel = static_cast<float> (1.0 - std::exp (-1.0 / (0.240 * sampleRate)));
            duckEnv += (dryLevel > duckEnv ? dAtk : dRel) * (dryLevel - duckEnv);
            const float duckGain = 1.0f / (1.0f + duckEnv * duckAmt * 7.5f);

            const float wetGain = on * mix * duckGain;
            l += tapL * wetGain;
            r += tapR * wetGain;
        }

    private:
        double sampleRate = 48000.0;
        int maxDelaySamples = 0;
        int writePos = 0;
        std::vector<float> bufL, bufR;
        OnePole lpfL, lpfR, hpfL, hpfR;
        juce::SmoothedValue<float> onSmooth, mixSmooth, timeLSmooth, timeRSmooth, fbSmooth;
        float lpCoeff = 0.35f, hpCoeff = 0.01f, duckAmt = 0.45f, duckEnv = 0.0f;
        double lfoPhase = 0.0;
        bool pingPong = false;
    };

    //==========================================================================
    // 4. Dedicated Guitar Reverb (8-Channel FDN: Wood Room / Spring / Plate / Chamber / Hall)
    //==========================================================================
    class GuitarReverbEngine
    {
    public:
        static constexpr int kNumLines = 8;

        void prepare (double sr)
        {
            sampleRate = (sr > 8000.0) ? sr : 48000.0;
            const double scale = sampleRate / 48000.0;

            // Mutually prime FDN delay line lengths (base at 48 kHz)
            static constexpr int kBaseLens[kNumLines] = { 1307, 1619, 1931, 2267, 2591, 2953, 3329, 3761 };
            for (int i = 0; i < kNumLines; ++i)
            {
                lineLen[i] = juce::jmax (128, static_cast<int> (std::round (kBaseLens[i] * scale)));
                fdnBuf[i].assign (static_cast<size_t> (lineLen[i] + 64), 0.0f);
                fdnPos[i] = 0;
            }

            // 4-stage input diffuser + spring dispersion allpasses (heap-allocated)
            static constexpr int kDiffLens[4] = { 149, 239, 347, 463 };
            for (int i = 0; i < 4; ++i)
            {
                diffLen[i] = juce::jmax (32, static_cast<int> (std::round (kDiffLens[i] * scale)));
                diffBufL[i].assign (static_cast<size_t> (diffLen[i]), 0.0f);
                diffBufR[i].assign (static_cast<size_t> (diffLen[i]), 0.0f);
                diffPos[i] = 0;
            }

            // Pre-delay up to 110 ms
            preDelayMax = static_cast<int> (std::ceil (sampleRate * 0.12)) + 16;
            preBufL.assign (static_cast<size_t> (preDelayMax), 0.0f);
            preBufR.assign (static_cast<size_t> (preDelayMax), 0.0f);
            prePos = 0;

            reset();

            onSmooth.reset (sampleRate, 0.015);
            mixSmooth.reset (sampleRate, 0.015);
            preSmooth.reset (sampleRate, 0.025);
            onSmooth.setCurrentAndTargetValue (1.0f);
            mixSmooth.setCurrentAndTargetValue (0.22f);
            preSmooth.setCurrentAndTargetValue (static_cast<float> (sampleRate * 0.024));
        }

        void reset() noexcept
        {
            for (int i = 0; i < kNumLines; ++i)
            {
                std::fill (fdnBuf[i].begin(), fdnBuf[i].end(), 0.0f);
                fdnPos[i] = 0;
                dampLp[i].reset();
                dampHp[i].reset();
            }
            for (int i = 0; i < 4; ++i)
            {
                std::fill (diffBufL[i].begin(), diffBufL[i].end(), 0.0f);
                std::fill (diffBufR[i].begin(), diffBufR[i].end(), 0.0f);
                diffPos[i] = 0;
            }
            std::fill (preBufL.begin(), preBufL.end(), 0.0f);
            std::fill (preBufR.begin(), preBufR.end(), 0.0f);
            prePos = 0;
            lfoPhase = 0.0;
            springPhase = 0.0;
            clarityEnv = 0.0f;
        }

        void update (const ChannelParams& p) noexcept
        {
            const bool isElec = (p.guitarSection == 1);
            const int mode = juce::jlimit (0, 3, p.reverbType);
            const float dec = juce::jlimit (0.0f, 1.0f, p.reverbDecay);
            const float tone = juce::jlimit (0.0f, 1.0f, p.reverbTone);

            isSpringMode = (isElec && mode == 0);

            // Calibrated RT60 and coloration per room/type
            float baseRt60 = 1.4f;
            float hpHz = 220.0f;
            float lpBase = 4800.0f;
            sizeScale = 1.0f;
            diffGain = 0.58f;

            if (isSpringMode)
            {
                // Classic vintage spring tank for clean/blues electric guitar
                baseRt60 = 0.75f + dec * 2.10f;
                hpHz = 260.0f;
                lpBase = 2400.0f + tone * 3400.0f;
                sizeScale = 0.58f;
                diffGain = 0.72f; // strong dispersive allpass drip
            }
            else if (mode == 0)
            {
                // Acoustic Wood Room (intimate, MARO hortela vibe)
                baseRt60 = 0.42f + dec * 1.35f;
                hpHz = 185.0f;
                lpBase = 2600.0f + tone * 5800.0f;
                sizeScale = 0.56f;
                diffGain = 0.52f;
            }
            else if (mode == 1)
            {
                // Warm Vintage Plate (silky dense tail)
                baseRt60 = 0.85f + dec * 2.70f;
                hpHz = 280.0f;
                lpBase = 3200.0f + tone * 6800.0f;
                sizeScale = 0.82f;
                diffGain = 0.65f;
            }
            else if (mode == 2)
            {
                // Studio Chamber (rich enveloping wood/stone chamber)
                baseRt60 = 0.95f + dec * 2.90f;
                hpHz = 210.0f;
                lpBase = 2400.0f + tone * 6200.0f;
                sizeScale = 0.92f;
                diffGain = 0.60f;
            }
            else
            {
                // Intimate Concert Hall (wide lush decay for solo guitar)
                baseRt60 = 1.35f + dec * 4.20f;
                hpHz = 190.0f;
                lpBase = 2200.0f + tone * 6400.0f;
                sizeScale = 1.0f;
                diffGain = 0.62f;
            }

            // Compute per-line decay gain for target RT60: g = 10^(-3 * delaySec / RT60)
            for (int i = 0; i < kNumLines; ++i)
            {
                const double dSec = (static_cast<double> (lineLen[i]) * static_cast<double> (sizeScale)) / sampleRate;
                const float g = static_cast<float> (std::pow (10.0, (-3.0 * dSec) / static_cast<double> (juce::jmax (0.25f, baseRt60))));
                lineGain[i] = juce::jlimit (0.15f, 0.965f, g);
            }

            lpCoeff = static_cast<float> (1.0 - std::exp (-kTwoPi * static_cast<double> (lpBase) / sampleRate));
            hpCoeff = static_cast<float> (1.0 - std::exp (-kTwoPi * static_cast<double> (hpHz) / sampleRate));

            onSmooth.setTargetValue  (p.reverbOn ? 1.0f : 0.0f);
            mixSmooth.setTargetValue (juce::jlimit (0.0f, 0.85f, p.reverbMix));
            preSmooth.setTargetValue (static_cast<float> (juce::jlimit (0.0, 0.095, static_cast<double> (p.reverbPreDel) * 0.001) * sampleRate));
        }

        inline void processSample (float& l, float& r) noexcept
        {
            if (preDelayMax < 16)
                return;

            const float on  = onSmooth.getNextValue();
            const float mix = mixSmooth.getNextValue();
            const float pre = preSmooth.getNextValue();

            // Write pre-delay
            preBufL[static_cast<size_t> (prePos)] = sanitizeSample (l);
            preBufR[static_cast<size_t> (prePos)] = sanitizeSample (r);

            int preRead = prePos - static_cast<int> (pre);
            while (preRead < 0) preRead += preDelayMax;
            float inL = preBufL[static_cast<size_t> (preRead % preDelayMax)];
            float inR = preBufR[static_cast<size_t> (preRead % preDelayMax)];
            if (++prePos >= preDelayMax) prePos = 0;

            // 4-stage Allpass Input Diffusion (doubles as dispersive spring drip in Spring mode)
            for (int d = 0; d < 4; ++d)
            {
                const int idx = diffPos[d];
                const float dl = diffBufL[d][static_cast<size_t> (idx)];
                const float dr = diffBufR[d][static_cast<size_t> (idx)];

                const float vl = inL - diffGain * dl;
                const float vr = inR - diffGain * dr;
                diffBufL[d][static_cast<size_t> (idx)] = vl;
                diffBufR[d][static_cast<size_t> (idx)] = vr;
                inL = dl + diffGain * vl;
                inR = dr + diffGain * vr;

                if (++diffPos[d] >= diffLen[d])
                    diffPos[d] = 0;
            }

            // Gentle LFO modulation on FDN read taps (prevents metallic ringing)
            lfoPhase += 0.31 / sampleRate;
            if (lfoPhase >= 1.0) lfoPhase -= 1.0;

            float x[kNumLines];
            for (int i = 0; i < kNumLines; ++i)
            {
                const int bufSz = static_cast<int> (fdnBuf[i].size());
                const float mod = static_cast<float> (std::sin (kTwoPi * (lfoPhase + i * 0.125)) * (isSpringMode ? 1.8 : 4.5));
                const float effLen = juce::jlimit (32.0f, static_cast<float> (bufSz - 8),
                                                   static_cast<float> (lineLen[i]) * sizeScale + mod);

                float rp = static_cast<float> (fdnPos[i]) - effLen;
                while (rp < 0.0f) rp += static_cast<float> (bufSz);
                const int i0 = static_cast<int> (rp) % bufSz;
                const int i1 = (i0 + 1) % bufSz;
                const float frac = rp - std::floor (rp);
                const float raw = fdnBuf[i][static_cast<size_t> (i0)]
                                + frac * (fdnBuf[i][static_cast<size_t> (i1)] - fdnBuf[i][static_cast<size_t> (i0)]);

                // Warm Abbey-style Abbey EQ inside loop (HPF + LPF)
                float filtered = dampLp[i].processLP (dampHp[i].processHP (raw, hpCoeff), lpCoeff);
                x[i] = filtered * lineGain[i];
            }

            // Orthogonal Householder Feedback Matrix (energy-preserving, dense, ultra-clean)
            float sum = 0.0f;
            for (int i = 0; i < kNumLines; ++i)
                sum += x[i];
            const float avg2 = sum * (2.0f / static_cast<float> (kNumLines));

            for (int i = 0; i < kNumLines; ++i)
            {
                const float inj = ((i & 1) == 0) ? (inL * 0.38f) : (inR * 0.38f);
                const float fbVal = std::tanh ((x[i] - avg2 + inj) * 0.96f);
                fdnBuf[i][static_cast<size_t> (fdnPos[i])] = sanitizeSample (fbVal);
                if (++fdnPos[i] >= static_cast<int> (fdnBuf[i].size()))
                    fdnPos[i] = 0;
            }

            // Stereo Decorrelated Output Tap Mix
            float wetL = 0.30f * (x[0] + x[2] - x[4] + x[6]);
            float wetR = 0.30f * (x[1] - x[3] + x[5] + x[7]);

            if (isSpringMode)
            {
                // Spring tank is slightly narrower and centered like a real guitar amp spring
                const float mid  = 0.5f * (wetL + wetR);
                const float side = 0.5f * (wetL - wetR) * 0.42f;
                wetL = mid + side;
                wetR = mid - side;
            }

            // Subtle clarity ducking (~15%) so reverb blossoms warmly around fingerpicking
            const float dryLv = 0.5f * (std::abs (l) + std::abs (r));
            const float cAtk = static_cast<float> (1.0 - std::exp (-1.0 / (0.015 * sampleRate)));
            const float cRel = static_cast<float> (1.0 - std::exp (-1.0 / (0.280 * sampleRate)));
            clarityEnv += (dryLv > clarityEnv ? cAtk : cRel) * (dryLv - clarityEnv);
            const float clarityGain = 1.0f / (1.0f + clarityEnv * 1.1f);

            const float w = on * mix * clarityGain;
            l = l * (1.0f - 0.25f * w) + wetL * w;
            r = r * (1.0f - 0.25f * w) + wetR * w;
        }

    private:
        double sampleRate = 48000.0;
        std::array<std::vector<float>, kNumLines> fdnBuf;
        std::array<int, kNumLines> lineLen {};
        std::array<int, kNumLines> fdnPos {};
        std::array<float, kNumLines> lineGain {};
        std::array<OnePole, kNumLines> dampLp, dampHp;

        std::array<std::vector<float>, 4> diffBufL, diffBufR;
        std::array<int, 4> diffLen {};
        std::array<int, 4> diffPos {};

        std::vector<float> preBufL, preBufR;
        int preDelayMax = 0, prePos = 0;

        juce::SmoothedValue<float> onSmooth, mixSmooth, preSmooth;
        float lpCoeff = 0.35f, hpCoeff = 0.02f, sizeScale = 0.8f, diffGain = 0.58f;
        float clarityEnv = 0.0f;
        double lfoPhase = 0.0, springPhase = 0.0;
        bool isSpringMode = false;
    };

    //==========================================================================
    // Master Guitar Channel Strip Engine (combines all stages + meters)
    //==========================================================================
    class GuitarChannelEngine
    {
    public:
        static constexpr int kGrHistorySize = 140;

        void prepare (double sr)
        {
            sampleRate = (sr > 8000.0) ? sr : 48000.0;
            preampEq.prepare (sampleRate);
            comp.prepare (sampleRate);
            delay.prepare (sampleRate);
            reverb.prepare (sampleRate);
            outGainSmooth.reset (sampleRate, 0.015);
            outGainSmooth.setCurrentAndTargetValue (1.0f);
            bypassSmooth.reset (sampleRate, 0.012);
            bypassSmooth.setCurrentAndTargetValue (0.0f);
            std::fill (grHistory.begin(), grHistory.end(), 0.0f);
            grWriteIdx.store (0, std::memory_order_relaxed);
        }

        void reset() noexcept
        {
            preampEq.reset();
            comp.reset();
            delay.reset();
            reverb.reset();
        }

        void processChannelBlock (juce::AudioBuffer<float>& buffer, const ChannelParams& p) noexcept
        {
            const int numSamples = buffer.getNumSamples();
            const int numCh = buffer.getNumChannels();
            if (numSamples <= 0 || numCh <= 0)
                return;

            preampEq.updateFilters (p);
            comp.update (p);
            delay.update (p);
            reverb.update (p);

            outGainSmooth.setTargetValue (juce::Decibels::decibelsToGain (juce::jlimit (-12.0f, 12.0f, p.outGainDb)));
            bypassSmooth.setTargetValue  (p.bypassAll ? 1.0f : 0.0f);

            float* chL = buffer.getWritePointer (0);
            float* chR = (numCh > 1) ? buffer.getWritePointer (1) : nullptr;

            float inPeakL = 0.0f, inPeakR = 0.0f;
            float outPeakL = 0.0f, outPeakR = 0.0f;

            for (int i = 0; i < numSamples; ++i)
            {
                const float rawL = sanitizeSample (chL[i]);
                const float rawR = (chR != nullptr) ? sanitizeSample (chR[i]) : rawL;

                inPeakL = juce::jmax (inPeakL, std::abs (rawL));
                inPeakR = juce::jmax (inPeakR, std::abs (rawR));

                float l = rawL;
                float r = rawR;

                preampEq.processSample (l, r);
                comp.processSample     (l, r);
                delay.processSample    (l, r);
                reverb.processSample   (l, r);

                const float outG = outGainSmooth.getNextValue();
                l *= outG;
                r *= outG;

                // Soft safety headroom protection (transparent up to -0.5 dBFS, never clips harsh)
                if (std::abs (l) > 0.94f) l = 0.94f * std::tanh (l / 0.94f);
                if (std::abs (r) > 0.94f) r = 0.94f * std::tanh (r / 0.94f);

                const float byp = bypassSmooth.getNextValue();
                const float finL = sanitizeSample (l + byp * (rawL - l));
                const float finR = sanitizeSample (r + byp * (rawR - r));

                chL[i] = finL;
                if (chR != nullptr)
                    chR[i] = finR;

                outPeakL = juce::jmax (outPeakL, std::abs (finL));
                outPeakR = juce::jmax (outPeakR, std::abs (finR));
            }

            // Smooth metering update
            auto smoothMeter = [] (std::atomic<float>& atom, float peak) noexcept
            {
                const float prev = atom.load (std::memory_order_relaxed);
                const float next = (peak > prev) ? (prev + 0.65f * (peak - prev)) : (prev * 0.86f);
                atom.store (next, std::memory_order_relaxed);
            };
            smoothMeter (inLevelL,  inPeakL);
            smoothMeter (inLevelR,  inPeakR);
            smoothMeter (outLevelL, outPeakL);
            smoothMeter (outLevelR, outPeakR);

            // Push GR history point
            const int idx = grWriteIdx.load (std::memory_order_relaxed);
            grHistory[static_cast<size_t> (idx)] = p.bypassAll ? 0.0f : comp.getGainReductionDb();
            grWriteIdx.store ((idx + 1) % kGrHistorySize, std::memory_order_relaxed);
        }

        float getInLevelL()  const noexcept { return inLevelL.load (std::memory_order_relaxed); }
        float getInLevelR()  const noexcept { return inLevelR.load (std::memory_order_relaxed); }
        float getOutLevelL() const noexcept { return outLevelL.load (std::memory_order_relaxed); }
        float getOutLevelR() const noexcept { return outLevelR.load (std::memory_order_relaxed); }
        float getCompGrDb()  const noexcept { return comp.getGainReductionDb(); }
        float getSilkGrDb()  const noexcept { return preampEq.getSilkReductionDb(); }

        void copyGrHistory (std::array<float, kGrHistorySize>& dst) const noexcept
        {
            const int head = grWriteIdx.load (std::memory_order_relaxed);
            for (int i = 0; i < kGrHistorySize; ++i)
                dst[static_cast<size_t> (i)] = grHistory[static_cast<size_t> ((head + i) % kGrHistorySize)];
        }

    private:
        double sampleRate = 48000.0;
        PreampEqEngine preampEq;
        GuitarCompressorEngine comp;
        GuitarDelayEngine delay;
        GuitarReverbEngine reverb;
        juce::SmoothedValue<float> outGainSmooth, bypassSmooth;

        std::atomic<float> inLevelL { 0.0f }, inLevelR { 0.0f };
        std::atomic<float> outLevelL { 0.0f }, outLevelR { 0.0f };
        std::array<float, kGrHistorySize> grHistory {};
        std::atomic<int> grWriteIdx { 0 };
    };
}
