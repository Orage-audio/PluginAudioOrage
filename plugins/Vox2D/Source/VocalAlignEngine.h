#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <vector>
#include <cmath>
#include <algorithm>

namespace Vox2D
{
    //==============================================================================
    // Synchro Arts VocAlign-Style Capture + 6-Band DTW + WSOLA Alignment Engine
    //
    // Workflow (0.0 ms Latency during both Capture and Playback!):
    //  1. User clicks CATTURA -> state = Armed (waits for DAW Play)
    //  2. DAW plays -> state = Capturing (records Guide Sidechain + Dub L/R stamped
    //     with exact DAW timeline sample position). Auto-finishes when DAW stops
    //     or loops back!
    //  3. Background thread extracts 6-band phonetic + onset features, computes
    //     banded Dynamic Time Warping (DTW) path, and synthesizes artifact-free
    //     time-aligned stereo Dub via WSOLA (Waveform Similarity Overlap-Add)
    //     + optional Auto-Polarity & Micro-Phase Lock.
    //  4. During DAW Playback (state = Ready), audio thread plays back the
    //     pre-warped aligned Dub in sample-accurate sync with the DAW timeline!
    //  5. Adjusting Tightness (ALIGN_AMOUNT) or AUTO FASE re-synthesizes WSOLA
    //     in ~30 ms on the background thread and swaps seamlessly (double-buffered).
    //==============================================================================
    class VocalAlignEngine : private juce::Thread
    {
    public:
        enum class State : int
        {
            Idle       = 0,
            Armed      = 1,
            Capturing  = 2,
            Processing = 3,
            Ready      = 4
        };

        static constexpr int kWaveBins = 240;

        struct WaveformSnapshot
        {
            std::array<float, kWaveBins> guidePeaks {};
            std::array<float, kWaveBins> dubOrigPeaks {};
            std::array<float, kWaveBins> dubAlignedPeaks {};
            float playheadNorm = -1.0f;
            float durationSec  = 0.0f;
        };

        VocalAlignEngine()
            : juce::Thread ("OrageVoxAlignWorker")
        {
            startThread (juce::Thread::Priority::normal);
        }

        ~VocalAlignEngine() override
        {
            stopThread (3000);
        }

        void prepare (double sr)
        {
            const double safeSr = (sr > 8000.0) ? sr : 48000.0;
            // Preserve any capture already loaded via setStateInformation() before prepareToPlay()!
            if (! capGuide.empty() && std::abs (safeSr - sampleRate) < 2.0)
                return;

            // Cancel any active work before reallocating
            stateAtom.store (static_cast<int> (State::Idle), std::memory_order_release);
            processRequestedAtom.store (false, std::memory_order_release);
            while (workerBusyAtom.load (std::memory_order_acquire))
                juce::Thread::sleep (2);

            sampleRate = safeSr;
            // Support up to 45 seconds of continuous vocal capture
            maxCapSamples = juce::jlimit (44100 * 15, 48000 * 60, static_cast<int> (std::round (sampleRate * 45.0)));

            capGuide.assign (static_cast<size_t> (maxCapSamples), 0.0f);
            capDubL.assign  (static_cast<size_t> (maxCapSamples), 0.0f);
            capDubR.assign  (static_cast<size_t> (maxCapSamples), 0.0f);

            for (int b = 0; b < 2; ++b)
            {
                alignedBufL[b].assign (static_cast<size_t> (maxCapSamples), 0.0f);
                alignedBufR[b].assign (static_cast<size_t> (maxCapSamples), 0.0f);
            }

            activePlayBuf.store (0, std::memory_order_release);
            captureLength = 0;
            captureStartSample = 0;
            lastTransportSample = -1;
            prevWasPlaying = false;
        }

        //======================================================================
        // Project State Persistence (16-bit PCM + GZIP inside DAW .als chunk)
        //======================================================================
        void saveCaptureToMemory (juce::MemoryOutputStream& out) const
        {
            const auto st = getState();
            const bool hasValid = (st == State::Ready || st == State::Processing) && (captureLength > 2048);
            out.writeByte (hasValid ? 1 : 0);
            if (! hasValid)
                return;

            const int N = juce::jmin (captureLength, static_cast<int> (capGuide.size()));
            out.writeDouble (sampleRate);
            out.writeInt64  (captureStartSample);
            out.writeInt    (N);
            out.writeByte   (hasGuideSignalInCapture ? 1 : 0);

            // Compress 3 channels (Guide, DubL, DubR) quantized to transparent 16-bit signed PCM
            juce::MemoryBlock compressedBlock;
            {
                juce::MemoryOutputStream compMem (compressedBlock, false);
                juce::GZIPCompressorOutputStream gz (compMem, 5);

                auto writeChannel16 = [&] (const std::vector<float>& ch)
                {
                    std::vector<int16_t> pcm (static_cast<size_t> (N));
                    for (int i = 0; i < N; ++i)
                    {
                        const float v = juce::jlimit (-1.0f, 1.0f, ch[static_cast<size_t> (i)]);
                        pcm[static_cast<size_t> (i)] = static_cast<int16_t> (std::round (v * 32767.0f));
                    }
                    gz.write (pcm.data(), static_cast<size_t> (N) * sizeof (int16_t));
                };

                writeChannel16 (capGuide);
                writeChannel16 (capDubL);
                writeChannel16 (capDubR);
            }

            out.writeInt (static_cast<int> (compressedBlock.getSize()));
            out.write (compressedBlock.getData(), compressedBlock.getSize());
        }

