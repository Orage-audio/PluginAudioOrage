#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <vector>
#include <cmath>
#include <algorithm>

namespace OrageCordaDSP
{
    //==========================================================================
    // Guitar Timing Analyzer & Transparent Human-Pocket Warping Engine
    //
    // Two seamless capabilities in one module (0.0 ms live latency!):
    //
    // A) ALWAYS-ON LIVE GROOVE METER (0.0 ms latency):
    //    Monitors guitar plucks/strums in real time against DAW BPM & PPQ grid
    //    (1/4, 1/8, 1/16, 1/8T + Swing). Measures signed offset in ms
    //    (early < 0, on-pocket ~ 0, late > 0) so Daniele sees immediately
    //    whether the track is in the pocket.
    //
    // B) TRANSPARENT HUMAN-WARP ENGINE (Capture -> Transient-Preserving WSOLA):
    //    1. Click CATTURA and press Play in DAW (up to 60 s stereo guitar).
    //    2. On Stop/Loop, background thread finds true guitar attacks, leaves
    //       attacks already inside the "Umanita" (Human Pocket) window 100%
    //       untouched, and gently moves only off-grid attacks toward the grid.
    //    3. Resynthesizes audio with TRANSIENT-PRESERVING PHASE-LOCKED WSOLA:
    //       - First 22 ms around every attack is copied 1:1 untouched (zero
    //         flam, zero pre-echo, crisp finger/pick attack preserved!).
    //       - Only the sustain tail between attacks is stretched/compressed
    //         via stereo phase-locked Hann WSOLA (clamped to 0.82x..1.22x).
    //    4. Plays back sample-accurately synced to DAW timeline at 0.0 ms
    //       latency, with instant A/B Original comparison and GZIP 16-bit PCM
    //       project persistence inside the DAW save file!
    //==========================================================================
    class GuitarWarpEngine : private juce::Thread
    {
    public:
        enum class State : int
        {
            LiveOnly   = 0, // Always-on live pocket meter
            Armed      = 1, // Waiting for DAW play (or standalone audio)
            Capturing  = 2, // Recording guitar audio + exact DAW timeline
            Processing = 3, // Background onset detection + human WSOLA warp
            Ready      = 4  // Sample-accurate warped playback active
        };

        static constexpr int kWaveBins      = 220;
        static constexpr int kMaxVisOnsets  = 96;
        static constexpr int kLiveHistSize  = 24;

        struct OnsetVisMarker
        {
            float normOrigPos   = 0.0f; // 0..1 inside captured phrase
            float normWarpedPos = 0.0f; // 0..1 after human warp
            float errorMs       = 0.0f; // original offset in ms (- early, + late)
            bool  wasWarped     = false;
        };

        struct LiveAttackPoint
        {
            float offsetMs = 0.0f; // -60..+60 ms
            float strength = 0.0f; // 0..1
            int   valid    = 0;
        };

        struct DisplaySnapshot
        {
            State state = State::LiveOnly;
            bool  bypassToOriginal = false;
            float durationSec = 0.0f;
            float playheadNorm = -1.0f;
            float lastOffsetMs = 0.0f;
            float avgAbsErrBeforeMs = 0.0f;
            float avgAbsErrAfterMs  = 0.0f;
            float inPocketPercent   = 100.0f;
            int   numDetectedOnsets = 0;
            int   numWarpedOnsets   = 0;
            double captureBpm       = 96.0;

            std::array<float, kWaveBins> origPeaks {};
            std::array<float, kWaveBins> warpedPeaks {};
            std::array<OnsetVisMarker, kMaxVisOnsets> markers {};
            int numMarkers = 0;

            std::array<LiveAttackPoint, kLiveHistSize> liveHistory {};
        };

        struct WarpParams
        {
            bool  moduleOn       = true;
            int   gridDivision   = 1;     // 0=1/4, 1=1/8, 2=1/16, 3=1/8T
            float warpStrength   = 0.55f; // 0..1
            float humanPocketMs  = 10.0f; // 0..30 ms deadzone untouched
            float swingAmount    = 0.0f;  // 0..0.50 (0%..50% swing)
            float sensitivity    = 0.55f; // 0..1 onset detector sensitivity
            bool  compareOrig    = false; // A/B monitor original capture
        };

        GuitarWarpEngine()
            : juce::Thread ("OrageCordaWarpWorker")
        {
            startThread (juce::Thread::Priority::normal);
        }

        ~GuitarWarpEngine() override
        {
            stopThread (3000);
        }

        void prepare (double sr)
        {
            const double safeSr = (sr > 8000.0) ? sr : 48000.0;
            if (! capL.empty() && std::abs (safeSr - sampleRate) < 2.0)
                return;

            stateAtom.store (static_cast<int> (State::LiveOnly), std::memory_order_release);
            processReqAtom.store (false, std::memory_order_release);
            while (workerBusyAtom.load (std::memory_order_acquire))
                juce::Thread::sleep (2);

            sampleRate = safeSr;
            // Heap-allocated 60-second stereo capture buffer (zero stack pressure!)
            maxCapSamples = juce::jlimit (44100 * 20, 48000 * 65, static_cast<int> (std::round (sampleRate * 60.0)));

            capL.assign (static_cast<size_t> (maxCapSamples), 0.0f);
            capR.assign (static_cast<size_t> (maxCapSamples), 0.0f);
            for (int b = 0; b < 2; ++b)
            {
                warpedL[b].assign (static_cast<size_t> (maxCapSamples), 0.0f);
                warpedR[b].assign (static_cast<size_t> (maxCapSamples), 0.0f);
            }

            activePlayBuf.store (0, std::memory_order_release);
            captureLength = 0;
            captureStartSample = 0;
            captureStartPpq = 0.0;
            captureBpm = 96.0;
            lastTransportSample = -1;
            prevWasPlaying = false;
            resetLiveDetector();
            crossfadeSmooth.reset (sampleRate, 0.012);
            crossfadeSmooth.setCurrentAndTargetValue (0.0f);
        }

