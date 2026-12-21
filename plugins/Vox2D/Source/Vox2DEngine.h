#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <vector>
#include <cmath>
#include <algorithm>

namespace Vox2D
{
    //==============================================================================
    // Biquad Filter (Zero-Allocation, Realtime-Safe, Stability Clamped)
    //==============================================================================
    struct Biquad
    {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f;
        float z1L = 0.0f, z2L = 0.0f;
        float z1R = 0.0f, z2R = 0.0f;

        void reset() noexcept
        {
            z1L = z2L = z1R = z2R = 0.0f;
        }

        void makeHighPass (double sr, float freq, float q = 0.7071f) noexcept
        {
            freq = juce::jlimit (20.0f, static_cast<float> (sr * 0.44), freq);
            q    = juce::jlimit (0.2f, 10.0f, q);
            const float w0 = juce::MathConstants<float>::twoPi * freq / static_cast<float> (sr);
            const float cosw = std::cos (w0);
            const float sinw = std::sin (w0);
            const float alpha = sinw / (2.0f * q);
            const float a0Inv = 1.0f / (1.0f + alpha);

            b0 = ((1.0f + cosw) * 0.5f) * a0Inv;
            b1 = -(1.0f + cosw) * a0Inv;
            b2 = b0;
            a1 = (-2.0f * cosw) * a0Inv;
            a2 = (1.0f - alpha) * a0Inv;
        }

        void makeLowPass (double sr, float freq, float q = 0.7071f) noexcept
        {
            freq = juce::jlimit (40.0f, static_cast<float> (sr * 0.44), freq);
            q    = juce::jlimit (0.2f, 10.0f, q);
            const float w0 = juce::MathConstants<float>::twoPi * freq / static_cast<float> (sr);
            const float cosw = std::cos (w0);
            const float sinw = std::sin (w0);
            const float alpha = sinw / (2.0f * q);
            const float a0Inv = 1.0f / (1.0f + alpha);

            b1 = (1.0f - cosw) * a0Inv;
            b0 = b1 * 0.5f;
            b2 = b0;
            a1 = (-2.0f * cosw) * a0Inv;
            a2 = (1.0f - alpha) * a0Inv;
        }

        void makePeak (double sr, float freq, float q, float gainDb) noexcept
        {
            freq = juce::jlimit (40.0f, static_cast<float> (sr * 0.44), freq);
            q    = juce::jlimit (0.2f, 12.0f, q);
            const float A = std::pow (10.0f, gainDb / 40.0f);
            const float w0 = juce::MathConstants<float>::twoPi * freq / static_cast<float> (sr);
            const float cosw = std::cos (w0);
            const float sinw = std::sin (w0);
            const float alpha = sinw / (2.0f * q);
            const float a0Inv = 1.0f / (1.0f + alpha / A);

            b0 = (1.0f + alpha * A) * a0Inv;
            b1 = (-2.0f * cosw) * a0Inv;
            b2 = (1.0f - alpha * A) * a0Inv;
            a1 = b1;
            a2 = (1.0f - alpha / A) * a0Inv;
        }

        inline float processL (float x) noexcept
        {
            const float y = b0 * x + z1L;
            z1L = b1 * x - a1 * y + z2L;
            z2L = b2 * x - a2 * y;
            return std::isfinite (y) ? y : 0.0f;
        }

        inline float processR (float x) noexcept
        {
            const float y = b0 * x + z1R;
            z1R = b1 * x - a1 * y + z2R;
            z2R = b2 * x - a2 * y;
            return std::isfinite (y) ? y : 0.0f;
        }
    };

    //==============================================================================
    // Pitch-Synchronous WSOLA Splice Shifter (For Lead Vocal Auto-Tune)
    // - Single pure tap ~85-100% of the time -> ZERO comb filtering, 100% full body!
    // - Phase-locked WSOLA micro-correlation on every period splice -> ZERO audio
    //   dropouts or phase cancellations even during fast note jumps & vibrato!
    // - At pitchRatio == 1.0 (consonants / on-pitch): pure unity pass-through!
    //==============================================================================
    struct PitchSyncSpliceShifter
    {
        static constexpr int kBufSize = 8192;
        static constexpr int kBufMask = kBufSize - 1;

        std::vector<float> buffer = std::vector<float> (kBufSize, 0.0f);
        int   writePos   = 0;
        float delay      = 8.0f;
        float oldDelay   = 8.0f;
        float minDelay   = 6.0f;
        float maxDelay   = 1280.0f;
        bool  xfadeActive = false;
        int   xfadePos    = 0;
        int   xfadeLen    = 160;
        double sampleRate = 48000.0;

        void prepare (double sr) noexcept
        {
            sampleRate = (sr > 8000.0) ? sr : 48000.0;
            std::fill (buffer.begin(), buffer.end(), 0.0f);
            writePos    = 0;
            // 160-sample safety floor (~3.3ms @ 48kHz) guarantees oldDelay NEVER hits
            // the 3-sample hard clamp during a crossfade even on fast upward shifts!
            minDelay    = juce::jlimit (120.0f, 320.0f, static_cast<float> (sampleRate * 0.0034));
            maxDelay    = juce::jlimit (960.0f, 2800.0f, static_cast<float> (sampleRate * 0.030));
            delay       = minDelay + 140.0f;
            oldDelay    = delay;
            xfadeActive = false;
            xfadePos    = 0;
            xfadeLen    = 160;
        }

        inline float readCubic (float d) const noexcept
        {
            d = juce::jlimit (2.0f, static_cast<float> (kBufSize - 8), d);
            float readIdx = static_cast<float> (writePos) - d;
            while (readIdx < 0.0f)
                readIdx += static_cast<float> (kBufSize);

            const int   i1   = static_cast<int> (readIdx);
            const float frac = readIdx - static_cast<float> (i1);

            const float y0 = buffer[(i1 - 1 + kBufSize) & kBufMask];
            const float y1 = buffer[i1 & kBufMask];
            const float y2 = buffer[(i1 + 1) & kBufMask];
            const float y3 = buffer[(i1 + 2) & kBufMask];

            const float c0 = y1;
            const float c1 = 0.5f * (y2 - y0);
            const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);

            return ((c3 * frac + c2) * frac + c1) * frac + c0;
        }

        // Finds the exact phase-aligned splice jump near nominalJump via normalized correlation
        float findBestPhaseLockedJump (float curDelay, float nominalJump, bool jumpBackInBuffer) const noexcept
        {
            const float minCand = juce::jmax (48.0f, nominalJump * 0.82f);
            const float maxCand = juce::jmin (static_cast<float> (kBufSize / 3), nominalJump * 1.18f);
            const int   corrLen = 64;
            const int   refBase = writePos - static_cast<int> (std::round (curDelay));

            float bestScore = -1.0e9f;
            float bestJump  = nominalJump;

            const int startJ = static_cast<int> (std::round (minCand));
            const int endJ   = static_cast<int> (std::round (maxCand));
            const int stepJ  = ((endJ - startJ) > 64) ? 2 : 1;

            for (int cand = startJ; cand <= endJ; cand += stepJ)
            {
                const float newDelay = jumpBackInBuffer ? (curDelay + static_cast<float> (cand))
                                                        : (curDelay - static_cast<float> (cand));
                if (newDelay < minDelay + 12.0f || newDelay > maxDelay - 12.0f)
                    continue;

                const int candBase = writePos - static_cast<int> (std::round (newDelay));
                float dot = 0.0f, eA = 1.0e-9f, eB = 1.0e-9f;
                for (int k = 0; k < corrLen; ++k)
                {
                    const float a = buffer[(refBase  - k + kBufSize * 2) & kBufMask];
                    const float b = buffer[(candBase - k + kBufSize * 2) & kBufMask];
                    dot += a * b;
                    eA  += a * a;
                    eB  += b * b;
                }
                const float score = dot / std::sqrt (eA * eB);
                if (score > bestScore)
                {
                    bestScore = score;
                    bestJump  = static_cast<float> (cand);
                }
            }
            return bestJump;
        }