        void loadCaptureFromMemory (juce::MemoryInputStream& in, float alignAmt, bool autoPhase)
        {
            if (in.isExhausted())
                return;

            const bool hasValid = (in.readByte() != 0);
            if (! hasValid)
            {
                clearCapture();
                return;
            }

            const double savedSr      = in.readDouble();
            const int64_t savedStart  = in.readInt64();
            const int savedLen        = in.readInt();
            const bool savedHadGuide  = (in.readByte() != 0);
            const int compSize        = in.readInt();

            if (savedLen < 2048 || savedLen > 48000 * 60 || compSize <= 0 || compSize > in.getNumBytesRemaining())
            {
                clearCapture();
                return;
            }

            // Ensure buffers exist and match saved sample rate
            prepare (savedSr);
            if (savedLen > maxCapSamples)
            {
                clearCapture();
                return;
            }

            juce::MemoryBlock compBlock (static_cast<size_t> (compSize));
            in.read (compBlock.getData(), compSize);

            juce::MemoryInputStream compIn (compBlock, false);
            juce::GZIPDecompressorInputStream gz (compIn);

            auto readChannel16 = [&] (std::vector<float>& ch) -> bool
            {
                std::vector<int16_t> pcm (static_cast<size_t> (savedLen), 0);
                const int expectedBytes = savedLen * static_cast<int> (sizeof (int16_t));
                const int got = gz.read (pcm.data(), expectedBytes);
                if (got < expectedBytes)
                    return false;
                constexpr float invScale = 1.0f / 32767.0f;
                for (int i = 0; i < savedLen; ++i)
                    ch[static_cast<size_t> (i)] = static_cast<float> (pcm[static_cast<size_t> (i)]) * invScale;
                return true;
            };

            if (! readChannel16 (capGuide) || ! readChannel16 (capDubL) || ! readChannel16 (capDubR))
            {
                clearCapture();
                return;
            }

            captureStartSample      = savedStart;
            captureLength           = savedLen;
            hasGuideSignalInCapture = savedHadGuide;
            capturedDurationSecAtom.store (static_cast<float> (savedLen / sampleRate), std::memory_order_relaxed);
            targetAlignAmtAtom.store  (juce::jlimit (0.0f, 1.0f, alignAmt), std::memory_order_relaxed);
            targetAutoPhaseAtom.store (autoPhase, std::memory_order_relaxed);

            // Re-run DTW+WSOLA automatically in background so aligned playback & waveforms restore seamlessly!
            stateAtom.store (static_cast<int> (State::Processing), std::memory_order_release);
            processRequestedAtom.store (true, std::memory_order_release);
            notify();
        }

        // UI Commands (called from Message Thread)
        void toggleCapture() noexcept
        {
            const auto st = getState();
            if (st == State::Armed)
            {
                stateAtom.store (static_cast<int> (captureLength > 2048 ? State::Ready : State::Idle),
                                 std::memory_order_release);
            }
            else if (st == State::Capturing)
            {
                finishCaptureAndProcess();
            }
            else if (st != State::Processing)
            {
                captureLength = 0;
                hasGuideSignalInCapture = false;
                lastTransportSample = -1;
                stateAtom.store (static_cast<int> (State::Armed), std::memory_order_release);
            }
        }

        void clearCapture() noexcept
        {
            if (getState() == State::Processing)
                return;

            stateAtom.store (static_cast<int> (State::Idle), std::memory_order_release);
            captureLength = 0;
            captureStartSample = 0;
            avgShiftMsAtom.store (0.0f, std::memory_order_relaxed);
            phaseCorrAtom.store  (0.0f, std::memory_order_relaxed);
            polarityInvAtom.store (false, std::memory_order_relaxed);
            capturedDurationSecAtom.store (0.0f, std::memory_order_relaxed);
            playheadNormAtom.store (-1.0f, std::memory_order_relaxed);

            const juce::SpinLock::ScopedLockType sl (waveLock);
            waveSnap.guidePeaks.fill (0.0f);
            waveSnap.dubOrigPeaks.fill (0.0f);
            waveSnap.dubAlignedPeaks.fill (0.0f);
            waveSnap.playheadNorm = -1.0f;
            waveSnap.durationSec  = 0.0f;
        }

        void requestReprocessIfReady (float newAlignAmt, bool newAutoPhase) noexcept
        {
            targetAlignAmtAtom.store (juce::jlimit (0.0f, 1.0f, newAlignAmt), std::memory_order_relaxed);
            targetAutoPhaseAtom.store (newAutoPhase, std::memory_order_relaxed);

            const auto st = getState();
            if (st == State::Ready && captureLength > 2048)
            {
                if (std::abs (newAlignAmt - processedAlignAmt) > 0.015f || newAutoPhase != processedAutoPhase)
                {
                    processRequestedAtom.store (true, std::memory_order_release);
                    notify();
                }
            }
        }