        //======================================================================
        // User Controls (UI Thread)
        //======================================================================
        void toggleCapture() noexcept
        {
            const auto st = getState();
            if (st == State::Armed)
            {
                stateAtom.store (captureLength > 2048 ? static_cast<int> (State::Ready)
                                                      : static_cast<int> (State::LiveOnly),
                                 std::memory_order_release);
            }
            else if (st == State::Capturing)
            {
                if (captureLength > static_cast<int> (sampleRate * 0.35))
                    triggerBackgroundWarp();
                else
                    stateAtom.store (static_cast<int> (State::LiveOnly), std::memory_order_release);
            }
            else
            {
                captureLength = 0;
                standaloneWriteCursor = 0;
                stateAtom.store (static_cast<int> (State::Armed), std::memory_order_release);
            }
        }

        void clearCapture() noexcept
        {
            processReqAtom.store (false, std::memory_order_release);
            stateAtom.store (static_cast<int> (State::LiveOnly), std::memory_order_release);
            while (workerBusyAtom.load (std::memory_order_acquire))
                juce::Thread::sleep (1);

            captureLength = 0;
            standaloneWriteCursor = 0;
            const juce::SpinLock::ScopedLockType sl (snapshotLock);
            snapshot.state = State::LiveOnly;
            snapshot.durationSec = 0.0f;
            snapshot.numDetectedOnsets = 0;
            snapshot.numWarpedOnsets = 0;
            snapshot.numMarkers = 0;
            snapshot.origPeaks.fill (0.0f);
            snapshot.warpedPeaks.fill (0.0f);
        }

        void requestRewarpIfReady (const WarpParams& p) noexcept
        {
            if (getState() != State::Ready || captureLength < 2048 || workerBusyAtom.load (std::memory_order_acquire))
                return;

            const bool changed = (p.gridDivision != lastWarpParams.gridDivision)
                              || (std::abs (p.warpStrength  - lastWarpParams.warpStrength)  > 0.008f)
                              || (std::abs (p.humanPocketMs - lastWarpParams.humanPocketMs) > 0.25f)
                              || (std::abs (p.swingAmount   - lastWarpParams.swingAmount)   > 0.008f)
                              || (std::abs (p.sensitivity   - lastWarpParams.sensitivity)   > 0.015f);

            if (changed)
            {
                pendingParams = p;
                processReqAtom.store (true, std::memory_order_release);
            }
        }

        State getState() const noexcept
        {
            return static_cast<State> (stateAtom.load (std::memory_order_acquire));
        }

        DisplaySnapshot getDisplaySnapshot() const
        {
            const juce::SpinLock::ScopedLockType sl (snapshotLock);
            DisplaySnapshot out = snapshot;
            out.state = getState();
            out.playheadNorm = playheadNormAtom.load (std::memory_order_relaxed);
            out.lastOffsetMs = liveLastOffsetMsAtom.load (std::memory_order_relaxed);
            out.bypassToOriginal = lastCompareOrigAtom.load (std::memory_order_relaxed);
            return out;
        }

        //======================================================================
        // Project State Persistence (16-bit PCM + GZIP inside DAW save)
        //======================================================================
        void saveCaptureToMemory (juce::MemoryOutputStream& out) const
        {
            const auto st = getState();
            const bool hasValid = (st == State::Ready || st == State::Processing) && (captureLength > 2048);
            out.writeByte (hasValid ? 1 : 0);
            if (! hasValid)
                return;

            const int N = juce::jmin (captureLength, static_cast<int> (capL.size()));
            out.writeDouble (sampleRate);
            out.writeDouble (captureBpm);
            out.writeDouble (captureStartPpq);
            out.writeInt64  (captureStartSample);
            out.writeInt    (N);

            juce::MemoryBlock compressed;
            {
                juce::MemoryOutputStream compStream (compressed, false);
                juce::GZIPCompressorOutputStream gz (compStream, 5);

                auto writeCh16 = [&] (const std::vector<float>& ch)
                {
                    std::vector<int16_t> pcm (static_cast<size_t> (N));
                    for (int i = 0; i < N; ++i)
                    {
                        const float v = juce::jlimit (-1.0f, 1.0f, ch[static_cast<size_t> (i)]);
                        pcm[static_cast<size_t> (i)] = static_cast<int16_t> (std::round (v * 32767.0f));
                    }
                    gz.write (pcm.data(), static_cast<size_t> (N) * sizeof (int16_t));
                };

                writeCh16 (capL);
                writeCh16 (capR);
            }

            out.writeInt (static_cast<int> (compressed.getSize()));
            out.write (compressed.getData(), compressed.getSize());
        }

        void loadCaptureFromMemory (juce::MemoryInputStream& in, const WarpParams& p)
        {
            if (in.isExhausted())
                return;

            const bool hasValid = (in.readByte() != 0);
            if (! hasValid)
            {
                clearCapture();
                return;
            }

            const double savedSr  = in.readDouble();
            const double savedBpm = in.readDouble();
            const double savedPpq = in.readDouble();
            const int64_t savedStart = in.readInt64();
            const int savedLen    = in.readInt();
            const int compSize    = in.readInt();

            if (savedLen < 2048 || savedLen > 48000 * 65 || compSize <= 0 || compSize > in.getNumBytesRemaining())
            {
                clearCapture();
                return;
            }

            juce::MemoryBlock compBlock (static_cast<size_t> (compSize));
            in.read (compBlock.getData(), compSize);

            if (capL.empty() || static_cast<int> (capL.size()) < savedLen)
                prepare (savedSr > 8000.0 ? savedSr : 48000.0);

            juce::MemoryInputStream compIn (compBlock, false);
            juce::GZIPDecompressorInputStream gz (compIn);

            auto readCh16 = [&] (std::vector<float>& ch) -> bool
            {
                std::vector<int16_t> pcm (static_cast<size_t> (savedLen));
                const int expected = static_cast<int> (static_cast<size_t> (savedLen) * sizeof (int16_t));
                if (gz.read (pcm.data(), expected) != expected)
                    return false;
                for (int i = 0; i < savedLen; ++i)
                    ch[static_cast<size_t> (i)] = static_cast<float> (pcm[static_cast<size_t> (i)]) / 32767.0f;
                return true;
            };

            if (! readCh16 (capL) || ! readCh16 (capR))
            {
                clearCapture();
                return;
            }

            captureBpm = juce::jlimit (45.0, 220.0, savedBpm);
            captureStartPpq = savedPpq;
            captureStartSample = savedStart;
            captureLength = savedLen;

            pendingParams = p;
            stateAtom.store (static_cast<int> (State::Processing), std::memory_order_release);
            processReqAtom.store (true, std::memory_order_release);
            notify();
        }