        inline float processSample (float x, float pitchRatio, float periodSamples, bool isSilent) noexcept
        {
            buffer[writePos & kBufMask] = x;

            pitchRatio = juce::jlimit (0.5f, 2.0f, pitchRatio);
            const float step = 1.0f - pitchRatio;

            delay += step;
            if (xfadeActive)
                oldDelay += step;

            // Gentle invisible reset to baseline delay during true silence between phrases
            const float homeDelay = minDelay + 140.0f;
            if (isSilent && !xfadeActive && std::abs (step) < 0.0005f && std::abs (delay - homeDelay) > 2.0f)
                delay += 0.002f * (homeDelay - delay);

            // Safe period estimate (48..760 samples @ 48kHz -> ~63..1000 Hz)
            const float safeT0 = (periodSamples > 44.0f && periodSamples < 800.0f)
                               ? periodSamples
                               : static_cast<float> (sampleRate / 220.0);

            // Choose splice jump = integer multiple of vocal period (~200..650 samples)
            float nominalJump = safeT0;
            const float minJump = static_cast<float> (sampleRate * 0.0055); // ~264 samples @ 48k
            while (nominalJump < minJump && nominalJump * 2.0f < (maxDelay - minDelay) * 0.65f)
                nominalJump *= 2.0f;
            nominalJump = juce::jlimit (64.0f, (maxDelay - minDelay) * 0.68f, nominalJump);

            if (!xfadeActive)
            {
                if (delay < minDelay + 4.0f && step < 0.0f)
                {
                    // Pitching UP hit near-zero edge -> phase-locked jump backward (+delay)
                    const float jump = findBestPhaseLockedJump (delay, nominalJump, true);
                    oldDelay    = delay;
                    delay       = juce::jlimit (minDelay + 8.0f, maxDelay - 8.0f, delay + jump);
                    xfadeLen    = juce::jlimit (64, 240, static_cast<int> (std::round (safeT0 * 0.60f)));
                    xfadePos    = 0;
                    xfadeActive = true;
                }
                else if (delay > maxDelay - 4.0f && step > 0.0f)
                {
                    // Pitching DOWN hit far edge -> phase-locked jump forward (-delay)
                    const float jump = findBestPhaseLockedJump (delay, nominalJump, false);
                    oldDelay    = delay;
                    delay       = juce::jlimit (minDelay + 8.0f, maxDelay - 8.0f, delay - jump);
                    xfadeLen    = juce::jlimit (64, 240, static_cast<int> (std::round (safeT0 * 0.60f)));
                    xfadePos    = 0;
                    xfadeActive = true;
                }
            }

            // Hard safety clamp in case of extreme rapid pitch change during an active xfade
            if (delay < 3.0f)    delay    = 3.0f;
            if (oldDelay < 3.0f) oldDelay = 3.0f;
            if (delay > static_cast<float> (kBufSize - 16))    delay    = static_cast<float> (kBufSize - 16);
            if (oldDelay > static_cast<float> (kBufSize - 16)) oldDelay = static_cast<float> (kBufSize - 16);

            float out = 0.0f;
            if (!xfadeActive)
            {
                out = readCubic (delay);
            }
            else
            {
                const float t    = static_cast<float> (xfadePos) / static_cast<float> (juce::jmax (1, xfadeLen));
                const float wNew = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::pi * t));
                const float wOld = 1.0f - wNew;
                out = wOld * readCubic (oldDelay) + wNew * readCubic (delay);