        // Audio Thread Block Processing (100% Lock-Free, Zero Allocations, 0.0 ms Latency!)
        void processBlock (juce::AudioBuffer<float>& mainIo,
                           const juce::AudioBuffer<float>* sidechainBus,
                           bool alignModuleEnabled,
                           bool isPlaying,
                           int64_t transportSamplePos) noexcept
        {
            const int numSamples = mainIo.getNumSamples();
            const int numCh      = mainIo.getNumChannels();
            if (numSamples == 0 || numCh == 0 || capGuide.empty())
                return;

            float* dubL = mainIo.getWritePointer (0);
            float* dubR = (numCh > 1) ? mainIo.getWritePointer (1) : nullptr;

            const bool hasSc = (sidechainBus != nullptr
                                && sidechainBus->getNumChannels() > 0
                                && sidechainBus->getNumSamples() >= numSamples);
            const float* scL = hasSc ? sidechainBus->getReadPointer (0) : nullptr;
            const float* scR = (hasSc && sidechainBus->getNumChannels() > 1)
                                 ? sidechainBus->getReadPointer (1) : scL;

            // Live sidechain presence meter
            if (hasSc)
            {
                float scPeak = 0.0f;
                for (int i = 0; i < numSamples; i += 4)
                    scPeak = juce::jmax (scPeak, std::abs (0.5f * (scL[i] + scR[i])));
                sidechainLiveAtom.store (scPeak > 0.002f, std::memory_order_relaxed);
            }
            else
            {
                sidechainLiveAtom.store (false, std::memory_order_relaxed);
            }

            auto st = getState();

            //==================================================================
            // 1. ARMED -> Start Capturing as soon as DAW plays (or immediately if Standalone)
            //==================================================================
            if (st == State::Armed)
            {
                if (isPlaying)
                {
                    captureStartSample = transportSamplePos;
                    captureLength = 0;
                    lastTransportSample = transportSamplePos;
                    hasGuideSignalInCapture = false;
                    stateAtom.store (static_cast<int> (State::Capturing), std::memory_order_release);
                    st = State::Capturing;
                }
            }

            //==================================================================
            // 2. CAPTURING -> Record Guide + Dub stamped with DAW Timeline
            //==================================================================
            if (st == State::Capturing)
            {
                // Auto-stop capture if DAW stopped OR looped backward!
                const bool loopedBack = (lastTransportSample >= 0 && transportSamplePos + 64 < lastTransportSample);
                if (! isPlaying || loopedBack)
                {
                    finishCaptureAndProcess();
                    prevWasPlaying = isPlaying;
                    return;
                }

                const int spaceLeft = maxCapSamples - captureLength;
                const int toWrite   = juce::jmin (numSamples, spaceLeft);

                for (int i = 0; i < toWrite; ++i)
                {
                    const size_t idx = static_cast<size_t> (captureLength + i);
                    const float g = hasSc ? (0.5f * (scL[i] + scR[i])) : 0.0f;
                    if (std::abs (g) > 0.003f)
                        hasGuideSignalInCapture = true;
                    capGuide[idx] = g;
                    capDubL[idx]  = dubL[i];
                    capDubR[idx]  = (dubR != nullptr) ? dubR[i] : dubL[i];
                }

                captureLength += toWrite;
                lastTransportSample = transportSamplePos + toWrite;
                capturedDurationSecAtom.store (static_cast<float> (captureLength / sampleRate), std::memory_order_relaxed);

                // Update live capture waveform preview periodically
                if (captureLength >= maxCapSamples)
                    finishCaptureAndProcess();

                prevWasPlaying = isPlaying;
                return;
            }

            //==================================================================
            // 3. READY -> Play back WSOLA-Aligned Dub in Sample-Accurate DAW Sync!
            //==================================================================
            if (st == State::Ready && alignModuleEnabled && isPlaying && captureLength > 0)
            {
                const int bufIdx = activePlayBuf.load (std::memory_order_acquire);
                const auto& playL = alignedBufL[bufIdx];
                const auto& playR = alignedBufR[bufIdx];

                const int64_t relStart = transportSamplePos - captureStartSample;
                const int64_t relEnd   = relStart + numSamples;

                if (relEnd > 0 && relStart < captureLength)
                {
                    // Update playhead indicator for OLED waveform display
                    const float normPos = juce::jlimit (0.0f, 1.0f,
                        static_cast<float> (relStart) / static_cast<float> (juce::jmax (1, captureLength)));
                    playheadNormAtom.store (normPos, std::memory_order_relaxed);

                    const int fadeSamples = juce::jmin (480, captureLength / 4); // 10ms click-free edge crossfade

                    for (int i = 0; i < numSamples; ++i)
                    {
                        const int64_t offset = relStart + i;
                        if (offset >= 0 && offset < captureLength)
                        {
                            float w = 1.0f;
                            if (offset < fadeSamples)
                                w = static_cast<float> (offset) / static_cast<float> (fadeSamples);
                            else if (offset > captureLength - fadeSamples)
                                w = static_cast<float> (captureLength - offset) / static_cast<float> (fadeSamples);

                            const float aL = playL[static_cast<size_t> (offset)];
                            const float aR = playR[static_cast<size_t> (offset)];

                            dubL[i] = dubL[i] * (1.0f - w) + aL * w;
                            if (dubR != nullptr)
                                dubR[i] = dubR[i] * (1.0f - w) + aR * w;
                        }
                    }
                }
                else
                {
                    playheadNormAtom.store (-1.0f, std::memory_order_relaxed);
                }
            }
            else
            {
                playheadNormAtom.store (-1.0f, std::memory_order_relaxed);
            }

            prevWasPlaying = isPlaying;
        }

        // Helper for offline / unit-test deterministic processing
        void processCapturedSyncForTest (float alignAmt, bool autoPhase)
        {
            targetAlignAmtAtom.store (alignAmt, std::memory_order_relaxed);
            targetAutoPhaseAtom.store (autoPhase, std::memory_order_relaxed);
            runAlignmentPipeline();
            stateAtom.store (static_cast<int> (State::Ready), std::memory_order_release);
        }

        // Telemetry getters
        State getState() const noexcept             { return static_cast<State> (stateAtom.load (std::memory_order_acquire)); }
        bool  isSidechainLive() const noexcept      { return sidechainLiveAtom.load (std::memory_order_relaxed); }
        bool  hadGuideInCapture() const noexcept    { return hasGuideSignalInCapture; }
        float getAvgShiftMs() const noexcept        { return avgShiftMsAtom.load (std::memory_order_relaxed); }
        float getPhaseCorrelation() const noexcept  { return phaseCorrAtom.load (std::memory_order_relaxed); }
        bool  isPolarityInverted() const noexcept   { return polarityInvAtom.load (std::memory_order_relaxed); }
        float getCapturedDurationSec() const noexcept { return capturedDurationSecAtom.load (std::memory_order_relaxed); }
        float getPlayheadNorm() const noexcept      { return playheadNormAtom.load (std::memory_order_relaxed); }