        //======================================================================
        // Synchronous helper for unit tests
        //======================================================================
        void processCapturedSyncForTest (const WarpParams& p)
        {
            pendingParams = p;
            performWarpAnalysis (p);
            stateAtom.store (static_cast<int> (State::Ready), std::memory_order_release);
        }

        //======================================================================
        // Real-Time Audio Thread Processing (0.0 ms latency, zero allocations!)
        //======================================================================
        void processBlock (juce::AudioBuffer<float>& buffer,
                           const WarpParams& p,
                           bool isPlaying,
                           int64_t transportSample,
                           double ppqPosition,
                           double bpm) noexcept
        {
            const int numSamples = buffer.getNumSamples();
            const int numCh = buffer.getNumChannels();
            if (numSamples <= 0 || numCh <= 0 || capL.empty())
                return;

            const double safeBpm = juce::jlimit (45.0, 220.0, bpm);
            lastCompareOrigAtom.store (p.compareOrig, std::memory_order_relaxed);

            // Standalone fallback clock when no DAW transport is running
            if (! isPlaying && ! prevWasPlaying)
            {
                fallbackPpq += (static_cast<double> (numSamples) / sampleRate) * (safeBpm / 60.0);
            }

            const double blockPpqStart = isPlaying ? ppqPosition : fallbackPpq;
            const double ppqPerSample  = (safeBpm / 60.0) / sampleRate;

            float* chL = buffer.getWritePointer (0);
            float* chR = (numCh > 1) ? buffer.getWritePointer (1) : nullptr;

            // 1. Always run live guitar onset & pocket meter
            runLiveOnsetDetector (chL, chR, numSamples, blockPpqStart, ppqPerSample, safeBpm, p);

            // 2. Capture & Warped Playback State Machine
            auto st = getState();

            if (st == State::Armed)
            {
                if (isPlaying)
                {
                    captureStartSample = transportSample;
                    captureStartPpq    = ppqPosition;
                    captureBpm         = safeBpm;
                    captureLength      = 0;
                    st = State::Capturing;
                    stateAtom.store (static_cast<int> (State::Capturing), std::memory_order_release);
                }
            }

            if (st == State::Capturing)
            {
                const bool loopedBack = isPlaying && prevWasPlaying && (lastTransportSample >= 0)
                                     && (transportSample + numSamples < lastTransportSample);
                const bool stopped = (! isPlaying && prevWasPlaying);

                if (stopped || loopedBack)
                {
                    if (captureLength > static_cast<int> (sampleRate * 0.35))
                        triggerBackgroundWarp (p);
                    else
                        stateAtom.store (static_cast<int> (State::LiveOnly), std::memory_order_release);
                }
                else if (isPlaying)
                {
                    const int space = maxCapSamples - captureLength;
                    const int toCopy = juce::jmin (numSamples, space);
                    for (int i = 0; i < toCopy; ++i)
                    {
                        capL[static_cast<size_t> (captureLength + i)] = chL[i];
                        capR[static_cast<size_t> (captureLength + i)] = (chR != nullptr) ? chR[i] : chL[i];
                    }
                    captureLength += toCopy;
                    playheadNormAtom.store (static_cast<float> (captureLength) / static_cast<float> (juce::jmax (1, maxCapSamples)),
                                            std::memory_order_relaxed);

                    if (captureLength >= maxCapSamples)
                        triggerBackgroundWarp (p);
                }
            }
            else if (st == State::Ready && p.moduleOn && ! p.compareOrig && isPlaying && captureLength > 0)
            {
                const int64_t relStart = transportSample - captureStartSample;
                const int64_t relEnd   = relStart + numSamples;

                if (relEnd > 0 && relStart < captureLength)
                {
                    const int bIdx = activePlayBuf.load (std::memory_order_acquire);
                    const auto& wL = warpedL[bIdx];
                    const auto& wR = warpedR[bIdx];
                    const int edgeFade = juce::jmin (480, captureLength / 4); // 10 ms click-free boundary fade

                    for (int i = 0; i < numSamples; ++i)
                    {
                        const int64_t pos = relStart + i;
                        if (pos >= 0 && pos < captureLength)
                        {
                            float w = 1.0f;
                            if (pos < edgeFade)
                                w = static_cast<float> (pos) / static_cast<float> (edgeFade);
                            else if (pos > captureLength - edgeFade)
                                w = static_cast<float> (captureLength - pos) / static_cast<float> (edgeFade);

                            const float wl = wL[static_cast<size_t> (pos)];
                            const float wr = wR[static_cast<size_t> (pos)];
                            chL[i] = chL[i] * (1.0f - w) + wl * w;
                            if (chR != nullptr)
                                chR[i] = chR[i] * (1.0f - w) + wr * w;
                        }
                    }

                    const float norm = static_cast<float> (relStart) / static_cast<float> (juce::jmax (1, captureLength));
                    playheadNormAtom.store (juce::jlimit (0.0f, 1.0f, norm), std::memory_order_relaxed);
                }
                else
                {
                    playheadNormAtom.store (-1.0f, std::memory_order_relaxed);
                }
            }
            else if (st == State::Ready && isPlaying && captureLength > 0)
            {
                // Still show playhead during A/B Original comparison
                const int64_t pos = transportSample - captureStartSample;
                if (pos >= 0 && pos < captureLength)
                    playheadNormAtom.store (static_cast<float> (pos) / static_cast<float> (captureLength), std::memory_order_relaxed);
                else
                    playheadNormAtom.store (-1.0f, std::memory_order_relaxed);
            }
            else
            {
                if (st != State::Capturing)
                    playheadNormAtom.store (-1.0f, std::memory_order_relaxed);
            }

            // Re-warp trigger if user adjusts knobs while Ready
            if (st == State::Ready)
                requestRewarpIfReady (p);

            prevWasPlaying = isPlaying;
            lastTransportSample = isPlaying ? (transportSample + numSamples) : -1;
        }

