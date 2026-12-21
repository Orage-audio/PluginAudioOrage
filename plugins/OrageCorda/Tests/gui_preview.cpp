#include <iostream>
#include <cmath>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

namespace
{
    // Mock DAW PlayHead so we can verify real DAW-synced capture & warping
    class MockPlayHead : public juce::AudioPlayHead
    {
    public:
        bool    playing = true;
        int64_t timeSamples = 0;
        double  ppq = 0.0;
        double  bpm = 100.0;

        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setIsPlaying (playing);
            info.setTimeInSamples (timeSamples);
            info.setPpqPosition (ppq);
            info.setBpm (bpm);
            return info;
        }
    };

    // Synthesize a realistic plucked guitar chord phrase with intentional human timing offsets
    float synthGuitarPhrase (double tSec, const double* hitTimes, int numHits) noexcept
    {
        float out = 0.0f;
        // Warm Em9 / acoustic voicing harmonics
        static constexpr double kFreqs[4] = { 164.81, 246.94, 293.66, 369.99 };
        for (int h = 0; h < numHits; ++h)
        {
            const double dt = tSec - hitTimes[h];
            if (dt >= 0.0 && dt < 0.65)
            {
                const double env = (1.0 - std::exp (-dt / 0.0025)) * std::exp (-dt / 0.22);
                const double pick = std::exp (-dt / 0.008) * std::sin (2.0 * 3.14159265358979 * 2400.0 * dt) * 0.22;
                double body = 0.0;
                for (int s = 0; s < 4; ++s)
                {
                    body += 0.25 * std::sin (2.0 * 3.14159265358979 * kFreqs[s] * dt)
                          + 0.10 * std::sin (2.0 * 3.14159265358979 * (kFreqs[s] * 2.0) * dt);
                }
                out += static_cast<float> (env * (body + pick) * 0.42);
            }
        }
        return out;
    }
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI guiInit;

    const double sr = 48000.0;
    const int blkSize = 512;

    //==========================================================================
    // TEST 1: All 8 Presets (Acoustic & Electric) Stability + Reverb/Delay Tails
    //==========================================================================
    {
        OrageCordaAudioProcessor proc;
        proc.prepareToPlay (sr, blkSize);

        juce::AudioBuffer<float> buf (2, blkSize);
        juce::MidiBuffer midi;
        bool allFinite = true;
        float maxAcousticTail = 0.0f;
        float maxElectricTail = 0.0f;

        for (int preset = 0; preset < proc.getNumPrograms(); ++preset)
        {
            proc.loadPreset (preset);
            for (int b = 0; b < 24; ++b)
            {
                buf.clear();
                if (b < 4)
                {
                    for (int i = 0; i < blkSize; ++i)
                    {
                        const double t = static_cast<double> (b * blkSize + i) / sr;
                        const double hit[1] = { 0.005 };
                        const float s = synthGuitarPhrase (t, hit, 1);
                        buf.setSample (0, i, s);
                        buf.setSample (1, i, s * 0.96f);
                    }
                }
                proc.processBlock (buf, midi);
                for (int ch = 0; ch < 2; ++ch)
                {
                    for (int i = 0; i < blkSize; ++i)
                    {
                        const float v = buf.getSample (ch, i);
                        if (! std::isfinite (v) || std::abs (v) > 4.0f)
                            allFinite = false;
                        if (b >= 12)
                        {
                            if (preset == 0) maxAcousticTail = juce::jmax (maxAcousticTail, std::abs (v));
                            if (preset == 4) maxElectricTail = juce::jmax (maxElectricTail, std::abs (v));
                        }
                    }
                }
            }
        }

        std::cout << "PRESETS & DSP CHECK -> Finite: " << (allFinite ? "YES" : "NO")
                  << " | Acoustic Tail: " << maxAcousticTail
                  << " | Electric Spring/Delay Tail: " << maxElectricTail << std::endl;

        if (! allFinite || maxAcousticTail < 0.002f || maxElectricTail < 0.002f)
        {
            std::cerr << "ERROR: DSP stability or tail verification failed!" << std::endl;
            return 1;
        }
    }

    //==========================================================================
    // TEST 2: Timing Analyzer + Human Warp + GZIP Project Persistence Round-Trip
    //==========================================================================
    OrageCordaAudioProcessor proc;
    MockPlayHead playHead;
    playHead.bpm = 100.0; // 1 beat = 0.600 s, 1/8 = 0.300 s
    proc.setPlayHead (&playHead);
    proc.prepareToPlay (sr, blkSize);
    proc.loadPreset (0); // Acustica Intima

    // Intentional human errors: some inside pocket (+6 ms), some noticeably off (+32 ms, -28 ms)
    const double hitTimes[8] = {
        0.306, // +6 ms  (inside 10 ms Human Pocket -> stays untouched!)
        0.632, // +32 ms (late -> gently pulled closer!)
        0.872, // -28 ms (early -> gently pushed closer!)
        1.204, // +4 ms  (inside pocket!)
        1.535, // +35 ms (late!)
        1.770, // -30 ms (early!)
        2.108, // +8 ms  (inside pocket!)
        2.426  // +26 ms (slightly late!)
    };

    proc.toggleWarpCapture(); // Arm capture

    juce::AudioBuffer<float> buf (2, blkSize);
    juce::MidiBuffer midi;
    const int totalBlocks = static_cast<int> ((2.85 * sr) / blkSize);

    for (int b = 0; b < totalBlocks; ++b)
    {
        playHead.playing = true;
        playHead.timeSamples = static_cast<int64_t> (b) * blkSize;
        playHead.ppq = (static_cast<double> (playHead.timeSamples) / sr) * (playHead.bpm / 60.0);

        for (int i = 0; i < blkSize; ++i)
        {
            const double tSec = static_cast<double> (playHead.timeSamples + i) / sr;
            const float s = synthGuitarPhrase (tSec, hitTimes, 8);
            buf.setSample (0, i, s);
            buf.setSample (1, i, s * 0.94f);
        }
        proc.processBlock (buf, midi);
    }

    // Trigger background warp synchronously for deterministic test verification
    proc.getWarpEngine().processCapturedSyncForTest (proc.buildWarpParamsSnapshot());
    const auto snapBefore = proc.getWarpEngine().getDisplaySnapshot();

    std::cout << "HUMAN WARP CHECK -> Detected Onsets: " << snapBefore.numDetectedOnsets
              << " | Warped: " << snapBefore.numWarpedOnsets
              << " | AvgErr Before: " << snapBefore.avgAbsErrBeforeMs << " ms"
              << " | AvgErr After: "  << snapBefore.avgAbsErrAfterMs << " ms" << std::endl;

    if (snapBefore.numDetectedOnsets < 5 || snapBefore.avgAbsErrAfterMs >= snapBefore.avgAbsErrBeforeMs)
    {
        std::cerr << "ERROR: Human Warp did not improve off-grid timing as expected!" << std::endl;
        return 2;
    }

    //==========================================================================
    // TEST 2B: Strict Audio Continuity, Zero-Click & RMS Parity Audit on Warped Playback!
    //==========================================================================
    {
        // Bypass EQ/Comp/Delay/Reverb so we audit PURE warped guitar waveform directly!
        if (auto* p = proc.apvts.getParameter ("MOD_EQ"))     p->setValueNotifyingHost (0.0f);
        if (auto* p = proc.apvts.getParameter ("MOD_COMP"))   p->setValueNotifyingHost (0.0f);
        if (auto* p = proc.apvts.getParameter ("MOD_DELAY"))  p->setValueNotifyingHost (0.0f);
        if (auto* p = proc.apvts.getParameter ("MOD_REVERB")) p->setValueNotifyingHost (0.0f);

        float origMaxDeriv = 0.0f, warpMaxDeriv = 0.0f;
        double origEnergy = 0.0, warpEnergy = 0.0;
        float prevOrig = 0.0f, prevWarp = 0.0f;
        int clickSpikes = 0;

        for (int b = 0; b < totalBlocks; ++b)
        {
            playHead.playing = true;
            playHead.timeSamples = static_cast<int64_t> (b) * blkSize;
            playHead.ppq = (static_cast<double> (playHead.timeSamples) / sr) * (playHead.bpm / 60.0);

            std::vector<float> origBlk (static_cast<size_t> (blkSize));
            for (int i = 0; i < blkSize; ++i)
            {
                const double tSec = static_cast<double> (playHead.timeSamples + i) / sr;
                const float s = synthGuitarPhrase (tSec, hitTimes, 8);
                origBlk[static_cast<size_t> (i)] = s;
                buf.setSample (0, i, s);
                buf.setSample (1, i, s * 0.94f);
            }
            proc.processBlock (buf, midi);

            for (int i = 0; i < blkSize; ++i)
            {
                const float o = origBlk[static_cast<size_t> (i)];
                const float w = buf.getSample (0, i);
                origEnergy += static_cast<double> (o * o);
                warpEnergy += static_cast<double> (w * w);

                const float dO = std::abs (o - prevOrig);
                const float dW = std::abs (w - prevWarp);
                origMaxDeriv = juce::jmax (origMaxDeriv, dO);
                warpMaxDeriv = juce::jmax (warpMaxDeriv, dW);
                if (b > 2 && dW > 0.14f) ++clickSpikes;

                prevOrig = o;
                prevWarp = w;
            }
        }

        const float rmsDiffDb = 10.0f * static_cast<float> (std::log10 (juce::jmax (1.0e-12, warpEnergy) / juce::jmax (1.0e-12, origEnergy)));
        const float derivRatio = warpMaxDeriv / juce::jmax (1.0e-5f, origMaxDeriv);
        std::cout << "WARP AUDIO QUALITY CHECK -> RMS Diff: " << rmsDiffDb << " dB"
                  << " | MaxDeriv Ratio (Warp/Orig): " << derivRatio
                  << " | Hard Click Spikes: " << clickSpikes << std::endl;

        if (std::abs (rmsDiffDb) > 0.8f || derivRatio > 1.35f || clickSpikes > 0)
        {
            std::cerr << "ERROR: Warped audio continuity/click check FAILED!" << std::endl;
            return 5;
        }

        // Restore preset 0 modules for persistence & screenshot
        proc.loadPreset (0);
    }

    // Verify DAW State Save -> Reload into fresh instance -> Background auto-rewarp!
    juce::MemoryBlock savedState;
    proc.getStateInformation (savedState);

    OrageCordaAudioProcessor reloaded;
    reloaded.setPlayHead (&playHead);
    reloaded.setStateInformation (savedState.getData(), static_cast<int> (savedState.getSize()));
    reloaded.prepareToPlay (sr, blkSize);

    for (int waitMs = 0; waitMs < 2500; waitMs += 20)
    {
        if (reloaded.getWarpEngine().getState() == OrageCordaDSP::GuitarWarpEngine::State::Ready)
            break;
        juce::Thread::sleep (20);
    }

    const auto snapAfter = reloaded.getWarpEngine().getDisplaySnapshot();
    std::cout << "PERSISTENCE CHECK -> Chunk: " << (savedState.getSize() / 1024.0) << " KB"
              << " | Reloaded State: " << static_cast<int> (snapAfter.state)
              << " | Duration: " << snapAfter.durationSec << " s" << std::endl;

    if (snapAfter.state != OrageCordaDSP::GuitarWarpEngine::State::Ready || snapAfter.durationSec < 2.2f)
    {
        std::cerr << "ERROR: GZIP persistence round-trip failed!" << std::endl;
        return 3;
    }

    // Feed live blocks during playback so GR history & In/Out meters look active in screenshot
    for (int b = 0; b < 36; ++b)
    {
        playHead.playing = true;
        playHead.timeSamples = static_cast<int64_t> (b % 30) * blkSize + 24000;
        playHead.ppq = (static_cast<double> (playHead.timeSamples) / sr) * (playHead.bpm / 60.0);
        for (int i = 0; i < blkSize; ++i)
        {
            const double tSec = static_cast<double> (playHead.timeSamples + i) / sr;
            const float s = synthGuitarPhrase (tSec, hitTimes, 8) * 1.1f;
            buf.setSample (0, i, s);
            buf.setSample (1, i, s * 0.95f);
        }
        reloaded.processBlock (buf, midi);
    }

    //==========================================================================
    // TEST 3: Render High-Resolution GUI Screenshot for Visual Audit
    //==========================================================================
    std::unique_ptr<juce::AudioProcessorEditor> editor (reloaded.createEditorIfNeeded());
    if (editor != nullptr)
    {
        editor->setSize (1200, 660);
        editor->setVisible (true);

        juce::Image snapshot = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::File outputFile (argc > 1 ? argv[1] : "C:/vst plugin/DaMA/PluginAudioOrage/docs/corda_preview.png");
        outputFile.getParentDirectory().createDirectory();
        outputFile.deleteFile();

        juce::FileOutputStream stream (outputFile);
        if (stream.openedOk())
        {
            juce::PNGImageFormat png;
            png.writeImageToStream (snapshot, stream);
            std::cout << "SUCCESS: GUI preview written to: " << outputFile.getFullPathName() << std::endl;
            return 0;
        }
    }

    std::cerr << "ERROR: Failed to render GUI preview!" << std::endl;
    return 4;
}