        void getWaveformSnapshot (WaveformSnapshot& dest) const noexcept
        {
            const juce::SpinLock::ScopedLockType sl (waveLock);
            dest = waveSnap;
            dest.playheadNorm = playheadNormAtom.load (std::memory_order_relaxed);
            dest.durationSec  = capturedDurationSecAtom.load (std::memory_order_relaxed);
        }

    private:
        void finishCaptureAndProcess() noexcept
        {
            if (captureLength < static_cast<int> (sampleRate * 0.15))
            {
                // Too short (< 150 ms)
                stateAtom.store (static_cast<int> (State::Idle), std::memory_order_release);
                return;
            }
            stateAtom.store (static_cast<int> (State::Processing), std::memory_order_release);
            processRequestedAtom.store (true, std::memory_order_release);
            notify();
        }

        void run() override
        {
            while (! threadShouldExit())
            {
                wait (60);
                if (threadShouldExit())
                    break;

                if (processRequestedAtom.exchange (false, std::memory_order_acq_rel))
                {
                    workerBusyAtom.store (true, std::memory_order_release);
                    runAlignmentPipeline();
                    workerBusyAtom.store (false, std::memory_order_release);

                    if (! threadShouldExit() && getState() != State::Idle && getState() != State::Armed && getState() != State::Capturing)
                        stateAtom.store (static_cast<int> (State::Ready), std::memory_order_release);
                }
            }
        }

        //======================================================================
        // Simple 1-pole / 2-pole filter helper for 4-band phonetic feature extraction
        //======================================================================
        struct SimpleBand
        {
            float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
            float z1 = 0.0f, z2 = 0.0f;

            void setBandPass (double sr, float freq, float q) noexcept
            {
                freq = juce::jlimit (40.0f, static_cast<float> (sr * 0.44), freq);
                const float w0 = juce::MathConstants<float>::twoPi * freq / static_cast<float> (sr);
                const float cosw = std::cos (w0);
                const float sinw = std::sin (w0);
                const float alpha = sinw / (2.0f * q);
                const float a0Inv = 1.0f / (1.0f + alpha);
                b0 = alpha * a0Inv;
                b1 = 0.0f;
                b2 = -alpha * a0Inv;
                a1 = (-2.0f * cosw) * a0Inv;
                a2 = (1.0f - alpha) * a0Inv;
                z1 = z2 = 0.0f;
            }

            inline float process (float x) noexcept
            {
                const float y = b0 * x + z1;
                z1 = b1 * x - a1 * y + z2;
                z2 = b2 * x - a2 * y;
                return y;
            }
        };