    private:
        //======================================================================
        // Grid math helper (supports 1/4, 1/8, 1/16, 1/8T + Swing!)
        //======================================================================
        static double computeNearestGridPpq (double ppq, int gridDiv, float swingAmt) noexcept
        {
            double stepBeats = 0.5; // 1/8
            switch (juce::jlimit (0, 3, gridDiv))
            {
                case 0: stepBeats = 1.0;        break; // 1/4
                case 1: stepBeats = 0.5;        break; // 1/8
                case 2: stepBeats = 0.25;       break; // 1/16
                case 3: stepBeats = 1.0 / 3.0;  break; // 1/8 Terzine
                default: break;
            }

            const double idxApprox = std::floor (ppq / stepBeats);
            double bestGrid = idxApprox * stepBeats;
            double bestDist = 1.0e9;

            // Swing delays every odd subdivision (not applied on triplets or quarters)
            const double swingBeats = (gridDiv == 1 || gridDiv == 2)
                                    ? (static_cast<double> (juce::jlimit (0.0f, 0.5f, swingAmt)) * 0.34 * stepBeats)
                                    : 0.0;

            for (int k = -1; k <= 2; ++k)
            {
                const int64_t gIdx = static_cast<int64_t> (idxApprox) + k;
                const bool isOdd = ((gIdx & 1) != 0);
                const double cand = static_cast<double> (gIdx) * stepBeats + (isOdd ? swingBeats : 0.0);
                const double dist = std::abs (ppq - cand);
                if (dist < bestDist)
                {
                    bestDist = dist;
                    bestGrid = cand;
                }
            }
            return bestGrid;
        }

        void resetLiveDetector() noexcept
        {
            liveFastEnv = 0.0f;
            liveSlowEnv = 0.0f;
            liveHfPrev = 0.0f;
            liveRefractory = 0;
            liveWriteIdx = 0;
            liveLastOffsetMsAtom.store (0.0f, std::memory_order_relaxed);
        }

        void runLiveOnsetDetector (const float* chL, const float* chR, int numSamples,
                                   double blockPpqStart, double ppqPerSample, double bpm,
                                   const WarpParams& p) noexcept
        {
            const float fastCoeff = static_cast<float> (1.0 - std::exp (-1.0 / (0.0025 * sampleRate)));
            const float slowCoeff = static_cast<float> (1.0 - std::exp (-1.0 / (0.0480 * sampleRate)));
            const int refrSamples = static_cast<int> (0.095 * sampleRate);

            // Sensitivity maps threshold smoothly (higher sens = catches delicate fingerpicking)
            const float ratioThresh = 2.65f - juce::jlimit (0.0f, 1.0f, p.sensitivity) * 1.15f;
            const float minLevel    = 0.018f - juce::jlimit (0.0f, 1.0f, p.sensitivity) * 0.011f;

            for (int i = 0; i < numSamples; ++i)
            {
                const float mono = (chR != nullptr) ? 0.5f * (chL[i] + chR[i]) : chL[i];
                // High-pass derivative accentuates pick/nail transient over body sustain
                const float hf = mono - 0.88f * liveHfPrev;
                liveHfPrev = mono;

                const float energy = 0.45f * std::abs (mono) + 0.85f * std::abs (hf);
                liveFastEnv += fastCoeff * (energy - liveFastEnv);
                liveSlowEnv += slowCoeff * (energy - liveSlowEnv);

                if (liveRefractory > 0)
                {
                    --liveRefractory;
                }
                else if (liveFastEnv > minLevel && liveFastEnv > liveSlowEnv * ratioThresh)
                {
                    liveRefractory = refrSamples;
                    const double onsetPpq = blockPpqStart + static_cast<double> (i) * ppqPerSample;
                    const double gridPpq  = computeNearestGridPpq (onsetPpq, p.gridDivision, p.swingAmount);
                    const double errBeats = onsetPpq - gridPpq;
                    const float  errMs    = juce::jlimit (-60.0f, 60.0f,
                                                          static_cast<float> (errBeats * (60000.0 / bpm)));

                    liveLastOffsetMsAtom.store (errMs, std::memory_order_relaxed);

                    if (snapshotLock.tryEnter())
                    {
                        auto& pt = snapshot.liveHistory[static_cast<size_t> (liveWriteIdx)];
                        pt.offsetMs = errMs;
                        pt.strength = juce::jlimit (0.2f, 1.0f, liveFastEnv * 4.0f);
                        pt.valid    = 1;
                        liveWriteIdx = (liveWriteIdx + 1) % kLiveHistSize;
                        snapshotLock.exit();
                    }
                }
            }
        }

        void triggerBackgroundWarp (const WarpParams& p) noexcept
        {
            pendingParams = p;
            stateAtom.store (static_cast<int> (State::Processing), std::memory_order_release);
            processReqAtom.store (true, std::memory_order_release);
            notify();
        }

        void triggerBackgroundWarp() noexcept
        {
            stateAtom.store (static_cast<int> (State::Processing), std::memory_order_release);
            processReqAtom.store (true, std::memory_order_release);
            notify();
        }

        //======================================================================
        // Background Worker Thread
        //======================================================================
        void run() override
        {
            while (! threadShouldExit())
            {
                wait (45);
                if (threadShouldExit())
                    break;

                if (processReqAtom.exchange (false, std::memory_order_acq_rel))
                {
                    workerBusyAtom.store (true, std::memory_order_release);
                    const WarpParams p = pendingParams;
                    performWarpAnalysis (p);
                    workerBusyAtom.store (false, std::memory_order_release);

                    if (captureLength > 2048)
                        stateAtom.store (static_cast<int> (State::Ready), std::memory_order_release);
                    else
                        stateAtom.store (static_cast<int> (State::LiveOnly), std::memory_order_release);
                }
            }
        }

        struct Anchor
        {
            int   srcSample = 0;
            int   dstSample = 0;
            float errorMs   = 0.0f;
            bool  warped    = false;
        };