                if (++xfadePos >= xfadeLen)
                    xfadeActive = false;
            }

            writePos = (writePos + 1) & kBufMask;
            return std::isfinite (out) ? out : 0.0f;
        }
    };

    //==============================================================================
    // Dual-Grain Pitch Shifter (For Formant & Background Harmony Voices)
    //==============================================================================
    struct DualGrainShifter
    {
        static constexpr int kBufSize = 8192;
        static constexpr int kBufMask = kBufSize - 1;

        std::vector<float> buffer = std::vector<float> (kBufSize, 0.0f);
        int writePos = 0;
        float phase = 0.0f;
        float grainSamples = 512.0f;
        float minGrainSamples = 320.0f;
        float maxGrainSamples = 1152.0f;

        void prepare (double sr, float windowMs = 14.0f) noexcept
        {
            std::fill (buffer.begin(), buffer.end(), 0.0f);
            writePos = 0;
            phase = 0.0f;
            minGrainSamples = juce::jlimit (140.0f, 1536.0f, static_cast<float> (sr * 0.0095));
            maxGrainSamples = juce::jlimit (320.0f, 3072.0f, static_cast<float> (sr * 0.024));
            grainSamples    = juce::jlimit (minGrainSamples, maxGrainSamples,
                                            static_cast<float> (sr * (windowMs * 0.001)));
        }

        inline float readCubic (float delaySamples) const noexcept
        {
            delaySamples = juce::jlimit (2.0f, static_cast<float> (kBufSize - 8), delaySamples);
            float readIdx = static_cast<float> (writePos) - delaySamples;
            while (readIdx < 0.0f)
                readIdx += static_cast<float> (kBufSize);

            const int i1 = static_cast<int> (readIdx);
            const float frac = readIdx - static_cast<float> (i1);

            const float y0 = buffer[(i1 - 1 + kBufSize) & kBufMask];
            const float y1 = buffer[i1 & kBufMask];
            const float y2 = buffer[(i1 + 1) & kBufMask];
            const float y3 = buffer[(i1 + 2) & kBufMask];

            const float c0 = y1;
            const float c1 = 0.5f * (y2 - y0);
            const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);

            return ((c3 * frac + c2) * frac + c1) * frac + c0;
        }

        inline float processSample (float x, float pitchRatio, float detectedPeriodSamples = 0.0f) noexcept
        {
            buffer[writePos & kBufMask] = x;

            // Pitch-synchronous window adaptation: keep overlap an integer multiple of vocal period
            if (detectedPeriodSamples > 40.0f && detectedPeriodSamples < 1400.0f)
            {
                float targetGrain = detectedPeriodSamples * 2.0f;
                if (targetGrain < minGrainSamples)
                    targetGrain = detectedPeriodSamples * 3.0f;
                if (targetGrain < minGrainSamples)
                    targetGrain = detectedPeriodSamples * 4.0f;
                targetGrain = juce::jlimit (minGrainSamples, maxGrainSamples, targetGrain);
                grainSamples += 0.003f * (targetGrain - grainSamples);
            }

            pitchRatio = juce::jlimit (0.45f, 2.25f, pitchRatio);
            const float rate = (1.0f - pitchRatio) / grainSamples;

            phase += rate;
            phase -= std::floor (phase);

            const float phaseB = phase + 0.5f - std::floor (phase + 0.5f);

            const float delayA = phase  * grainSamples + 4.0f;
            const float delayB = phaseB * grainSamples + 4.0f;

            // Balanced hybrid Hann + Equal-Power Sine window prevents the -3dB mid/high dip!
            const float hannA = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * phase));
            const float hannB = 1.0f - hannA;
            const float sinA  = std::sin (juce::MathConstants<float>::pi * phase);
            const float sinB  = std::sin (juce::MathConstants<float>::pi * phaseB);

            const float wA = 0.62f * hannA + 0.38f * sinA;
            const float wB = 0.62f * hannB + 0.38f * sinB;

            const float out = wA * readCubic (delayA) + wB * readCubic (delayB);
            writePos = (writePos + 1) & kBufMask;
            return std::isfinite (out) ? out : 0.0f;
        }
    };

    //==============================================================================
    // Modulated Stereo Delay Line (Heap-backed, up to 2.7s at 48kHz)
    //==============================================================================
    struct ModDelayLine
    {
        static constexpr int kMaxDelay = 131072; // 2^17 -> ~2.73s at 48kHz
        static constexpr int kMask     = kMaxDelay - 1;
        std::vector<float> buf = std::vector<float> (kMaxDelay, 0.0f);
        int writeIdx = 0;

        void reset() noexcept
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            writeIdx = 0;
        }

        inline void push (float x) noexcept
        {
            buf[writeIdx & kMask] = x;
            writeIdx = (writeIdx + 1) & kMask;
        }

        inline float readLinear (float delaySamples) const noexcept
        {
            delaySamples = juce::jlimit (1.0f, static_cast<float> (kMaxDelay - 4), delaySamples);
            float r = static_cast<float> (writeIdx) - delaySamples;
            while (r < 0.0f)
                r += static_cast<float> (kMaxDelay);
            const int i0 = static_cast<int> (r);
            const float frac = r - static_cast<float> (i0);
            const float s0 = buf[i0 & kMask];
            const float s1 = buf[(i0 + 1) & kMask];
            return s0 + frac * (s1 - s0);
        }
    };

    //==============================================================================
    // Dedicated Studio Vocal Delay Engine (DAW BPM-Synced + Tape Ducking)
    // Modes: 0 = Tape Slap, 1 = 1/8 Sync, 2 = 1/4 Ballad, 3 = Ping-Pong
    //==============================================================================
    struct VocalDelayEngine
    {
        double sampleRate = 48000.0;
        ModDelayLine delayL, delayR;
        Biquad fbHighPass, fbLowPass;

        float currentDelaySamplesL = 4560.0f;
        float currentDelaySamplesR = 5664.0f;
        float vocalEnv = 0.0f;
        float duckGain = 1.0f;

        void prepare (double sr) noexcept
        {
            sampleRate = (sr > 8000.0) ? sr : 48000.0;
            delayL.reset();
            delayR.reset();
            fbHighPass.makeHighPass (sampleRate, 260.0f, 0.707f);
            fbLowPass.makeLowPass   (sampleRate, 3600.0f, 0.707f);
            fbHighPass.reset();
            fbLowPass.reset();
            currentDelaySamplesL = static_cast<float> (sampleRate * 0.095);
            currentDelaySamplesR = static_cast<float> (sampleRate * 0.118);
            vocalEnv = 0.0f;
            duckGain = 1.0f;
        }

        inline void processSample (float inL, float inR, float wetAmt, int mode, double bpm,
                                   float& outL, float& outR) noexcept
        {
            const double safeBpm  = juce::jlimit (45.0, 220.0, bpm);
            const double quarterS = 60.0 / safeBpm;

            float tgtL = static_cast<float> (sampleRate * 0.095);
            float tgtR = static_cast<float> (sampleRate * 0.118);
            float baseFb = 0.22f;
            bool pingPong = false;

            switch (mode)
            {
                case 0: // 1. Tape Slap (classic studio slapback 95/118 ms)
                    tgtL = static_cast<float> (sampleRate * 0.095);
                    tgtR = static_cast<float> (sampleRate * 0.118);
                    baseFb = 0.16f + wetAmt * 0.16f;
                    break;
                case 1: // 2. 1/8 Sync (modern pop vocal rhythm)
                    tgtL = static_cast<float> (sampleRate * (quarterS * 0.50));
                    tgtR = static_cast<float> (sampleRate * (quarterS * 0.50 * 1.03)); // subtle wide offset
                    baseFb = 0.24f + wetAmt * 0.26f;
                    break;
                case 2: // 3. 1/4 Ballad (cantautorato & classic pop quarter echo)
                    tgtL = static_cast<float> (sampleRate * quarterS);
                    tgtR = static_cast<float> (sampleRate * (quarterS * 1.02));
                    baseFb = 0.28f + wetAmt * 0.30f;
                    break;
                default: // 4. Ping-Pong (dotted-1/8 <-> 1/4 wide chorus bounce)
                    tgtL = static_cast<float> (sampleRate * (quarterS * 0.75));
                    tgtR = static_cast<float> (sampleRate * (quarterS * 0.75));
                    baseFb = 0.30f + wetAmt * 0.30f;
                    pingPong = true;
                    break;
            }

            tgtL = juce::jlimit (64.0f, static_cast<float> (ModDelayLine::kMaxDelay - 32), tgtL);
            tgtR = juce::jlimit (64.0f, static_cast<float> (ModDelayLine::kMaxDelay - 32), tgtR);

            // Smooth delay-time glide
            currentDelaySamplesL += 0.0008f * (tgtL - currentDelaySamplesL);
            currentDelaySamplesR += 0.0008f * (tgtR - currentDelaySamplesR);

            // Vocal-aware subtle ducking (keeps lyrics upfront, repeats bloom in pauses!)
            const float absVox = 0.5f * (std::abs (inL) + std::abs (inR));
            vocalEnv += (absVox > vocalEnv ? 0.008f : 0.00025f) * (absVox - vocalEnv);
            const float targetDuck = (vocalEnv > 0.06f) ? juce::jlimit (0.52f, 1.0f, 1.0f - (vocalEnv - 0.06f) * 1.4f) : 1.0f;
            duckGain += 0.0008f * (targetDuck - duckGain);

            const float tapL = delayL.readLinear (currentDelaySamplesL);
            const float tapR = delayR.readLinear (currentDelaySamplesR);

            const float monoSend = 0.5f * (inL + inR);
            const float fbL = std::tanh (fbLowPass.processL (fbHighPass.processL (pingPong ? (monoSend * 0.85f + tapR * baseFb) : (inL + tapL * baseFb))));
            const float fbR = std::tanh (fbLowPass.processR (fbHighPass.processR (pingPong ? (tapL * baseFb)                      : (inR + tapR * baseFb))));

            delayL.push (fbL);
            delayR.push (fbR);

            const float wetGain = wetAmt * 0.72f * duckGain;
            outL = inL + tapL * wetGain;
            outR = inR + tapR * wetGain;
        }
    };

    //==============================================================================
    // Lush Studio Vocal Reverb Engine (8-Line Modulated Hadamard FDN + Abbey Road EQ)
    // Inspired by EMT 140 Plate, Capitol/Abbey Road Chamber & Lexicon 224/480L Hall/Room
    // Modes: 0 = Studio Room, 1 = Vintage Plate, 2 = Warm Chamber, 3 = Concert Hall
    //==============================================================================
    struct VocalReverbEngine
    {
        static constexpr int kNumLines = 8;
        static constexpr int kLineSize = 8192;
        static constexpr int kLineMask = kLineSize - 1;
        static constexpr int kApSize   = 1024;
        static constexpr int kApMask   = kApSize - 1;
        static constexpr int kPreSize  = 8192;
        static constexpr int kPreMask  = kPreSize - 1;

        double sampleRate = 48000.0;

        // Pre-delay + Abbey Road Vocal Send Filters
        std::vector<float> preBuf = std::vector<float> (kPreSize, 0.0f);
        int preWrite = 0;
        Biquad sendHP, sendLP;

        // 4 Series Input Allpass Diffusers (silky attack, zero metallic ping)
        std::array<std::vector<float>, 4> apBufs;
        std::array<int, 4> apWrite {};
        std::array<int, 4> apLen { 142, 211, 337, 467 };

        // 8-Channel Modulated Hadamard FDN Tank
        std::array<std::vector<float>, kNumLines> fdnBufs;
        std::array<int, kNumLines> fdnWrite {};
        std::array<float, kNumLines> fdnBaseLen { 1297.0f, 1511.0f, 1747.0f, 2003.0f, 2269.0f, 2557.0f, 2861.0f, 3187.0f };
        std::array<float, kNumLines> dampState {};
        std::array<float, kNumLines> dcState {};

        float modPhase = 0.0f;
        float vocalEnv = 0.0f;
        float duckGain = 1.0f;
        int   lastMode = -1;

        VocalReverbEngine()
        {
            for (auto& b : apBufs)  b.assign (kApSize, 0.0f);
            for (auto& b : fdnBufs) b.assign (kLineSize, 0.0f);
        }

        void prepare (double sr) noexcept
        {
            sampleRate = (sr > 8000.0) ? sr : 48000.0;
            const float srScale = static_cast<float> (sampleRate / 48000.0);

            std::fill (preBuf.begin(), preBuf.end(), 0.0f);
            preWrite = 0;

            static constexpr int kBaseAp[4] = { 139, 211, 331, 463 };
            for (int k = 0; k < 4; ++k)
            {
                std::fill (apBufs[static_cast<size_t> (k)].begin(), apBufs[static_cast<size_t> (k)].end(), 0.0f);
                apWrite[static_cast<size_t> (k)] = 0;
                apLen[static_cast<size_t> (k)] = juce::jlimit (32, kApSize - 8, static_cast<int> (std::round (kBaseAp[k] * srScale)));
            }

            static constexpr float kBaseFdn[kNumLines] = {
                1289.0f, 1499.0f, 1733.0f, 1997.0f, 2267.0f, 2549.0f, 2851.0f, 3181.0f
            };
            for (int k = 0; k < kNumLines; ++k)
            {
                std::fill (fdnBufs[static_cast<size_t> (k)].begin(), fdnBufs[static_cast<size_t> (k)].end(), 0.0f);
                fdnWrite[static_cast<size_t> (k)] = 0;
                fdnBaseLen[static_cast<size_t> (k)] = juce::jlimit (256.0f, static_cast<float> (kLineSize - 64), kBaseFdn[k] * srScale);
                dampState[static_cast<size_t> (k)] = 0.0f;
                dcState[static_cast<size_t> (k)]   = 0.0f;
            }

            sendHP.makeHighPass (sampleRate, 380.0f, 0.707f);
            sendLP.makeLowPass  (sampleRate, 7200.0f, 0.707f);
            sendHP.reset();
            sendLP.reset();

            modPhase = 0.0f;
            vocalEnv = 0.0f;
            duckGain = 1.0f;
            lastMode = -1;
        }

        void updateModeFilters (int mode) noexcept
        {
            if (mode == lastMode)
                return;
            lastMode = mode;

            // Iconic Abbey Road / EMT / Lexicon vocal EQ voicing per reverb space
            switch (mode)
            {
                case 0: // 1. Studio Room (Warm, tight, natural vocal closeness)
                    sendHP.makeHighPass (sampleRate, 240.0f, 0.707f);
                    sendLP.makeLowPass  (sampleRate, 6200.0f, 0.707f);
                    break;
                case 1: // 2. Vintage Plate (EMT 140 silky bright vocal sheen, clean low-mids)
                    sendHP.makeHighPass (sampleRate, 460.0f, 0.707f);
                    sendLP.makeLowPass  (sampleRate, 8800.0f, 0.707f);
                    break;
                case 2: // 3. Warm Chamber (Abbey Road / Capitol lush mid-focused vocal depth)
                    sendHP.makeHighPass (sampleRate, 360.0f, 0.707f);
                    sendLP.makeLowPass  (sampleRate, 6600.0f, 0.707f);
                    break;
                default: // 4. Concert Hall (Lexicon 224/480L deep spacious vocal halo)
                    sendHP.makeHighPass (sampleRate, 420.0f, 0.707f);
                    sendLP.makeLowPass  (sampleRate, 7400.0f, 0.707f);
                    break;
            }
        }

        inline void processSample (float inL, float inR, float wetAmt, int mode,
                                   float& outL, float& outR) noexcept
        {
            // Mode character parameters: Room -> Plate -> Chamber -> Hall
            float preDelayMs = 15.0f;
            float sizeScale  = 0.52f;
            float decayFb    = 0.74f;
            float dampCoeff  = 0.42f;
            float modDepth   = 4.0f;

            switch (mode)
            {
                case 0: // Studio Room
                    preDelayMs = 14.0f;
                    sizeScale  = 0.50f;
                    decayFb    = 0.70f + wetAmt * 0.08f;
                    dampCoeff  = 0.44f;
                    modDepth   = 3.0f;
                    break;
                case 1: // Vintage Plate (EMT 140)
                    preDelayMs = 28.0f;
                    sizeScale  = 0.76f;
                    decayFb    = 0.81f + wetAmt * 0.08f;
                    dampCoeff  = 0.24f; // Bright silky plate top-end
                    modDepth   = 5.5f;
                    break;
                case 2: // Warm Chamber (Abbey Road / Capitol)
                    preDelayMs = 36.0f;
                    sizeScale  = 0.88f;
                    decayFb    = 0.84f + wetAmt * 0.07f;
                    dampCoeff  = 0.48f; // Warm lush midrange decay
                    modDepth   = 7.0f;
                    break;
                default: // Concert Hall (Lexicon 480L)
                    preDelayMs = 52.0f;
                    sizeScale  = 1.00f;
                    decayFb    = 0.88f + wetAmt * 0.06f;
                    dampCoeff  = 0.36f;
                    modDepth   = 10.5f; // Classic Lexicon lush chorus spin
                    break;
            }

            // 1. Vocal-aware gentle ducking (keeps words crisp even in big halls!)
            const float monoIn = 0.5f * (inL + inR);
            const float absVox = std::abs (monoIn);
            vocalEnv += (absVox > vocalEnv ? 0.006f : 0.00020f) * (absVox - vocalEnv);
            const float tgtDuck = (vocalEnv > 0.07f) ? juce::jlimit (0.62f, 1.0f, 1.0f - (vocalEnv - 0.07f) * 1.1f) : 1.0f;
            duckGain += 0.0006f * (tgtDuck - duckGain);

            // 2. Abbey Road Send EQ + Pre-Delay
            const float eqSend = sendLP.processL (sendHP.processL (monoIn));
            preBuf[preWrite & kPreMask] = eqSend;
            const int preSamp = juce::jlimit (1, kPreSize - 4, static_cast<int> (std::round (sampleRate * (preDelayMs * 0.001))));
            float diff = preBuf[(preWrite - preSamp + kPreSize) & kPreMask];
            preWrite = (preWrite + 1) & kPreMask;

            // 3. 4 Series Allpass Diffusers (high initial echo density)
            constexpr float apG = 0.58f;
            for (int k = 0; k < 4; ++k)
            {
                auto& b = apBufs[static_cast<size_t> (k)];
                const int w = apWrite[static_cast<size_t> (k)];
                const int d = apLen[static_cast<size_t> (k)];
                const float delayed = b[(w - d + kApSize) & kApMask];
                const float vn = diff + apG * delayed;
                b[w & kApMask] = vn;
                apWrite[static_cast<size_t> (k)] = (w + 1) & kApMask;
                diff = delayed - apG * vn;
            }

            // 4. 8-Channel Modulated Hadamard FDN Tank
            modPhase += 0.52f / static_cast<float> (sampleRate);
            if (modPhase >= 1.0f) modPhase -= 1.0f;

            std::array<float, kNumLines> rd {};
            for (int k = 0; k < kNumLines; ++k)
            {
                const float lfo = std::sin (juce::MathConstants<float>::twoPi * (modPhase + static_cast<float> (k) * 0.125f));
                const float dSamp = juce::jlimit (64.0f, static_cast<float> (kLineSize - 8),
                                                  fdnBaseLen[static_cast<size_t> (k)] * sizeScale + lfo * modDepth);

                const int w = fdnWrite[static_cast<size_t> (k)];
                float rIdx = static_cast<float> (w) - dSamp;
                while (rIdx < 0.0f) rIdx += static_cast<float> (kLineSize);
                const int i0 = static_cast<int> (rIdx);
                const float frac = rIdx - static_cast<float> (i0);

                const auto& b = fdnBufs[static_cast<size_t> (k)];
                float s = b[i0 & kLineMask] + frac * (b[(i0 + 1) & kLineMask] - b[i0 & kLineMask]);

                // One-pole low-pass damping + DC blocker inside tank
                dampState[static_cast<size_t> (k)] += (1.0f - dampCoeff) * (s - dampState[static_cast<size_t> (k)]);
                float damped = dampState[static_cast<size_t> (k)];
                dcState[static_cast<size_t> (k)] += 0.0015f * (damped - dcState[static_cast<size_t> (k)]);
                rd[static_cast<size_t> (k)] = damped - dcState[static_cast<size_t> (k)];
            }

            // Orthogonal Householder Feedback Matrix (maximally dense, energy-preserving!)
            float sumAll = 0.0f;
            for (int k = 0; k < kNumLines; ++k)
                sumAll += rd[static_cast<size_t> (k)];
            const float avg2 = sumAll * (2.0f / static_cast<float> (kNumLines));

            for (int k = 0; k < kNumLines; ++k)
            {
                const float fbVal = (rd[static_cast<size_t> (k)] - avg2) * decayFb;
                const float inSign = ((k & 1) == 0) ? 1.0f : -1.0f;
                const float toWrite = std::tanh (fbVal + diff * 0.36f * inSign);
                const int w = fdnWrite[static_cast<size_t> (k)];
                fdnBufs[static_cast<size_t> (k)][w & kLineMask] = std::isfinite (toWrite) ? toWrite : 0.0f;
                fdnWrite[static_cast<size_t> (k)] = (w + 1) & kLineMask;
            }

            // Wide decorrelated stereo output tap sum
            const float revL = 0.32f * (rd[0] - rd[2] + rd[4] - rd[6] + 0.5f * (rd[1] + rd[5]));
            const float revR = 0.32f * (rd[1] - rd[3] + rd[5] - rd[7] - 0.5f * (rd[0] + rd[4]));

            const float wetMix = wetAmt * 0.85f * duckGain;
            outL = inL + revL * wetMix;
            outR = inR + revR * wetMix;
        }
    };

    //==============================================================================
    // Scale & Note Quantizer Helper (Simple Major / Minor / Chromatic / MIDI Lock)
    //==============================================================================
    struct ScaleQuantizer
    {
        // Scale indices: 0: Major, 1: Minor (Natural), 2: Chromatic, 3: MIDI Note Lock
        static int quantizeNote (float detectedMidiFloat, int prevTargetNote,
                                 int rootNote, int scaleType,
                                 const std::array<bool, 128>& heldMidiNotes, int lastMidiNote) noexcept
        {
            const int rawMidiNote = static_cast<int> (std::round (detectedMidiFloat));

            if (scaleType == 3 && lastMidiNote >= 36 && lastMidiNote <= 84)
                return lastMidiNote;

            int nearestHeld = -1;
            float minHeldDist = 999.0f;
            for (int n = 36; n <= 84; ++n)
            {
                if (heldMidiNotes[static_cast<size_t> (n)])
                {
                    const float d = std::abs (detectedMidiFloat - static_cast<float> (n));
                    if (d < minHeldDist)
                    {
                        minHeldDist = d;
                        nearestHeld = n;
                    }
                }
            }
            if (nearestHeld > 0)
                return nearestHeld;

            static constexpr int kScales[4][12] = {
                { 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1 }, // 0: Major
                { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0 }, // 1: Minor (Natural)
                { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 }, // 2: Chromatic
                { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0 }  // 3: MIDI Lock fallback
            };

            const int scIdx = juce::jlimit (0, 3, scaleType);
            const int root  = juce::jlimit (0, 11, rootNote);

            int bestNote = rawMidiNote;
            float bestDist = 99.0f;

            for (int offset = -2; offset <= 2; ++offset)
            {
                const int candidate = rawMidiNote + offset;
                const int deg = ((candidate - root) % 12 + 12) % 12;
                if (kScales[scIdx][deg] != 0)
                {
                    float dist = std::abs (detectedMidiFloat - static_cast<float> (candidate));
                    if (candidate == prevTargetNote)
                        dist -= 0.16f; // Anti-jitter hysteresis
                    if (dist < bestDist)
                    {
                        bestDist = dist;
                        bestNote = candidate;
                    }
                }
            }
            return bestNote;
        }

        static float getDiatonicThirdSemitones (int midiNote, int rootNote, int scaleType) noexcept
        {
            const int scIdx = juce::jlimit (0, 3, scaleType);
            const int root  = juce::jlimit (0, 11, rootNote);

            static constexpr int kScales[4][12] = {
                { 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1 },
                { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0 },
                { 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1 },
                { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0 }
            };

            const int degPlus3 = ((midiNote + 3 - root) % 12 + 12) % 12;
            const int degPlus4 = ((midiNote + 4 - root) % 12 + 12) % 12;

            if (kScales[scIdx][degPlus3] != 0 && kScales[scIdx][degPlus4] == 0)
                return 3.0f;
            if (kScales[scIdx][degPlus4] != 0 && kScales[scIdx][degPlus3] == 0)
                return 4.0f;
            return (scIdx == 0) ? 4.0f : 3.0f;
        }
    };

    //==============================================================================
    // Main Orage VOX Modular DSP Engine (Zero-Latency, Full-Body Transparent Tune,
    // Dedicated Vocal Delay & 8-FDN Studio Vocal Reverb)
    //==============================================================================
    class Engine
    {
    public:
        struct Params
        {
            // 9 Modular power toggles (individually switchable!)
            bool modAlign   = false;
            bool modTune    = true;
            bool modFormant = false;
            bool modFilter  = false;
            bool modDrive   = true;
            bool modHarmony = false;
            bool modSpace   = false;
            bool modDelay   = false;
            bool modReverb  = true;

            // Module parameters
            float alignPct       = 85.0f;
            bool  alignAutoPhase = true;
            float tuneSpeedPct   = 52.0f;
            float tuneSmoothPct  = 58.0f; // "Dolcezza cambio note"
            bool  robotMode      = false;
            float formantPct     = 0.0f;
            float filterPct      = 0.0f;
            float drivePct       = 20.0f;
            float harmonyPct     = 0.0f;
            float spacePct       = 25.0f;
            float delayPct       = 24.0f;
            int   delayType      = 2;     // 0=Tape Slap, 1=1/8 Sync, 2=1/4 Ballad, 3=Ping-Pong
            float reverbPct      = 26.0f;
            int   reverbType     = 1;     // 0=Studio Room, 1=Vintage Plate, 2=Warm Chamber, 3=Concert Hall

            // Musical & Macro settings
            int    rootNote      = 0;     // C
            int    scaleType     = 1;     // 0=Maggiore, 1=Minore, 2=Cromatica, 3=MIDI
            int    voicingMode   = 0;
            bool   chorusMorph   = false;
            double hostBpm       = 120.0;
        };

        void prepare (double newSampleRate) noexcept
        {
            sampleRate = (newSampleRate > 8000.0) ? newSampleRate : 48000.0;

            inputHighPass.makeHighPass (sampleRate, 60.0f, 0.707f);
            detectorLowPass.makeLowPass (sampleRate, 880.0f, 0.707f);
            inputHighPass.reset();
            detectorLowPass.reset();

            megaHighPass.makeHighPass (sampleRate, 320.0f, 0.95f);
            megaLowPass.makeLowPass   (sampleRate, 3100.0f, 1.05f);
            megaPresence.makePeak     (sampleRate, 1850.0f, 2.1f, 6.0f);
            megaHighPass.reset(); megaLowPass.reset(); megaPresence.reset();

            formantBand1.makePeak (sampleRate, 650.0f, 2.2f, 3.5f);
            formantBand2.makePeak (sampleRate, 2200.0f, 2.6f, 4.0f);
            formantBand1.reset(); formantBand2.reset();

            leadShifter.prepare    (sampleRate);
            formantShifter.prepare (sampleRate, 10.5f);
            harmShifter1.prepare   (sampleRate, 14.0f);
            harmShifter2.prepare   (sampleRate, 15.0f);
            harmShifter3.prepare   (sampleRate, 16.0f);

            doublerDelayL.reset();
            doublerDelayR.reset();

            vocalDelay.prepare  (sampleRate);
            vocalReverb.prepare (sampleRate);

            std::fill (detectorRing.begin(), detectorRing.end(), 0.0f);
            detectorWritePos   = 0;
            detectorHopCounter = 0;

            detectedFreqHz        = 261.63f;
            detectedPeriodSamples = static_cast<float> (sampleRate / 261.63);
            detectedMidiFloat     = 60.0f;
            targetMidiNote        = 60;
            prevTargetMidiNote    = 60;
            noteTransitionSamples = 0;
            sustainSamples        = 0;
            smoothedCorrSemitones = 0.0f;
            smoothedPitchRatio    = 1.0f;
            voicedConfidence      = 0.0f;
            detectorRms           = 0.0f;
            medianHist            = { 261.63f, 261.63f, 261.63f };
            medianIdx             = 0;
            robotPhase            = 0.0f;
            lfoPhase1             = 0.0f;
            lfoPhase2             = 0.37f;

            tuneSmoothed.reset       (sampleRate, 0.015);
            smoothnessSmoothed.reset (sampleRate, 0.020);
            formantSmoothed.reset    (sampleRate, 0.020);
            megaSmoothed.reset       (sampleRate, 0.020);
            driveSmoothed.reset      (sampleRate, 0.015);
            harmonySmoothed.reset    (sampleRate, 0.020);
            spaceSmoothed.reset      (sampleRate, 0.020);
            delaySmoothed.reset      (sampleRate, 0.020);
            reverbSmoothed.reset     (sampleRate, 0.020);
            morphSmoothed.reset      (sampleRate, 0.055);

            modTuneSmoothed.reset    (sampleRate, 0.015);
            modRobotSmoothed.reset   (sampleRate, 0.015);
            modFormantSmoothed.reset (sampleRate, 0.015);
            modFilterSmoothed.reset  (sampleRate, 0.015);
            modDriveSmoothed.reset   (sampleRate, 0.015);
            modHarmonySmoothed.reset (sampleRate, 0.015);
            modSpaceSmoothed.reset   (sampleRate, 0.015);
            modDelaySmoothed.reset   (sampleRate, 0.015);
            modReverbSmoothed.reset  (sampleRate, 0.015);
        }

        void handleMidiMessage (const juce::MidiMessage& msg) noexcept
        {
            if (msg.isNoteOn())
            {
                const int n = juce::jlimit (0, 127, msg.getNoteNumber());
                heldMidiNotes[static_cast<size_t> (n)] = true;
                lastMidiNote = n;
            }
            else if (msg.isNoteOff())
            {
                const int n = juce::jlimit (0, 127, msg.getNoteNumber());
                heldMidiNotes[static_cast<size_t> (n)] = false;
            }
            else if (msg.isAllNotesOff() || msg.isAllSoundOff())
            {
                heldMidiNotes.fill (false);
            }
        }

        void setParameters (const Params& p) noexcept
        {
            tuneSmoothed.setTargetValue       (juce::jlimit (0.0f, 1.0f, p.tuneSpeedPct * 0.01f));
            smoothnessSmoothed.setTargetValue (juce::jlimit (0.0f, 1.0f, p.tuneSmoothPct * 0.01f));
            formantSmoothed.setTargetValue    (juce::jlimit (-1.0f, 1.0f, p.formantPct * 0.01f));
            megaSmoothed.setTargetValue       (juce::jlimit (0.0f, 1.0f, p.filterPct * 0.01f));
            driveSmoothed.setTargetValue      (juce::jlimit (0.0f, 1.0f, p.drivePct * 0.01f));
            harmonySmoothed.setTargetValue    (juce::jlimit (0.0f, 1.0f, p.harmonyPct * 0.01f));
            spaceSmoothed.setTargetValue      (juce::jlimit (0.0f, 1.0f, p.spacePct * 0.01f));
            delaySmoothed.setTargetValue      (juce::jlimit (0.0f, 1.0f, p.delayPct * 0.01f));
            reverbSmoothed.setTargetValue     (juce::jlimit (0.0f, 1.0f, p.reverbPct * 0.01f));
            morphSmoothed.setTargetValue      (p.chorusMorph ? 1.0f : 0.0f);

            modTuneSmoothed.setTargetValue    (p.modTune    ? 1.0f : 0.0f);
            modRobotSmoothed.setTargetValue   ((p.modTune && p.robotMode) ? 1.0f : 0.0f);
            modFormantSmoothed.setTargetValue (p.modFormant ? 1.0f : 0.0f);
            modFilterSmoothed.setTargetValue  (p.modFilter  ? 1.0f : 0.0f);
            modDriveSmoothed.setTargetValue   (p.modDrive   ? 1.0f : 0.0f);
            modHarmonySmoothed.setTargetValue (p.modHarmony ? 1.0f : 0.0f);
            modSpaceSmoothed.setTargetValue   (p.modSpace   ? 1.0f : 0.0f);
            modDelaySmoothed.setTargetValue   (p.modDelay   ? 1.0f : 0.0f);
            modReverbSmoothed.setTargetValue  (p.modReverb  ? 1.0f : 0.0f);

            rootNote    = juce::jlimit (0, 11, p.rootNote);
            scaleType   = juce::jlimit (0, 3,  p.scaleType);
            voicingMode = juce::jlimit (0, 4,  p.voicingMode);
            delayType   = juce::jlimit (0, 3,  p.delayType);
            reverbType  = juce::jlimit (0, 3,  p.reverbType);
            hostBpm     = juce::jlimit (45.0, 220.0, p.hostBpm);
        }

        // High-Precision Time-Domain YIN Pitch Detector (octave-error safe)
        void runPitchDetection() noexcept
        {
            const int minLag = juce::jmax (16, static_cast<int> (sampleRate / 900.0));
            const int maxLag = juce::jmin (kMaxCmnd - 2,
                                           juce::jmin (kDetectBufSize / 2 - 2, static_cast<int> (sampleRate / 68.0)));
            const int winLen = maxLag;

            float energy = 0.0f;
            for (int i = 0; i < winLen; ++i)
            {
                const float s = detectorRing[(detectorWritePos - winLen + i + kDetectBufSize) & kDetectMask];
                energy += s * s;
            }
            const float rms = std::sqrt (energy / static_cast<float> (juce::jmax (1, winLen)));
            detectorRms = rms;
            if (rms < 0.0032f)
            {
                voicedConfidence *= 0.72f;
                sustainSamples = 0;
                return;
            }

            float runningSum = 0.0f;
            int bestLag = -1;
            float bestVal = 1.0f;

            cmndBuf[0] = 1.0f;
            const int jStep = (winLen > 700) ? 3 : 2;

            for (int tau = 1; tau <= maxLag; ++tau)
            {
                float diff = 0.0f;
                for (int j = 0; j < winLen; j += jStep)
                {
                    const float a = detectorRing[(detectorWritePos - winLen + j + kDetectBufSize) & kDetectMask];
                    const float b = detectorRing[(detectorWritePos - winLen + j - tau + kDetectBufSize) & kDetectMask];
                    const float d = a - b;
                    diff += d * d;
                }
                runningSum += diff;
                cmndBuf[static_cast<size_t> (tau)] = (runningSum > 1.0e-9f)
                                                       ? (diff * static_cast<float> (tau) / runningSum)
                                                       : 1.0f;
            }

            // 1. Standard YIN first-dip search below threshold
            for (int tau = minLag; tau < maxLag - 1; ++tau)
            {
                const float v = cmndBuf[static_cast<size_t> (tau)];
                if (v < 0.16f && v < cmndBuf[static_cast<size_t> (tau - 1)] && v <= cmndBuf[static_cast<size_t> (tau + 1)])
                {
                    bestLag = tau;
                    bestVal = v;
                    break;
                }
            }

            if (bestLag < 0)
            {
                for (int tau = minLag; tau < maxLag - 1; ++tau)
                {
                    const float v = cmndBuf[static_cast<size_t> (tau)];
                    if (v < bestVal)
                    {
                        bestVal = v;
                        bestLag = tau;
                    }
                }
            }

            // 2. Anti-octave-error continuity check when already locked on a vocal note
            if (bestLag > 0 && voicedConfidence > 0.42f && detectedPeriodSamples > minLag && detectedPeriodSamples < maxLag)
            {
                const float ratioToPrev = static_cast<float> (bestLag) / detectedPeriodSamples;
                const bool looksLikeOctaveFlip = (ratioToPrev > 1.82f && ratioToPrev < 2.20f) ||
                                                 (ratioToPrev > 0.45f && ratioToPrev < 0.56f);
                if (looksLikeOctaveFlip)
                {
                    const int lo = juce::jmax (minLag, static_cast<int> (detectedPeriodSamples * 0.72f));
                    const int hi = juce::jmin (maxLag - 2, static_cast<int> (detectedPeriodSamples * 1.32f));
                    int localLag = -1;
                    float localVal = 1.0f;
                    for (int tau = lo; tau <= hi; ++tau)
                    {
                        const float v = cmndBuf[static_cast<size_t> (tau)];
                        if (v < localVal)
                        {
                            localVal = v;
                            localLag = tau;
                        }
                    }
                    // Keep continuous octave unless the octave jump is dramatically cleaner
                    if (localLag > 0 && localVal < 0.24f && bestVal > localVal * 0.55f)
                    {
                        bestLag = localLag;
                        bestVal = localVal;
                    }
                }
            }

            if (bestLag > 0 && bestVal < 0.34f)
            {
                const float y0 = cmndBuf[static_cast<size_t> (bestLag - 1)];
                const float y1 = cmndBuf[static_cast<size_t> (bestLag)];
                const float y2 = cmndBuf[static_cast<size_t> (bestLag + 1)];
                const float denom = 2.0f * (2.0f * y1 - y2 - y0);
                const float delta = (std::abs (denom) > 1.0e-6f) ? juce::jlimit (-0.5f, 0.5f, (y2 - y0) / denom) : 0.0f;

                const float refinedLag = static_cast<float> (bestLag) + delta;
                const float rawFreq = juce::jlimit (68.0f, 900.0f, static_cast<float> (sampleRate) / refinedLag);

                // 3. Median-of-3 filter kills single-frame consonant / attack pitch glitches!
                medianHist[static_cast<size_t> (medianIdx)] = rawFreq;
                medianIdx = (medianIdx + 1) % 3;
                float a = medianHist[0], b = medianHist[1], c = medianHist[2];
                if (a > b) std::swap (a, b);
                if (b > c) std::swap (b, c);
                if (a > b) std::swap (a, b);
                const float medFreq = b;

                const float medMidi = 69.0f + 12.0f * std::log2 (medFreq / 440.0f);
                const float jumpSt  = std::abs (medMidi - detectedMidiFloat);

                // Fast snap on real melodic note jumps, smooth tracking on held notes
                const float alpha = (jumpSt > 0.65f) ? 0.86f : 0.55f;
                detectedFreqHz        = detectedFreqHz + alpha * (medFreq - detectedFreqHz);
                detectedPeriodSamples = static_cast<float> (sampleRate) / detectedFreqHz;
                detectedMidiFloat     = 69.0f + 12.0f * std::log2 (detectedFreqHz / 440.0f);

                const int newTarget = ScaleQuantizer::quantizeNote (
                    detectedMidiFloat, targetMidiNote, rootNote, scaleType, heldMidiNotes, lastMidiNote);

                if (newTarget != targetMidiNote)
                {
                    prevTargetMidiNote = targetMidiNote;
                    targetMidiNote     = newTarget;
                    sustainSamples     = 0;
                    // Open natural note-transition softness window (NO backwards pitch pull!)
                    const float sm = smoothnessSmoothed.getCurrentValue();
                    noteTransitionSamples = static_cast<int> (sampleRate * (0.015f + sm * 0.115f));
                }
                else
                {
                    sustainSamples += 64;
                }

                voicedConfidence = juce::jlimit (0.0f, 1.0f, 1.0f - bestVal * 2.1f);
            }
            else
            {
                voicedConfidence *= 0.78f;
            }
        }

        void processBlock (juce::AudioBuffer<float>& mainBus) noexcept
        {
            const int numChannels = mainBus.getNumChannels();
            const int numSamples  = mainBus.getNumSamples();
            if (numChannels == 0 || numSamples == 0)
                return;

            float* left  = mainBus.getWritePointer (0);
            float* right = (numChannels > 1) ? mainBus.getWritePointer (1) : nullptr;

            // Block-rate filter updates
            const float curMorph      = morphSmoothed.getCurrentValue();
            const float curFilterOn   = modFilterSmoothed.getCurrentValue();
            const float effMegaTarget = juce::jlimit (0.0f, 1.0f,
                megaSmoothed.getCurrentValue() * curFilterOn * (1.0f - 0.65f * curMorph));
            const float curFormant    = formantSmoothed.getCurrentValue() * modFormantSmoothed.getCurrentValue();

            const float hpFreq = 70.0f + effMegaTarget * 390.0f;
            const float lpFreq = 16000.0f * std::pow (2750.0f / 16000.0f, effMegaTarget);
            const float hornDb = effMegaTarget * 7.8f;

            megaHighPass.makeHighPass (sampleRate, hpFreq, 0.75f + effMegaTarget * 0.65f);
            megaLowPass.makeLowPass   (sampleRate, lpFreq, 0.75f + effMegaTarget * 0.75f);
            megaPresence.makePeak     (sampleRate, 1850.0f, 1.8f + effMegaTarget * 1.2f, hornDb);

            const float f1Freq = 650.0f * std::pow (2.0f, curFormant * 0.45f);
            const float f2Freq = 2150.0f * std::pow (2.0f, curFormant * 0.50f);
            const float fGain  = std::abs (curFormant) * 5.5f;
            formantBand1.makePeak (sampleRate, f1Freq, 2.2f, fGain);
            formantBand2.makePeak (sampleRate, f2Freq, 2.5f, fGain);

            vocalReverb.updateModeFilters (reverbType);

            for (int i = 0; i < numSamples; ++i)
            {
                const float tuneAmt    = tuneSmoothed.getNextValue();
                const float smoothAmt  = smoothnessSmoothed.getNextValue(); // Dolcezza cambio note
                const float formAmt    = formantSmoothed.getNextValue();
                const float megaAmt    = megaSmoothed.getNextValue();
                const float driveAmt   = driveSmoothed.getNextValue();
                const float harmAmt    = harmonySmoothed.getNextValue();
                const float spaceAmt   = spaceSmoothed.getNextValue();
                const float delayAmt   = delaySmoothed.getNextValue();
                const float reverbAmt  = reverbSmoothed.getNextValue();
                const float morphAmt   = morphSmoothed.getNextValue();

                const float tuneOn     = modTuneSmoothed.getNextValue();
                const float robotOn    = modRobotSmoothed.getNextValue();
                const float formantOn  = modFormantSmoothed.getNextValue();
                const float filterOn   = modFilterSmoothed.getNextValue();
                const float driveOn    = modDriveSmoothed.getNextValue();
                const float harmonyOn  = modHarmonySmoothed.getNextValue();
                const float spaceOn    = modSpaceSmoothed.getNextValue();
                const float delayOn    = modDelaySmoothed.getNextValue();
                const float reverbOn   = modReverbSmoothed.getNextValue();

                const float effMega   = juce::jlimit (0.0f, 1.0f, megaAmt * filterOn * (1.0f - 0.65f * morphAmt));
                const float effDrive  = juce::jlimit (0.0f, 1.0f, driveAmt * driveOn);
                const float effHarm   = juce::jlimit (0.0f, 1.0f,
                    (harmAmt * harmonyOn) + (harmonyOn > 0.01f ? 0.30f * morphAmt * harmonyOn * (1.0f - harmAmt) : 0.0f));
                const float effSpace  = juce::jlimit (0.0f, 1.0f,
                    (spaceAmt * spaceOn) + (spaceOn > 0.01f ? 0.42f * morphAmt * spaceOn * (1.0f - spaceAmt) : 0.0f));
                const float effDelay  = juce::jlimit (0.0f, 1.0f,
                    (delayAmt * delayOn) + (delayOn > 0.01f ? 0.18f * morphAmt * delayOn * (1.0f - delayAmt) : 0.0f));
                const float effReverb = juce::jlimit (0.0f, 1.0f,
                    (reverbAmt * reverbOn) + (reverbOn > 0.01f ? 0.22f * morphAmt * reverbOn * (1.0f - reverbAmt) : 0.0f));

                const float inL = left[i];
                const float inR = (right != nullptr) ? right[i] : inL;

                const float monoIn = 0.5f * (inL + inR);
                const float sideIn = 0.5f * (inL - inR);

                // Pitch detection runs cleanly on HP+LP detector path (NEVER colors main vocal!)
                const float detSig = detectorLowPass.processL (inputHighPass.processL (monoIn));
                detectorRing[detectorWritePos & kDetectMask] = detSig;
                detectorWritePos = (detectorWritePos + 1) & kDetectMask;

                if (++detectorHopCounter >= 64)
                {
                    detectorHopCounter = 0;
                    runPitchDetection();
                }

                //==============================================================
                // MODULE 2: Studio Pitch Correction (Zero-Dropout Phase-Locked)
                // - Computes TRUE error against current target note (NEVER pulls
                //   new notes backward toward old notes on melodic jumps!)
                // - Single-tap WSOLA-spliced shifter -> ZERO comb-filter, ZERO
                //   audio dropouts, 100% full vocal body!
                // - DOLCEZZA NOTE: smooth transition window + natural deadzone
                //   + vibrato preservation when ROBOT is OFF.
                //==============================================================
                if (noteTransitionSamples > 0)
                    --noteTransitionSamples;

                float desiredSemitones = 0.0f;
                const bool isVoiced = (voicedConfidence > 0.30f);

                if (isVoiced && tuneOn > 0.005f && tuneAmt > 0.005f)
                {
                    const float trueErr = static_cast<float> (targetMidiNote) - detectedMidiFloat;
                    const float maxCorr = (scaleType == 3) ? 12.0f : 3.5f;
                    const float clamped = juce::jlimit (-maxCorr, maxCorr, trueErr);

                    if (robotOn > 0.5f)
                    {
                        // Aggressive Hard-Tune / Robot: full instant lock, zero deadzone
                        desiredSemitones = clamped;
                    }
                    else
                    {
                        // Transparent Studio Pitch Correction:
                        // Smooth soft-knee deadzone (2..12 cents) controlled by DOLCEZZA NOTE
                        const float deadzoneSt = 0.02f + smoothAmt * 0.10f;
                        const float absErr     = std::abs (clamped);
                        if (absErr > deadzoneSt)
                        {
                            const float sign   = (clamped >= 0.0f) ? 1.0f : -1.0f;
                            const float excess = absErr - deadzoneSt * 0.50f;
                            const float depth  = 0.65f + 0.35f * tuneAmt;
                            desiredSemitones   = sign * juce::jmax (0.0f, excess) * depth;
                        }
                    }
                }

                // Retune Time Constant (slew on correction amount in semitones, NEVER on target note!)
                float retuneTimeSec = 0.045f;
                if (robotOn > 0.5f)
                {
                    // Razor-sharp hard-tune (1.2 ms .. 6 ms)
                    retuneTimeSec = 0.006f - 0.0048f * tuneAmt;
                }
                else if (!isVoiced)
                {
                    // Smooth return to 0.0 semitones on consonants / breaths (no clicks!)
                    retuneTimeSec = 0.028f;
                }
                else
                {
                    // Logarithmic natural retune: 200 ms (0%) -> 22 ms (100%)
                    const float baseMs = 200.0f * std::pow (22.0f / 200.0f, tuneAmt);

                    // Natural transition softness on note changes (Dolcezza Note)
                    const float transMult = (noteTransitionSamples > 0)
                                          ? (1.0f + smoothAmt * 2.2f)
                                          : 1.0f;

                    // Gentle vibrato relaxation on held notes
                    const float sustainSec = static_cast<float> (sustainSamples) / static_cast<float> (sampleRate);
                    const float vibRelax   = (sustainSec > 0.16f)
                                           ? (1.0f + smoothAmt * 1.8f * juce::jlimit (0.0f, 1.0f, (sustainSec - 0.16f) * 2.5f))
                                           : 1.0f;

                    retuneTimeSec = (baseMs * 0.001f) * transMult * vibRelax;
                }

                const float slewCoeff = 1.0f - std::exp (-1.0f / juce::jmax (1.0f, static_cast<float> (sampleRate * retuneTimeSec)));
                smoothedCorrSemitones += slewCoeff * (desiredSemitones - smoothedCorrSemitones);

                // Snap exact unity when effectively zero so shifter reads 1 pure static tap
                const float effCorrSt = (std::abs (smoothedCorrSemitones) < 0.004f) ? 0.0f : smoothedCorrSemitones;
                smoothedPitchRatio = std::pow (2.0f, effCorrSt / 12.0f);

                // Single-path phase-locked pitch shifter (NEVER comb-filtered against dry monoIn!)
                const bool isSilent = (detectorRms < 0.002f);
                const float pitchedVoice = leadShifter.processSample (monoIn, smoothedPitchRatio, detectedPeriodSamples, isSilent);

                // Crossfade ONLY on module ON/OFF toggle (never mid-phrase!)
                float leadSig = monoIn * (1.0f - tuneOn) + pitchedVoice * tuneOn;

                // Subtle Robotic Vocal Synth Sheen (ONLY when ROBOT toggle is ON and tuneAmt > 50%)
                if (robotOn > 0.005f && voicedConfidence > 0.25f)
                {
                    const float targetHz = 440.0f * std::pow (2.0f, (static_cast<float> (targetMidiNote) - 69.0f) / 12.0f);
                    robotPhase += targetHz / static_cast<float> (sampleRate);
                    robotPhase -= std::floor (robotPhase);
                    const float synthHarm = std::sin (juce::MathConstants<float>::twoPi * robotPhase);
                    const float rMix = 0.12f * robotOn * juce::jlimit (0.0f, 1.0f, (tuneAmt - 0.35f) / 0.65f);
                    leadSig = leadSig * (1.0f - rMix) + (leadSig * (0.7f + 0.3f * synthHarm)) * rMix;
                }

                //==============================================================
                // MODULE 3: Vocal Formant Character
                //==============================================================
                const float effFormant = formAmt * formantOn;
                if (std::abs (effFormant) > 0.015f)
                {
                    const float formRatio       = std::pow (2.0f, effFormant * 0.32f);
                    const float shiftedFormant  = formantShifter.processSample (leadSig, formRatio, detectedPeriodSamples);
                    const float filteredFormant = formantBand2.processL (formantBand1.processL (shiftedFormant));
                    const float fMix            = juce::jlimit (0.0f, 0.85f, std::abs (effFormant) * 0.85f);
                    leadSig = leadSig * (1.0f - fMix) + filteredFormant * fMix;
                }

                //==============================================================
                // MODULE 4: Smart Diatonic / MIDI Harmonizer
                //==============================================================
                float harmL = 0.0f;
                float harmR = 0.0f;
                if (effHarm > 0.005f)
                {
                    const float thirdSt   = ScaleQuantizer::getDiatonicThirdSemitones (targetMidiNote, rootNote, scaleType);
                    const float baseRatio = (tuneOn > 0.5f) ? smoothedPitchRatio : 1.0f;

                    float r1 = 1.0f, r2 = 1.0f, r3 = 1.0f;
                    float g1 = 0.0f, g2 = 0.0f, g3 = 0.0f;

                    switch (voicingMode)
                    {
                        case 0: // Duetto (+3a)
                            r1 = baseRatio * std::pow (2.0f, thirdSt / 12.0f);
                            r2 = baseRatio * std::pow (2.0f, (thirdSt + 0.08f) / 12.0f);
                            g1 = 0.75f; g2 = 0.75f; g3 = 0.0f;
                            break;
                        case 1: // Coro (3a + 5a)
                            r1 = baseRatio * std::pow (2.0f, thirdSt / 12.0f);
                            r2 = baseRatio * std::pow (2.0f, 7.0f / 12.0f);
                            r3 = baseRatio * 0.5f;
                            g1 = 0.70f; g2 = 0.65f; g3 = 0.35f;
                            break;
                        case 2: // Ottava Bassa (-Oct + 5a)
                            r1 = baseRatio * 0.5f;
                            r2 = baseRatio * std::pow (2.0f, 7.0f / 12.0f);
                            r3 = baseRatio * 0.502f;
                            g1 = 0.85f; g2 = 0.45f; g3 = 0.55f;
                            break;
                        case 3: // Ottave (-/+1)
                            r1 = baseRatio * 0.5f;
                            r2 = baseRatio * 2.0f;
                            r3 = baseRatio * std::pow (2.0f, thirdSt / 12.0f);
                            g1 = 0.75f; g2 = 0.55f; g3 = 0.35f;
                            break;
                        default: // Quinte & Ottave
                            r1 = baseRatio * 0.5f;
                            r2 = baseRatio * std::pow (2.0f, 7.0f / 12.0f);
                            r3 = baseRatio * 2.0f;
                            g1 = 0.65f; g2 = 0.75f; g3 = 0.45f;
                            break;
                    }

                    const float v1 = harmShifter1.processSample (monoIn, r1, detectedPeriodSamples) * g1;
                    const float v2 = harmShifter2.processSample (monoIn, r2, detectedPeriodSamples) * g2;
                    const float v3 = (g3 > 0.01f) ? (harmShifter3.processSample (monoIn, r3, detectedPeriodSamples) * g3) : 0.0f;

                    harmL = (v1 * 0.85f + v2 * 0.25f + v3 * 0.55f) * effHarm * 0.85f;
                    harmR = (v1 * 0.25f + v2 * 0.85f + v3 * 0.55f) * effHarm * 0.85f;
                }

                float sigL = leadSig + sideIn + harmL;
                float sigR = leadSig - sideIn + harmR;

                //==============================================================
                // MODULE 5: Asymmetric Tube & Tape Saturation (Auto-Gain)
                //==============================================================
                if (effDrive > 0.005f)
                {
                    const float preGain  = 1.0f + effDrive * 7.5f;
                    const float asym     = 0.16f * effDrive;
                    const float autoComp = 1.0f / std::sqrt (1.0f + effDrive * 3.2f);

                    const float xL   = sigL * preGain;
                    const float xR   = sigR * preGain;
                    const float satL = (std::tanh (xL + asym * xL * xL) - std::tanh (asym)) * autoComp;
                    const float satR = (std::tanh (xR + asym * xR * xR) - std::tanh (asym)) * autoComp;

                    const float wetDrive = juce::jlimit (0.0f, 1.0f, effDrive * 1.15f);
                    sigL = sigL * (1.0f - wetDrive) + satL * wetDrive;
                    sigR = sigR * (1.0f - wetDrive) + satR * wetDrive;
                }

                //==============================================================
                // MODULE 6: Radio / Megaphone Bandpass Filter
                //==============================================================
                if (effMega > 0.005f)
                {
                    const float mL = megaPresence.processL (megaLowPass.processL (megaHighPass.processL (sigL)));
                    const float mR = megaPresence.processR (megaLowPass.processR (megaHighPass.processR (sigR)));
                    const float mMono = 0.5f * (mL + mR);
                    const float narrowFactor = effMega * 0.55f * (1.0f - morphAmt);
                    const float hornL = mL * (1.0f - narrowFactor) + mMono * narrowFactor;
                    const float hornR = mR * (1.0f - narrowFactor) + mMono * narrowFactor;

                    sigL = sigL * (1.0f - effMega) + hornL * effMega;
                    sigR = sigR * (1.0f - effMega) + hornR * effMega;
                }

                //==============================================================
                // MODULE 7: Pure Stereo Micro-Pitch Doubler (Width)
                //==============================================================
                doublerDelayL.push (sigL);
                doublerDelayR.push (sigR);
                if (effSpace > 0.005f)
                {
                    lfoPhase1 += 0.62f / static_cast<float> (sampleRate);
                    if (lfoPhase1 >= 1.0f) lfoPhase1 -= 1.0f;
                    lfoPhase2 += 0.81f / static_cast<float> (sampleRate);
                    if (lfoPhase2 >= 1.0f) lfoPhase2 -= 1.0f;

                    const float modL = std::sin (juce::MathConstants<float>::twoPi * lfoPhase1);
                    const float modR = std::cos (juce::MathConstants<float>::twoPi * lfoPhase2);

                    const float baseDoublerSamples = static_cast<float> (sampleRate * 0.0105);
                    const float modDepthSamples    = static_cast<float> (sampleRate * 0.0022);

                    const float dblL = doublerDelayL.readLinear (baseDoublerSamples + modL * modDepthSamples);
                    const float dblR = doublerDelayR.readLinear (baseDoublerSamples * 1.29f + modR * modDepthSamples);

                    const float widMix = effSpace * 0.56f;
                    sigL = sigL + dblL * widMix - dblR * (widMix * 0.22f);
                    sigR = sigR + dblR * widMix - dblL * (widMix * 0.22f);
                }

                //==============================================================
                // MODULE 8: Dedicated Studio Vocal Delay (DAW Synced + Ducking)
                //==============================================================
                if (effDelay > 0.002f)
                {
                    float dOutL = sigL, dOutR = sigR;
                    vocalDelay.processSample (sigL, sigR, effDelay, delayType, hostBpm, dOutL, dOutR);
                    sigL = dOutL;
                    sigR = dOutR;
                }

                //==============================================================
                // MODULE 9: Dedicated Studio Vocal Reverb (Room / Plate / Chamber / Hall)
                //==============================================================
                if (effReverb > 0.002f)
                {
                    float rOutL = sigL, rOutR = sigR;
                    vocalReverb.processSample (sigL, sigR, effReverb, reverbType, rOutL, rOutR);
                    sigL = rOutL;
                    sigR = rOutR;
                }

                // Soft safety output clipper (zero hard clipping & anti-NaN)
                const float outL = std::tanh (sigL * 0.96f) / 0.96f;
                const float outR = std::tanh (sigR * 0.96f) / 0.96f;

                left[i] = std::isfinite (outL) ? outL : 0.0f;
                if (right != nullptr)
                    right[i] = std::isfinite (outR) ? outR : 0.0f;
            }
        }

        // Telemetry getters
        float getDetectedMidiFloat() const noexcept { return detectedMidiFloat; }
        int   getTargetMidiNote()    const noexcept { return targetMidiNote; }
        float getVoicedConfidence()  const noexcept { return voicedConfidence; }
        float getDetectedFreqHz()    const noexcept { return detectedFreqHz; }

    private:
        double sampleRate = 48000.0;

        Biquad inputHighPass;
        Biquad detectorLowPass;
        Biquad megaHighPass, megaLowPass, megaPresence;
        Biquad formantBand1, formantBand2;

        PitchSyncSpliceShifter leadShifter;
        DualGrainShifter formantShifter;
        DualGrainShifter harmShifter1, harmShifter2, harmShifter3;

        ModDelayLine doublerDelayL, doublerDelayR;
        VocalDelayEngine  vocalDelay;
        VocalReverbEngine vocalReverb;

        static constexpr int kDetectBufSize = 4096;
        static constexpr int kDetectMask    = kDetectBufSize - 1;
        static constexpr int kMaxCmnd       = 2048;
        std::vector<float> detectorRing = std::vector<float> (kDetectBufSize, 0.0f);
        std::vector<float> cmndBuf      = std::vector<float> (kMaxCmnd, 0.0f);
        int detectorWritePos   = 0;
        int detectorHopCounter = 0;

        float detectedFreqHz        = 261.63f;
        float detectedPeriodSamples = 183.0f;
        float detectedMidiFloat     = 60.0f;
        int   targetMidiNote        = 60;
        int   prevTargetMidiNote    = 60;
        int   noteTransitionSamples = 0;
        int   sustainSamples        = 0;
        float smoothedCorrSemitones = 0.0f;
        float smoothedPitchRatio    = 1.0f;
        float voicedConfidence      = 0.0f;
        float detectorRms           = 0.0f;
        std::array<float, 3> medianHist { 261.63f, 261.63f, 261.63f };
        int   medianIdx             = 0;
        float robotPhase            = 0.0f;
        float lfoPhase1             = 0.0f;
        float lfoPhase2             = 0.37f;

        int    rootNote    = 0;
        int    scaleType   = 1;
        int    voicingMode = 0;
        int    delayType   = 2;
        int    reverbType  = 1;
        double hostBpm     = 120.0;

        std::array<bool, 128> heldMidiNotes {};
        int lastMidiNote = -1;

        juce::SmoothedValue<float> tuneSmoothed, smoothnessSmoothed,
                                   formantSmoothed, megaSmoothed, driveSmoothed,
                                   harmonySmoothed, spaceSmoothed, delaySmoothed,
                                   reverbSmoothed, morphSmoothed;
        juce::SmoothedValue<float> modTuneSmoothed, modRobotSmoothed, modFormantSmoothed,
                                   modFilterSmoothed, modDriveSmoothed, modHarmonySmoothed,
                                   modSpaceSmoothed, modDelaySmoothed, modReverbSmoothed;
    };
}