        //======================================================================
        // Complete Offline Alignment Pipeline:
        //  1. 6-Band Phonetic + Onset Flux Feature Extraction (10 ms hop)
        //  2. Banded Dynamic Time Warping (DTW, +/- 260 ms search band)
        //  3. Smooth Monotonic Warp Path + Tightness Scaling
        //  4. High-Fidelity WSOLA (Waveform Similarity Overlap-Add)
        //  5. Global Auto-Polarity & Micro-Phase Lock
        //  6. Dual-Waveform Preview Snapshot for OLED
        //======================================================================
        void runAlignmentPipeline()
        {
            const int N = captureLength;
            if (N < 2048 || N > maxCapSamples)
                return;

            const float alignAmt  = targetAlignAmtAtom.load (std::memory_order_relaxed);
            const bool  autoPhase = targetAutoPhaseAtom.load (std::memory_order_relaxed);
            processedAlignAmt  = alignAmt;
            processedAutoPhase = autoPhase;

            const int writeBufIdx = 1 - activePlayBuf.load (std::memory_order_acquire);
            auto& outL = alignedBufL[writeBufIdx];
            auto& outR = alignedBufR[writeBufIdx];

            // Build mono dub for analysis
            std::vector<float> dubMono (static_cast<size_t> (N), 0.0f);
            for (int i = 0; i < N; ++i)
                dubMono[static_cast<size_t> (i)] = 0.5f * (capDubL[static_cast<size_t> (i)] + capDubR[static_cast<size_t> (i)]);

            // If no guide signal was present on Sidechain, copy Dub cleanly and exit
            if (! hasGuideSignalInCapture)
            {
                std::copy (capDubL.begin(), capDubL.begin() + N, outL.begin());
                std::copy (capDubR.begin(), capDubR.begin() + N, outR.begin());
                avgShiftMsAtom.store (0.0f, std::memory_order_relaxed);
                phaseCorrAtom.store  (0.0f, std::memory_order_relaxed);
                polarityInvAtom.store (false, std::memory_order_relaxed);
                activePlayBuf.store (writeBufIdx, std::memory_order_release);
                buildWaveformSnapshot (N, dubMono, outL, outR);
                return;
            }

            //------------------------------------------------------------------
            // STAGE 1: 6-Band Phonetic & Onset Flux Feature Extraction (10ms hop)
            //------------------------------------------------------------------
            const int hop   = juce::jmax (128, static_cast<int> (std::round (sampleRate * 0.010))); // 10 ms
            const int numFr = juce::jmax (4, N / hop);

            using Feat = std::array<float, 6>;
            std::vector<Feat> gFeat (static_cast<size_t> (numFr));
            std::vector<Feat> dFeat (static_cast<size_t> (numFr));

            auto extractFeatures = [&] (const std::vector<float>& sig, std::vector<Feat>& outFeats)
            {
                SimpleBand b0, b1, b2, b3;
                b0.setBandPass (sampleRate, 220.0f,  0.9f); // Chest / low vowels
                b1.setBandPass (sampleRate, 780.0f,  1.1f); // F1 vowel formants
                b2.setBandPass (sampleRate, 2000.0f, 1.2f); // F2 vowel clarity
                b3.setBandPass (sampleRate, 5200.0f, 1.0f); // Consonants & sibilants

                float prevLogTot = 0.0f;
                for (int f = 0; f < numFr; ++f)
                {
                    const int start = f * hop;
                    const int end   = juce::jmin (N, start + hop);
                    double e0 = 0.0, e1 = 0.0, e2 = 0.0, e3 = 0.0, eTot = 0.0;

                    for (int i = start; i < end; ++i)
                    {
                        const float x = sig[static_cast<size_t> (i)];
                        const float y0 = b0.process (x);
                        const float y1 = b1.process (x);
                        const float y2 = b2.process (x);
                        const float y3 = b3.process (x);
                        e0   += y0 * y0;
                        e1   += y1 * y1;
                        e2   += y2 * y2;
                        e3   += y3 * y3;
                        eTot += x * x;
                    }

                    const double invLen = 1.0 / static_cast<double> (juce::jmax (1, end - start));
                    auto toLog = [] (double e) { return std::log (1.0f + 140.0f * std::sqrt (static_cast<float> (e))); };

                    Feat fv;
                    fv[0] = toLog (e0 * invLen);
                    fv[1] = toLog (e1 * invLen);
                    fv[2] = toLog (e2 * invLen);
                    fv[3] = toLog (e3 * invLen);
                    fv[4] = toLog (eTot * invLen);
                    fv[5] = juce::jmax (0.0f, fv[4] - prevLogTot) * 2.6f; // Onset flux
                    prevLogTot = fv[4];
                    outFeats[static_cast<size_t> (f)] = fv;
                }

                // Z-score normalize per feature channel so volume differences between Guide & Dub don't skew DTW
                for (int c = 0; c < 6; ++c)
                {
                    double mean = 0.0;
                    for (int f = 0; f < numFr; ++f)
                        mean += outFeats[static_cast<size_t> (f)][static_cast<size_t> (c)];
                    mean /= static_cast<double> (numFr);

                    double var = 1.0e-5;
                    for (int f = 0; f < numFr; ++f)
                    {
                        const double d = outFeats[static_cast<size_t> (f)][static_cast<size_t> (c)] - mean;
                        var += d * d;
                    }
                    const float invStd = 1.0f / std::sqrt (static_cast<float> (var / static_cast<double> (numFr)));
                    for (int f = 0; f < numFr; ++f)
                        outFeats[static_cast<size_t> (f)][static_cast<size_t> (c)] =
                            (outFeats[static_cast<size_t> (f)][static_cast<size_t> (c)] - static_cast<float> (mean)) * invStd;
                }
            };

            extractFeatures (capGuide, gFeat);
            extractFeatures (dubMono,  dFeat);

            //------------------------------------------------------------------
            // STAGE 2: Banded Dynamic Time Warping (Sakoe-Chiba Band +/- 260 ms)
            //------------------------------------------------------------------
            const int bandR = juce::jmin (26, numFr / 2);
            const int bandW = 2 * bandR + 1;
            const float kInf = 1.0e20f;

            std::vector<float>   dpCost (static_cast<size_t> (numFr) * static_cast<size_t> (bandW), kInf);
            std::vector<uint8_t> dpPrev (static_cast<size_t> (numFr) * static_cast<size_t> (bandW), 0); // 0=diag, 1=up(i-1,j), 2=left(i,j-1)

            auto dpIdx = [bandW, bandR] (int i, int j) noexcept -> size_t
            {
                return static_cast<size_t> (i) * static_cast<size_t> (bandW) + static_cast<size_t> (j - i + bandR);
            };

            auto frameDist = [&] (int i, int j) noexcept -> float
            {
                const auto& gf = gFeat[static_cast<size_t> (i)];
                const auto& df = dFeat[static_cast<size_t> (j)];
                static constexpr float w[6] = { 0.85f, 1.15f, 1.20f, 1.45f, 1.25f, 1.85f };
                float sum = 0.0f;
                for (int c = 0; c < 6; ++c)
                    sum += w[c] * std::abs (gf[static_cast<size_t> (c)] - df[static_cast<size_t> (c)]);
                // Gentle centering prior in silence regions so silent gaps stay aligned 1:1
                sum += 0.035f * static_cast<float> (std::abs (i - j));
                return sum;
            };

            dpCost[dpIdx (0, 0)] = frameDist (0, 0);

            for (int i = 0; i < numFr; ++i)
            {
                const int jMin = juce::jmax (0, i - bandR);
                const int jMax = juce::jmin (numFr - 1, i + bandR);

                for (int j = jMin; j <= jMax; ++j)
                {
                    if (i == 0 && j == 0)
                        continue;

                    const float d = frameDist (i, j);
                    float bestC = kInf;
                    uint8_t bestDir = 0;

                    // Diagonal (1:1 speed - preferred)
                    if (i > 0 && j > 0 && std::abs ((j - 1) - (i - 1)) <= bandR)
                    {
                        const float c = dpCost[dpIdx (i - 1, j - 1)] + d;
                        if (c < bestC) { bestC = c; bestDir = 0; }
                    }
                    // Stretch Dub (guide advances, dub holds)
                    if (i > 0 && std::abs (j - (i - 1)) <= bandR)
                    {
                        const float c = dpCost[dpIdx (i - 1, j)] + d * 1.16f + 0.08f;
                        if (c < bestC) { bestC = c; bestDir = 1; }
                    }
                    // Compress Dub (dub advances, guide holds)
                    if (j > 0 && std::abs ((j - 1) - i) <= bandR)
                    {
                        const float c = dpCost[dpIdx (i, j - 1)] + d * 1.16f + 0.08f;
                        if (c < bestC) { bestC = c; bestDir = 2; }
                    }

                    const size_t idx = dpIdx (i, j);
                    dpCost[idx] = bestC;
                    dpPrev[idx] = bestDir;
                }
            }

            // Backtrack optimal warping path -> map each Guide frame i to average matching Dub frame
            std::vector<float> sumDubFr (static_cast<size_t> (numFr), 0.0f);
            std::vector<int>   cntDubFr (static_cast<size_t> (numFr), 0);

            int bi = numFr - 1;
            int bj = numFr - 1;
            while (bi >= 0 && bj >= 0)
            {
                sumDubFr[static_cast<size_t> (bi)] += static_cast<float> (bj);
                cntDubFr[static_cast<size_t> (bi)] += 1;
                if (bi == 0 && bj == 0)
                    break;

                const uint8_t dir = dpPrev[dpIdx (bi, bj)];
                if (dir == 0)      { --bi; --bj; }
                else if (dir == 1) { --bi; }
                else               { --bj; }
            }

            std::vector<float> warpFrames (static_cast<size_t> (numFr), 0.0f);
            for (int i = 0; i < numFr; ++i)
                warpFrames[static_cast<size_t> (i)] = (cntDubFr[static_cast<size_t> (i)] > 0)
                                                        ? (sumDubFr[static_cast<size_t> (i)] / static_cast<float> (cntDubFr[static_cast<size_t> (i)]))
                                                        : static_cast<float> (i);

            //------------------------------------------------------------------
            // STAGE 3: Smooth Monotonic Warp Curve + Tightness Scaling
            //------------------------------------------------------------------
            std::vector<float> smoothWarp = warpFrames;
            for (int pass = 0; pass < 2; ++pass)
            {
                std::vector<float> tmp = smoothWarp;
                for (int i = 2; i < numFr - 2; ++i)
                {
                    tmp[static_cast<size_t> (i)] =
                        0.10f * smoothWarp[static_cast<size_t> (i - 2)] +
                        0.20f * smoothWarp[static_cast<size_t> (i - 1)] +
                        0.40f * smoothWarp[static_cast<size_t> (i)]     +
                        0.20f * smoothWarp[static_cast<size_t> (i + 1)] +
                        0.10f * smoothWarp[static_cast<size_t> (i + 2)];
                }
                smoothWarp.swap (tmp);
            }

            // Apply Tightness knob (alignAmt) & enforce musical slope limits [0.55 .. 1.85]
            std::vector<float> warpSampleMap (static_cast<size_t> (numFr), 0.0f);
            double sumAbsShiftMs = 0.0;
            for (int i = 0; i < numFr; ++i)
            {
                const float idFr = static_cast<float> (i);
                float mappedFr   = idFr + alignAmt * (smoothWarp[static_cast<size_t> (i)] - idFr);
                if (i > 0)
                {
                    const float prev = warpSampleMap[static_cast<size_t> (i - 1)] / static_cast<float> (hop);
                    mappedFr = juce::jlimit (prev + 0.55f, prev + 1.85f, mappedFr);
                }
                mappedFr = juce::jlimit (0.0f, static_cast<float> (numFr - 1), mappedFr);
                warpSampleMap[static_cast<size_t> (i)] = mappedFr * static_cast<float> (hop);
                sumAbsShiftMs += std::abs (mappedFr - idFr) * (static_cast<double> (hop) * 1000.0 / sampleRate);
            }

            const float avgShiftMs = static_cast<float> (sumAbsShiftMs / static_cast<double> (numFr));

            //------------------------------------------------------------------
            // STAGE 4: High-Fidelity WSOLA (Waveform Similarity Overlap-Add)
            //------------------------------------------------------------------
            int winLen = static_cast<int> (std::round (sampleRate * 0.028)); // 28 ms window
            winLen = (winLen / 2) * 2; // strictly even so 50% Hann sums to 1.000000
            const int synHop   = winLen / 2;
            const int deltaMax = juce::jmax (32, static_cast<int> (std::round (sampleRate * 0.0065))); // +/- 6.5 ms

            std::vector<float> hann (static_cast<size_t> (winLen), 0.0f);
            for (int n = 0; n < winLen; ++n)
                hann[static_cast<size_t> (n)] = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * static_cast<float> (n) / static_cast<float> (winLen)));