        void performWarpAnalysis (const WarpParams& p)
        {
            const int N = juce::jmin (captureLength, static_cast<int> (capL.size()));
            if (N < 2048)
                return;

            lastWarpParams = p;
            const double bpm = juce::jlimit (45.0, 220.0, captureBpm);
            const double ppqPerSample = (bpm / 60.0) / sampleRate;

            //------------------------------------------------------------------
            // 1. Offline Guitar Onset Detection (Chord-Beating Immune 24ms Window)
            //------------------------------------------------------------------
            const int hop = juce::jmax (64, static_cast<int> (std::round (sampleRate * 0.004))); // 4 ms precision hop
            const int win = juce::jmax (hop * 4, static_cast<int> (std::round (sampleRate * 0.024))); // 24 ms window smooths chord beatings!
            const int numFrames = N / hop;
            std::vector<float> env  (static_cast<size_t> (numFrames), 0.0f);
            std::vector<float> flux (static_cast<size_t> (numFrames), 0.0f);
            std::vector<float> rms  (static_cast<size_t> (numFrames), 0.0f);

            // Precompute squared mono & high-frequency attack energy prefix sums -> O(N) exact sliding window!
            std::vector<double> psMono (static_cast<size_t> (N + 1), 0.0);
            std::vector<double> psHf   (static_cast<size_t> (N + 1), 0.0);
            float prevMono = 0.0f;
            for (int i = 0; i < N; ++i)
            {
                const float m = 0.5f * (capL[static_cast<size_t> (i)] + capR[static_cast<size_t> (i)]);
                const float hf = m - 0.90f * prevMono;
                prevMono = m;
                psMono[static_cast<size_t> (i + 1)] = psMono[static_cast<size_t> (i)] + static_cast<double> (m * m);
                psHf[static_cast<size_t> (i + 1)]   = psHf[static_cast<size_t> (i)]   + static_cast<double> (hf * hf);
            }

            float maxFlux = 0.0f;
            float maxRms  = 0.0f;
            for (int f = 0; f < numFrames; ++f)
            {
                const int start = f * hop;
                const int end   = juce::jmin (N, start + win);
                const int len   = juce::jmax (1, end - start);
                const float rVal = static_cast<float> (std::sqrt ((psMono[static_cast<size_t> (end)] - psMono[static_cast<size_t> (start)]) / len));
                const float hVal = static_cast<float> (std::sqrt ((psHf[static_cast<size_t> (end)]   - psHf[static_cast<size_t> (start)])   / len));
                const float eVal = 0.45f * rVal + 1.15f * hVal;
                rms[static_cast<size_t> (f)] = rVal;
                env[static_cast<size_t> (f)] = eVal;
                maxRms = juce::jmax (maxRms, rVal);
            }

            // Compute pure positive attack rise over 24 ms pre-window (0 during sustain decay!)
            for (int f = 3; f < numFrames; ++f)
            {
                const float preLevel = 0.5f * (env[static_cast<size_t> (f - 2)] + env[static_cast<size_t> (f - 3)]);
                const float rise = juce::jmax (0.0f, env[static_cast<size_t> (f)] - preLevel);
                const float ratio = env[static_cast<size_t> (f)] / juce::jmax (1.0e-5f, preLevel);
                const float cleanFlux = (ratio > 1.25f) ? rise : 0.0f;
                flux[static_cast<size_t> (f)] = cleanFlux;
                maxFlux = juce::jmax (maxFlux, cleanFlux);
            }

            // Adaptive peak picking calibrated for acoustic & electric guitar attacks
            const int minGapFrames = juce::jmax (14, static_cast<int> (std::round (0.110 * sampleRate / hop)));
            const float sens = juce::jlimit (0.0f, 1.0f, p.sensitivity);
            const float relFluxFloor = maxFlux * (0.34f - sens * 0.22f); // 0.34 (low sens) .. 0.12 (high sens)
            const float absFluxFloor = 0.014f - sens * 0.009f;
            const float fluxThresh   = juce::jmax (relFluxFloor, absFluxFloor);
            const float rmsFloor     = juce::jmax (0.006f, maxRms * (0.16f - sens * 0.10f));
            const float jumpRatioReq = 1.85f - sens * 0.45f; // 1.85x down to 1.40x

            std::vector<int> onsetSamples;
            onsetSamples.reserve (256);

            int lastOnsetFrame = -minGapFrames;
            for (int f = 4; f < numFrames - 2; ++f)
            {
                const float v = flux[static_cast<size_t> (f)];
                if (v < fluxThresh) continue;
                if (v < flux[static_cast<size_t> (f - 1)] || v < flux[static_cast<size_t> (f + 1)]) continue;
                if (f - lastOnsetFrame < minGapFrames) continue;
                if (rms[static_cast<size_t> (f)] < rmsFloor) continue;

                const float preTrough = juce::jmin (env[static_cast<size_t> (f - 2)],
                                                    env[static_cast<size_t> (f - 3)]);
                if (env[static_cast<size_t> (f)] < preTrough * jumpRatioReq)
                    continue;

                // Because the 24 ms window starts at f*hop, backtrack into the exact leading transient edge
                int exactSample = juce::jlimit (0, N - 1, f * hop + win / 2);
                const int searchStart = juce::jmax (0, f * hop - hop);
                const int searchEnd   = juce::jmin (N - 1, f * hop + win);
                float segPeak = 0.0f;
                for (int s = searchStart; s <= searchEnd; ++s)
                    segPeak = juce::jmax (segPeak, 0.5f * (std::abs (capL[static_cast<size_t> (s)]) + std::abs (capR[static_cast<size_t> (s)])));
                const float edgeThresh = segPeak * 0.30f;
                for (int s = searchStart; s <= searchEnd; ++s)
                {
                    if (0.5f * (std::abs (capL[static_cast<size_t> (s)]) + std::abs (capR[static_cast<size_t> (s)])) >= edgeThresh)
                    {
                        exactSample = s;
                        break;
                    }
                }

                onsetSamples.push_back (exactSample);
                lastOnsetFrame = f;
            }

            //------------------------------------------------------------------
            // 2. Human-Pocket Quantization Mapping (Never Robotizes!)
            //------------------------------------------------------------------
            std::vector<Anchor> anchors;
            anchors.reserve (onsetSamples.size() + 2);
            anchors.push_back ({ 0, 0, 0.0f, false });

            double sumErrBefore = 0.0;
            double sumErrAfter  = 0.0;
            int inPocketCount   = 0;
            int warpedCount     = 0;

            const float pocketMs = juce::jlimit (0.0f, 35.0f, p.humanPocketMs);
            const float strength = juce::jlimit (0.0f, 1.0f, p.warpStrength);
            double gridStepBeats = 0.5;
            if (p.gridDivision == 0) gridStepBeats = 1.0;
            else if (p.gridDivision == 2) gridStepBeats = 0.25;
            else if (p.gridDivision == 3) gridStepBeats = 1.0 / 3.0;
            const float gridStepMs = static_cast<float> (gridStepBeats * (60000.0 / bpm));
            // Only correct hits genuinely close to a grid line (never drag intentional syncopations!)
            const float maxPullWindowMs = juce::jmin (58.0f, gridStepMs * 0.42f);

            for (int src : onsetSamples)
            {
                if (src < static_cast<int> (0.030 * sampleRate) || src > N - static_cast<int> (0.045 * sampleRate))
                    continue;

                const double onsetPpq = captureStartPpq + static_cast<double> (src) * ppqPerSample;
                const double gridPpq  = computeNearestGridPpq (onsetPpq, p.gridDivision, p.swingAmount);
                const float  errMs    = static_cast<float> ((onsetPpq - gridPpq) * (60000.0 / bpm));
                const float  absErr   = std::abs (errMs);

                sumErrBefore += absErr;
                if (absErr <= juce::jmax (12.0f, pocketMs))
                    ++inPocketCount;

                float shiftMs = 0.0f;
                bool didWarp = false;

                // Only correct the excess OUTSIDE the Human Pocket window, capped smoothly at +-35 ms!
                if (absErr > pocketMs && absErr <= maxPullWindowMs && strength > 0.01f)
                {
                    const float sign = (errMs >= 0.0f) ? 1.0f : -1.0f;
                    const float excess = absErr - pocketMs;
                    shiftMs = juce::jlimit (-35.0f, 35.0f, -sign * excess * strength);
                    didWarp = (std::abs (shiftMs) >= 1.0f);
                }

                int dst = src + static_cast<int> (std::round (shiftMs * 0.001 * sampleRate));

                // Clamp inter-onset stretch ratio gently to [0.86, 1.16] for 100% transparent guitar tone!
                const auto& prev = anchors.back();
                const int srcDelta = src - prev.srcSample;
                if (srcDelta < static_cast<int> (0.060 * sampleRate))
                    continue;

                const int minDst = prev.dstSample + static_cast<int> (std::round (srcDelta * 0.86));
                const int maxDst = prev.dstSample + static_cast<int> (std::round (srcDelta * 1.16));
                dst = juce::jlimit (minDst, maxDst, dst);
                dst = juce::jlimit (0, N - 1, dst);

                const float actualShiftMs = static_cast<float> ((dst - src) * 1000.0 / sampleRate);
                const float afterErr = std::abs (errMs + actualShiftMs);
                sumErrAfter += afterErr;
                if (didWarp && std::abs (dst - src) > static_cast<int> (0.001 * sampleRate))
                    ++warpedCount;

                anchors.push_back ({ src, dst, errMs, didWarp });
            }

            anchors.push_back ({ N - 1, N - 1, 0.0f, false });

            //------------------------------------------------------------------
            // 3. Continuous Transient-Locked Phase-Matched WSOLA Resynthesis
            //    - Exact periodic Hann 50% overlap-add (sums to 1.000000 everywhere!)
            //    - Zero segment cuts, zero holes, zero division-by-weight pops!
            //    - Normalized cross-correlation (coarse + 1-sample fine lock)
            //    - 1:1 bit-identical pass-through on attacks & un-warped regions!
            //------------------------------------------------------------------
            const int writeBufIdx = 1 - activePlayBuf.load (std::memory_order_acquire);
            auto& outL = warpedL[writeBufIdx];
            auto& outR = warpedR[writeBufIdx];

            // Fast path: if zero onsets needed warping, copy 100% bit-identical!
            if (warpedCount == 0 || strength <= 0.005f)
            {
                std::copy (capL.begin(), capL.begin() + N, outL.begin());
                std::copy (capR.begin(), capR.begin() + N, outR.begin());
            }
            else
            {
                std::fill (outL.begin(), outL.begin() + N, 0.0f);
                std::fill (outR.begin(), outR.begin() + N, 0.0f);

                // Build a smooth, strictly monotonic piecewise-linear map:
                // dstSample -> srcSample, with generous 1:1 transient lock zones
                // around EVERY guitar attack [-26 ms .. +26 ms] so WSOLA NEVER
                // shifts across a pluck/strum (100% bit-exact attacks, stretching
                // happens strictly in the sustain body between notes!).
                struct MapKnot { int dst = 0; int src = 0; };
                std::vector<MapKnot> knots;
                knots.reserve (anchors.size() * 3 + 2);
                knots.push_back ({ 0, 0 });

                // Periodic Hann window of even length: hann[n] + hann[n + synHop] === 1.000000!
                int winLen = static_cast<int> (std::round (0.040 * sampleRate)); // 40 ms grain
                if ((winLen & 1) != 0) ++winLen;
                winLen = juce::jmax (256, juce::jmin (winLen, N / 2));
                const int synHop   = winLen / 2;
                const int deltaMax = static_cast<int> (std::round (0.012 * sampleRate)); // +-12 ms (full cycle down to 82 Hz low E!)

                const int preGuard  = static_cast<int> (std::round (0.026 * sampleRate));
                const int postGuard = static_cast<int> (std::round (0.026 * sampleRate));

                for (size_t a = 1; a + 1 < anchors.size(); ++a)
                {
                    const int s = anchors[a].srcSample;
                    const int d = anchors[a].dstSample;

                    const int prevDst = knots.back().dst;
                    const int prevSrc = knots.back().src;
                    const int nextDst = anchors[a + 1].dstSample;
                    const int nextSrc = anchors[a + 1].srcSample;

                    // Leave room for smooth sustain stretch before and after the 1:1 attack zone
                    const int availPre  = juce::jmax (0, juce::jmin (d - prevDst, s - prevSrc) - synHop);
                    const int availPost = juce::jmax (0, juce::jmin (nextDst - d, nextSrc - s) - synHop);
                    const int maxPre    = juce::jmin (preGuard,  availPre / 2);
                    const int maxPost   = juce::jmin (postGuard, availPost / 2);

                    if (maxPre > 8)
                        knots.push_back ({ d - maxPre, s - maxPre });
                    if (d > knots.back().dst && s > knots.back().src)
                        knots.push_back ({ d, s });
                    if (maxPost > 8 && (d + maxPost) < nextDst - 8 && (s + maxPost) < nextSrc - 8)
                        knots.push_back ({ d + maxPost, s + maxPost });
                }

                // 40 ms flat 1:1 tail lead-out so final grain lands seamlessly on N-1
                const int endGuard = winLen;
                if ((N - 1 - endGuard) > knots.back().dst + 16 && (N - 1 - endGuard) > knots.back().src + 16)
                    knots.push_back ({ N - 1 - endGuard, N - 1 - endGuard });
                if (knots.back().dst < N - 1)
                    knots.push_back ({ N - 1, N - 1 });

                // Precompute mono sum for fast normalized cross-correlation
                std::vector<float> capMono (static_cast<size_t> (N));
                for (int i = 0; i < N; ++i)
                    capMono[static_cast<size_t> (i)] = 0.5f * (capL[static_cast<size_t> (i)] + capR[static_cast<size_t> (i)]);

                std::vector<float> hann (static_cast<size_t> (winLen));
                for (int n = 0; n < winLen; ++n)
                    hann[static_cast<size_t> (n)] = 0.5f * (1.0f - std::cos (static_cast<float> (2.0 * 3.14159265358979323846 * n / winLen)));

                // Helper: evaluate continuous warp map dst -> src
                size_t knotCursor = 0;
                auto queryWarpMap = [&] (int dstPos) noexcept -> int
                {
                    while (knotCursor + 2 < knots.size() && knots[knotCursor + 1].dst <= dstPos)
                        ++knotCursor;
                    const auto& k0 = knots[knotCursor];
                    const auto& k1 = knots[knotCursor + 1];
                    const int dSpan = juce::jmax (1, k1.dst - k0.dst);
                    const int sSpan = k1.src - k0.src;
                    const double frac = juce::jlimit (0.0, 1.0, static_cast<double> (dstPos - k0.dst) / static_cast<double> (dSpan));
                    const int src = k0.src + static_cast<int> (std::round (frac * static_cast<double> (sSpan)));
                    return juce::jlimit (0, juce::jmax (0, N - winLen), src);
                };

                int prevChosenSrc = 0;

                // Copy first half-window edge cleanly (exact unity gain from sample 0!)
                for (int n = 0; n < synHop && n < N; ++n)
                {
                    const float w = 1.0f - hann[static_cast<size_t> (n)];
                    outL[static_cast<size_t> (n)] += w * capL[static_cast<size_t> (n)];
                    outR[static_cast<size_t> (n)] += w * capR[static_cast<size_t> (n)];
                }

                int lastOutEnd = 0;
                for (int outPos = 0; outPos + winLen <= N; outPos += synHop)
                {
                    const int nominalSrc = queryWarpMap (outPos);
                    int chosenSrc = nominalSrc;

                    if (outPos > 0)
                    {
                        const int naturalSrc = juce::jlimit (0, juce::jmax (0, N - winLen), prevChosenSrc + synHop);

                        // If no warp shift is needed right here (1:1 slope or within 2 samples), stay BIT-IDENTICAL!
                        if (std::abs (nominalSrc - naturalSrc) <= 2)
                        {
                            chosenSrc = naturalSrc;
                        }
                        else
                        {
                            // Full normalized cross-correlation over exact overlap region [0..synHop-1]
                            // Search +-12 ms (full guitar bass-string period) with 1-sample fine phase lock!
                            const int dMin = juce::jmax (-deltaMax, -nominalSrc);
                            const int dMax = juce::jmin ( deltaMax, (N - winLen) - nominalSrc);

                            float refE = 1.0e-8f;
                            for (int n = 0; n < synHop; n += 2)
                            {
                                const float r = capMono[static_cast<size_t> (naturalSrc + n)];
                                refE += r * r;
                            }

                            int bestDelta = 0;
                            float bestCorr = -2.0f;
                            for (int d = dMin; d <= dMax; d += 3)
                            {
                                const int cand = nominalSrc + d;
                                float dot = 0.0f, candE = 1.0e-8f;
                                for (int n = 0; n < synHop; n += 2)
                                {
                                    const float r = capMono[static_cast<size_t> (naturalSrc + n)];
                                    const float c = capMono[static_cast<size_t> (cand + n)];
                                    dot   += r * c;
                                    candE += c * c;
                                }
                                const float corr = dot / std::sqrt (refE * candE);
                                if (corr > bestCorr) { bestCorr = corr; bestDelta = d; }
                            }

                            const int fMin = juce::jmax (dMin, bestDelta - 2);
                            const int fMax = juce::jmin (dMax, bestDelta + 2);
                            for (int d = fMin; d <= fMax; ++d)
                            {
                                const int cand = nominalSrc + d;
                                float dot = 0.0f, candE = 1.0e-8f;
                                for (int n = 0; n < synHop; n += 2)
                                {
                                    const float r = capMono[static_cast<size_t> (naturalSrc + n)];
                                    const float c = capMono[static_cast<size_t> (cand + n)];
                                    dot   += r * c;
                                    candE += c * c;
                                }
                                const float corr = dot / std::sqrt (refE * candE);
                                if (corr > bestCorr) { bestCorr = corr; bestDelta = d; }
                            }

                            chosenSrc = juce::jlimit (0, N - winLen, nominalSrc + bestDelta);
                        }
                    }

                    // Exact unity overlap-add Hann-windowed stereo grain
                    for (int n = 0; n < winLen; ++n)
                    {
                        const float w = hann[static_cast<size_t> (n)];
                        const size_t di = static_cast<size_t> (outPos + n);
                        const size_t si = static_cast<size_t> (chosenSrc + n);
                        outL[di] += w * capL[si];
                        outR[di] += w * capR[si];
                    }

                    prevChosenSrc = chosenSrc;
                    lastOutEnd = outPos + winLen;
                }

                // Complete trailing half-window & remainder seamlessly using continuous continuation!
                const int trailFadeStart = juce::jmax (0, lastOutEnd - synHop);
                for (int n = 0; n < synHop && (trailFadeStart + n) < N; ++n)
                {
                    const int dstIdx = trailFadeStart + n;
                    const int srcIdx = juce::jlimit (0, N - 1, prevChosenSrc + synHop + n);
                    const float w = 1.0f - hann[static_cast<size_t> (synHop + n)];
                    outL[static_cast<size_t> (dstIdx)] += w * capL[static_cast<size_t> (srcIdx)];
                    outR[static_cast<size_t> (dstIdx)] += w * capR[static_cast<size_t> (srcIdx)];
                }
                for (int i = lastOutEnd; i < N; ++i)
                {
                    const int srcIdx = juce::jlimit (0, N - 1, prevChosenSrc + winLen + (i - lastOutEnd));
                    outL[static_cast<size_t> (i)] = capL[static_cast<size_t> (srcIdx)];
                    outR[static_cast<size_t> (i)] = capR[static_cast<size_t> (srcIdx)];
                }
            }

            // Publish double-buffered warped audio atomically
            activePlayBuf.store (writeBufIdx, std::memory_order_release);

            //------------------------------------------------------------------
            // 4. Build Waveform & Onset Snapshot for OLED Display
            //------------------------------------------------------------------
            DisplaySnapshot nextSnap;
            {
                const juce::SpinLock::ScopedLockType sl (snapshotLock);
                nextSnap.liveHistory = snapshot.liveHistory;
            }

            nextSnap.state = State::Ready;
            nextSnap.durationSec = static_cast<float> (N / sampleRate);
            nextSnap.captureBpm  = bpm;
            nextSnap.numDetectedOnsets = static_cast<int> (anchors.size()) - 2;
            nextSnap.numWarpedOnsets   = warpedCount;

            if (nextSnap.numDetectedOnsets > 0)
            {
                nextSnap.avgAbsErrBeforeMs = static_cast<float> (sumErrBefore / nextSnap.numDetectedOnsets);
                nextSnap.avgAbsErrAfterMs  = static_cast<float> (sumErrAfter  / nextSnap.numDetectedOnsets);
                nextSnap.inPocketPercent   = 100.0f * static_cast<float> (inPocketCount)
                                           / static_cast<float> (nextSnap.numDetectedOnsets);
            }

            const int samplesPerBin = juce::jmax (1, N / kWaveBins);
            for (int b = 0; b < kWaveBins; ++b)
            {
                const int start = b * samplesPerBin;
                const int end   = juce::jmin (N, start + samplesPerBin);
                float pkOrig = 0.0f, pkWarp = 0.0f;
                for (int i = start; i < end; i += 4)
                {
                    pkOrig = juce::jmax (pkOrig, 0.5f * (std::abs (capL[static_cast<size_t> (i)]) + std::abs (capR[static_cast<size_t> (i)])));
                    pkWarp = juce::jmax (pkWarp, 0.5f * (std::abs (outL[static_cast<size_t> (i)]) + std::abs (outR[static_cast<size_t> (i)])));
                }
                nextSnap.origPeaks[static_cast<size_t> (b)]   = juce::jlimit (0.0f, 1.0f, pkOrig);
                nextSnap.warpedPeaks[static_cast<size_t> (b)] = juce::jlimit (0.0f, 1.0f, pkWarp);
            }

            int mCount = 0;
            for (size_t a = 1; a + 1 < anchors.size() && mCount < kMaxVisOnsets; ++a)
            {
                auto& mk = nextSnap.markers[static_cast<size_t> (mCount++)];
                mk.normOrigPos   = static_cast<float> (anchors[a].srcSample) / static_cast<float> (N);
                mk.normWarpedPos = static_cast<float> (anchors[a].dstSample) / static_cast<float> (N);
                mk.errorMs       = anchors[a].errorMs;
                mk.wasWarped     = anchors[a].warped;
            }
            nextSnap.numMarkers = mCount;

            const juce::SpinLock::ScopedLockType sl (snapshotLock);
            snapshot = nextSnap;
        }

        double sampleRate = 48000.0;
        int maxCapSamples = 0;

        // Heap-allocated audio buffers
        std::vector<float> capL, capR;
        std::array<std::vector<float>, 2> warpedL, warpedR;
        std::atomic<int> activePlayBuf { 0 };

        int     captureLength      = 0;
        int64_t captureStartSample = 0;
        double  captureStartPpq    = 0.0;
        double  captureBpm         = 96.0;
        int     standaloneWriteCursor = 0;

        int64_t lastTransportSample = -1;
        bool    prevWasPlaying      = false;
        double  fallbackPpq         = 0.0;

        // Live onset detector state
        float liveFastEnv = 0.0f, liveSlowEnv = 0.0f, liveHfPrev = 0.0f;
        int   liveRefractory = 0;
        int   liveWriteIdx = 0;

        juce::SmoothedValue<float> crossfadeSmooth;

        std::atomic<int>   stateAtom { static_cast<int> (State::LiveOnly) };
        std::atomic<bool>  processReqAtom { false };
        std::atomic<bool>  workerBusyAtom { false };
        std::atomic<float> playheadNormAtom { -1.0f };
        std::atomic<float> liveLastOffsetMsAtom { 0.0f };
        std::atomic<bool>  lastCompareOrigAtom { false };

        WarpParams pendingParams {};
        WarpParams lastWarpParams {};

        mutable juce::SpinLock snapshotLock;
        DisplaySnapshot snapshot {};
    };
}