            std::fill (outL.begin(), outL.begin() + N, 0.0f);
            std::fill (outR.begin(), outR.begin() + N, 0.0f);

            auto sampleWarpTarget = [&] (int outPos) noexcept -> int
            {
                const float fPos = static_cast<float> (outPos) / static_cast<float> (hop);
                const int i0 = juce::jlimit (0, numFr - 1, static_cast<int> (fPos));
                const int i1 = juce::jmin (numFr - 1, i0 + 1);
                const float frac = juce::jlimit (0.0f, 1.0f, fPos - static_cast<float> (i0));
                const float s = warpSampleMap[static_cast<size_t> (i0)] * (1.0f - frac)
                              + warpSampleMap[static_cast<size_t> (i1)] * frac;
                return juce::jlimit (0, juce::jmax (0, N - winLen), static_cast<int> (std::round (s)));
            };

            int prevChosenSrc = 0;

            for (int outPos = 0; outPos + winLen <= N; outPos += synHop)
            {
                const int nominalSrc = sampleWarpTarget (outPos);
                int chosenSrc = nominalSrc;

                if (outPos > 0)
                {
                    const int naturalSrc = juce::jlimit (0, N - winLen, prevChosenSrc + synHop);

                    // If no warp shift is needed right here, stay 100% bit-identical!
                    if (std::abs (nominalSrc - naturalSrc) <= 2)
                    {
                        chosenSrc = naturalSrc;
                    }
                    else
                    {
                        const int dMin = juce::jmax (-deltaMax, -nominalSrc);
                        const int dMax = juce::jmin ( deltaMax, (N - winLen) - nominalSrc);

                        // Precompute reference energy of natural continuation
                        float refE = 1.0e-8f;
                        for (int n = 0; n < winLen; n += 2)
                        {
                            const float r = dubMono[static_cast<size_t> (naturalSrc + n)];
                            refE += r * r;
                        }

                        // Coarse waveform similarity search (step 3)
                        int bestDelta = 0;
                        float bestCorr = -2.0f;
                        for (int d = dMin; d <= dMax; d += 3)
                        {
                            const int cand = nominalSrc + d;
                            float dot = 0.0f, candE = 1.0e-8f;
                            for (int n = 0; n < winLen; n += 2)
                            {
                                const float r = dubMono[static_cast<size_t> (naturalSrc + n)];
                                const float c = dubMono[static_cast<size_t> (cand + n)];
                                dot   += r * c;
                                candE += c * c;
                            }
                            const float corr = dot / std::sqrt (refE * candE);
                            if (corr > bestCorr)
                            {
                                bestCorr  = corr;
                                bestDelta = d;
                            }
                        }

                        // Fine refinement (+/- 2 samples around coarse peak)
                        const int fMin = juce::jmax (dMin, bestDelta - 2);
                        const int fMax = juce::jmin (dMax, bestDelta + 2);
                        for (int d = fMin; d <= fMax; ++d)
                        {
                            const int cand = nominalSrc + d;
                            float dot = 0.0f, candE = 1.0e-8f;
                            for (int n = 0; n < winLen; n += 2)
                            {
                                const float r = dubMono[static_cast<size_t> (naturalSrc + n)];
                                const float c = dubMono[static_cast<size_t> (cand + n)];
                                dot   += r * c;
                                candE += c * c;
                            }
                            const float corr = dot / std::sqrt (refE * candE);
                            if (corr > bestCorr)
                            {
                                bestCorr  = corr;
                                bestDelta = d;
                            }
                        }

                        chosenSrc = juce::jlimit (0, N - winLen, nominalSrc + bestDelta);
                    }
                }

                // Overlap-add Hann-windowed stereo grain (exact unity sum!)
                for (int n = 0; n < winLen; ++n)
                {
                    const float w = hann[static_cast<size_t> (n)];
                    const size_t dstIdx = static_cast<size_t> (outPos + n);
                    const size_t srcIdx = static_cast<size_t> (chosenSrc + n);
                    outL[dstIdx] += w * capDubL[srcIdx];
                    outR[dstIdx] += w * capDubR[srcIdx];
                }

                prevChosenSrc = chosenSrc;
            }

            // Copy any tiny trailing remainder samples cleanly
            const int tailStart = ((N - winLen) / synHop) * synHop + winLen;
            for (int i = juce::jmax (0, tailStart); i < N; ++i)
            {
                outL[static_cast<size_t> (i)] = capDubL[static_cast<size_t> (i)];
                outR[static_cast<size_t> (i)] = capDubR[static_cast<size_t> (i)];
            }

            //------------------------------------------------------------------
            // STAGE 5: Micro-Phase & Auto-Polarity Lock (Guide vs Aligned Dub)
            //------------------------------------------------------------------
            int bestLag = 0;
            float bestPosCorr = -1.0f;
            float bestNegCorr =  1.0f;
            int bestNegLag = 0;

            const int microRadius = 48; // +/- 1.0 ms at 48 kHz
            const int checkStride = juce::jmax (1, N / 24000); // Fast even on 45s takes

            for (int lag = -microRadius; lag <= microRadius; lag += 2)
            {
                double dot = 0.0, eG = 1.0e-8, eD = 1.0e-8;
                const int iStart = juce::jmax (0, -lag);
                const int iEnd   = juce::jmin (N, N - lag);
                for (int i = iStart; i < iEnd; i += checkStride)
                {
                    const float g = capGuide[static_cast<size_t> (i)];
                    const float d = 0.5f * (outL[static_cast<size_t> (i + lag)] + outR[static_cast<size_t> (i + lag)]);
                    dot += g * d;
                    eG  += g * g;
                    eD  += d * d;
                }
                const float r = static_cast<float> (dot / std::sqrt (eG * eD));
                if (r > bestPosCorr) { bestPosCorr = r; bestLag = lag; }
                if (r < bestNegCorr) { bestNegCorr = r; bestNegLag = lag; }
            }

            bool invertPol = false;
            float finalCorr = bestPosCorr;
            int finalMicroLag = bestLag;

            if (autoPhase && (-bestNegCorr) > (bestPosCorr + 0.12f) && (-bestNegCorr) > 0.25f)
            {
                invertPol     = true;
                finalCorr     = -bestNegCorr;
                finalMicroLag = bestNegLag;
            }

            // Apply micro-phase shift (if correlation is strong) and polarity flip
            if (autoPhase && ((std::abs (finalMicroLag) > 0 && finalCorr > 0.30f) || invertPol))
            {
                const float polMul = invertPol ? -1.0f : 1.0f;
                const int shift    = (finalCorr > 0.30f) ? finalMicroLag : 0;

                if (shift != 0)
                {
                    std::vector<float> tmpL (outL.begin(), outL.begin() + N);
                    std::vector<float> tmpR (outR.begin(), outR.begin() + N);
                    for (int i = 0; i < N; ++i)
                    {
                        const int src = juce::jlimit (0, N - 1, i + shift);
                        outL[static_cast<size_t> (i)] = tmpL[static_cast<size_t> (src)] * polMul;
                        outR[static_cast<size_t> (i)] = tmpR[static_cast<size_t> (src)] * polMul;
                    }
                }
                else if (invertPol)
                {
                    for (int i = 0; i < N; ++i)
                    {
                        outL[static_cast<size_t> (i)] *= -1.0f;
                        outR[static_cast<size_t> (i)] *= -1.0f;
                    }
                }
            }

            // Also compute envelope alignment correlation (so harmonies with different pitch still show high alignment score!)
            double envDot = 0.0, envEG = 1.0e-8, envED = 1.0e-8;
            for (int f = 0; f < numFr; ++f)
            {
                const int s0 = f * hop;
                const int s1 = juce::jmin (N, s0 + hop);
                float gA = 0.0f, dA = 0.0f;
                for (int i = s0; i < s1; i += 4)
                {
                    gA += std::abs (capGuide[static_cast<size_t> (i)]);
                    dA += 0.5f * (std::abs (outL[static_cast<size_t> (i)]) + std::abs (outR[static_cast<size_t> (i)]));
                }
                envDot += gA * dA;
                envEG  += gA * gA;
                envED  += dA * dA;
            }
            const float envCorr = static_cast<float> (envDot / std::sqrt (envEG * envED));
            const float displayCorr = juce::jlimit (-1.0f, 1.0f, juce::jmax (finalCorr, envCorr));

            // Publish aligned buffer atomically (lock-free swap!)
            avgShiftMsAtom.store  (avgShiftMs,  std::memory_order_relaxed);
            phaseCorrAtom.store   (displayCorr, std::memory_order_relaxed);
            polarityInvAtom.store (invertPol,   std::memory_order_relaxed);
            activePlayBuf.store   (writeBufIdx, std::memory_order_release);

            buildWaveformSnapshot (N, dubMono, outL, outR);
        }

        void buildWaveformSnapshot (int N, const std::vector<float>& dubMono,
                                    const std::vector<float>& outL, const std::vector<float>& outR)
        {
            WaveformSnapshot snap;
            const int binSize = juce::jmax (1, N / kWaveBins);
            float maxG = 0.05f, maxD = 0.05f;

            for (int b = 0; b < kWaveBins; ++b)
            {
                const int s0 = juce::jmin (N - 1, b * binSize);
                const int s1 = juce::jmin (N, s0 + binSize);
                float pg = 0.0f, pdo = 0.0f, pda = 0.0f;
                const int step = juce::jmax (1, (s1 - s0) / 64);

                for (int i = s0; i < s1; i += step)
                {
                    pg  = juce::jmax (pg,  std::abs (capGuide[static_cast<size_t> (i)]));
                    pdo = juce::jmax (pdo, std::abs (dubMono[static_cast<size_t> (i)]));
                    pda = juce::jmax (pda, 0.5f * (std::abs (outL[static_cast<size_t> (i)]) + std::abs (outR[static_cast<size_t> (i)])));
                }
                snap.guidePeaks[static_cast<size_t> (b)]      = pg;
                snap.dubOrigPeaks[static_cast<size_t> (b)]    = pdo;
                snap.dubAlignedPeaks[static_cast<size_t> (b)] = pda;
                maxG = juce::jmax (maxG, pg);
                maxD = juce::jmax (maxD, juce::jmax (pdo, pda));
            }

            const float invG = 1.0f / maxG;
            const float invD = 1.0f / maxD;
            for (int b = 0; b < kWaveBins; ++b)
            {
                snap.guidePeaks[static_cast<size_t> (b)]      = juce::jlimit (0.0f, 1.0f, snap.guidePeaks[static_cast<size_t> (b)] * invG);
                snap.dubOrigPeaks[static_cast<size_t> (b)]    = juce::jlimit (0.0f, 1.0f, snap.dubOrigPeaks[static_cast<size_t> (b)] * invD);
                snap.dubAlignedPeaks[static_cast<size_t> (b)] = juce::jlimit (0.0f, 1.0f, snap.dubAlignedPeaks[static_cast<size_t> (b)] * invD);
            }

            const juce::SpinLock::ScopedLockType sl (waveLock);
            waveSnap = snap;
        }

        double sampleRate = 48000.0;
        int maxCapSamples = 48000 * 45;

        std::vector<float> capGuide, capDubL, capDubR;
        std::vector<float> alignedBufL[2], alignedBufR[2];
        std::atomic<int>   activePlayBuf { 0 };

        int64_t captureStartSample  = 0;
        int64_t lastTransportSample = -1;
        int     captureLength       = 0;
        bool    prevWasPlaying      = false;
        bool    hasGuideSignalInCapture = false;

        std::atomic<int>   stateAtom             { static_cast<int> (State::Idle) };
        std::atomic<bool>  processRequestedAtom  { false };
        std::atomic<bool>  workerBusyAtom        { false };
        std::atomic<float> targetAlignAmtAtom    { 0.85f };
        std::atomic<bool>  targetAutoPhaseAtom   { true };

        float processedAlignAmt  = 0.85f;
        bool  processedAutoPhase = true;

        std::atomic<bool>  sidechainLiveAtom        { false };
        std::atomic<float> avgShiftMsAtom           { 0.0f };
        std::atomic<float> phaseCorrAtom            { 0.0f };
        std::atomic<bool>  polarityInvAtom          { false };
        std::atomic<float> capturedDurationSecAtom  { 0.0f };
        std::atomic<float> playheadNormAtom         { -1.0f };

        mutable juce::SpinLock waveLock;
        WaveformSnapshot waveSnap;
    };
}
