#include <iostream>
#include <cmath>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

static float synthSyllablePhrase (double tSec, const double starts[4], const double durs[4], double f0) noexcept
{
    float env = 0.0f;
    for (int s = 0; s < 4; ++s)
    {
        const double u = (tSec - starts[s]) / durs[s];
        if (u >= 0.0 && u <= 1.0)
            env += static_cast<float> (std::sin (juce::MathConstants<double>::pi * u)
                                     * std::sin (juce::MathConstants<double>::pi * u));
    }
    const float tone = static_cast<float> (0.60 * std::sin (juce::MathConstants<double>::twoPi * f0 * tSec)
                                         + 0.28 * std::sin (juce::MathConstants<double>::twoPi * (f0 * 2.0) * tSec)
                                         + 0.12 * std::sin (juce::MathConstants<double>::twoPi * (f0 * 3.0) * tSec));
    return env * tone * 0.45f;
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI guiInit;

    const double sr = 48000.0;

    //==========================================================================
    // TEST 1: Full-Body Transparent Auto-Tune Check (Zero "smaller voice" dip!)
    //==========================================================================
    {
        Vox2DAudioProcessor procOff, procOn;
        procOff.prepareToPlay (sr, 512);
        procOn.prepareToPlay  (sr, 512);
        procOff.loadPreset (7); // Init (All OFF)
        procOn.loadPreset  (7); // Init
        if (auto* p = procOn.apvts.getParameter ("MOD_TUNE")) p->setValueNotifyingHost (1.0f);
        if (auto* p = procOn.apvts.getParameter ("TUNE_SPEED")) p->setValueNotifyingHost (0.65f);
        if (auto* p = procOn.apvts.getParameter ("TUNE_HUMANIZE")) p->setValueNotifyingHost (0.65f);

        juce::AudioBuffer<float> bOff (2, 512), bOn (2, 512);
        juce::MidiBuffer midi;
        double eOff = 0.0, eOn = 0.0;

        for (int blk = 0; blk < 30; ++blk)
        {
            for (int i = 0; i < 512; ++i)
            {
                const double t = static_cast<double> (blk * 512 + i) / sr;
                // Slightly sharp C4 (263.0 Hz) so Auto-Tune actively engages
                const float x = static_cast<float> (0.35 * std::sin (juce::MathConstants<double>::twoPi * 263.0 * t)
                                                  + 0.15 * std::sin (juce::MathConstants<double>::twoPi * 526.0 * t));
                bOff.setSample (0, i, x); bOff.setSample (1, i, x);
                bOn.setSample  (0, i, x); bOn.setSample  (1, i, x);
            }
            procOff.processBlock (bOff, midi);
            procOn.processBlock  (bOn,  midi);
            if (blk >= 10)
            {
                eOff += bOff.getRMSLevel (0, 0, 512);
                eOn  += bOn.getRMSLevel  (0, 0, 512);
            }
        }
        const float diffDb = juce::Decibels::gainToDecibels (static_cast<float> (eOn / juce::jmax (1.0e-9, eOff)));
        std::cout << "AUTO-TUNE BODY CHECK -> Level Diff (ON vs OFF): " << diffDb << " dB" << std::endl;
    }

    //==========================================================================
    // TEST 2: Vocal Delay & Vocal Reverb Stability (All 4 Modes, Zero NaN/Inf)
    //==========================================================================
    {
        Vox2DAudioProcessor pFx;
        pFx.prepareToPlay (sr, 512);
        pFx.loadPreset (0); // Cantautorato (Plate + 1/4 Delay)
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        bool allFinite = true;
        float tailPeak = 0.0f;

        for (int mode = 0; mode < 4; ++mode)
        {
            if (auto* p = pFx.apvts.getParameter ("REVERB_TYPE")) p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (mode)));
            if (auto* p = pFx.apvts.getParameter ("DELAY_TYPE"))  p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (mode)));
            for (int blk = 0; blk < 16; ++blk)
            {
                buf.clear();
                if (blk == 0)
                    for (int i = 0; i < 256; ++i)
                    {
                        const float s = 0.4f * std::sin (static_cast<float> (i) * 0.08f);
                        buf.setSample (0, i, s);
                        buf.setSample (1, i, s);
                    }
                pFx.processBlock (buf, midi);
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 512; ++i)
                    {
                        const float v = buf.getSample (ch, i);
                        if (! std::isfinite (v)) allFinite = false;
                        if (blk >= 6) tailPeak = juce::jmax (tailPeak, std::abs (v));
                    }
            }
        }
        std::cout << "DELAY+REVERB CHECK -> Finite: " << (allFinite ? "YES" : "NO")
                  << " | Lush Tail Peak: " << tailPeak << std::endl;
        if (! allFinite || tailPeak < 0.001f)
            return 2;
    }

    //==========================================================================
    // TEST 3: VocAlign Capture -> DTW+WSOLA -> Save Project State -> Reload!
    //==========================================================================
    Vox2DAudioProcessor processor;
    if (auto* scBus = processor.getBus (true, 1))
        scBus->enable (true);

    processor.prepareToPlay (sr, 512);
    processor.loadPreset (3); // "4. Doppia Voce Allineata (Sidechain)"

    const double guideStarts[4] = { 0.20, 0.72, 1.28, 1.80 };
    const double guideDurs[4]   = { 0.34, 0.36, 0.32, 0.40 };
    const double dubStarts[4]   = { 0.27, 0.64, 1.35, 1.72 };
    const double dubDurs[4]     = { 0.38, 0.30, 0.36, 0.35 };

    processor.toggleAlignCapture();

    juce::AudioBuffer<float> buf (4, 512);
    juce::MidiBuffer midi;

    const int totalBlocks = static_cast<int> ((2.4 * sr) / 512.0);
    for (int b = 0; b < totalBlocks; ++b)
    {
        for (int i = 0; i < 512; ++i)
        {
            const double tSec = static_cast<double> (b * 512 + i) / sr;
            const float g = synthSyllablePhrase (tSec, guideStarts, guideDurs, 261.63);
            const float d = synthSyllablePhrase (tSec, dubStarts,   dubDurs,   262.10);
            buf.setSample (0, i, d);
            buf.setSample (1, i, d);
            buf.setSample (2, i, g);
            buf.setSample (3, i, g);
        }
        processor.processBlock (buf, midi);
        if (b % 2 == 0)
            processor.pushHistoryFromUI();
    }

    processor.getVocalAligner().processCapturedSyncForTest (0.90f, true);

    // Save DAW project state & reload into a brand-new plugin instance!
    juce::MemoryBlock savedState;
    processor.getStateInformation (savedState);

    Vox2DAudioProcessor reloadedProc;
    reloadedProc.setStateInformation (savedState.getData(), static_cast<int> (savedState.getSize()));
    reloadedProc.prepareToPlay (sr, 512); // Verify prepareToPlay preserves restored capture!

    // Wait briefly for background DTW+WSOLA thread to finish on reloaded instance
    for (int waitMs = 0; waitMs < 2000; waitMs += 20)
    {
        if (reloadedProc.getAlignState() == Vox2D::VocalAlignEngine::State::Ready)
            break;
        juce::Thread::sleep (20);
    }

    std::cout << "PERSISTENCE CHECK -> SavedChunkKB: " << (savedState.getSize() / 1024.0)
              << " KB | ReloadedState: " << static_cast<int> (reloadedProc.getAlignState())
              << " | ReloadedDurSec: " << reloadedProc.getCapturedDurationSec()
              << " | ReloadedSyncCorr: " << reloadedProc.getPhaseCorrelation() << std::endl;

    if (reloadedProc.getAlignState() != Vox2D::VocalAlignEngine::State::Ready
        || reloadedProc.getCapturedDurationSec() < 2.0f)
    {
        std::cerr << "ERROR: Persistence round-trip failed!" << std::endl;
        return 3;
    }

    // Feed a quick sung note so the Pitch display & meters look alive in the screenshot
    juce::AudioBuffer<float> liveBuf (4, 512);
    for (int blk = 0; blk < 8; ++blk)
    {
        for (int i = 0; i < 512; ++i)
        {
            const double t = static_cast<double> (blk * 512 + i) / sr;
            const float v = static_cast<float> (0.28 * std::sin (juce::MathConstants<double>::twoPi * 262.4 * t)
                                              + 0.14 * std::sin (juce::MathConstants<double>::twoPi * 524.8 * t));
            liveBuf.setSample (0, i, v); liveBuf.setSample (1, i, v);
            liveBuf.setSample (2, i, v); liveBuf.setSample (3, i, v);
        }
        reloadedProc.processBlock (liveBuf, midi);
        reloadedProc.pushHistoryFromUI();
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor (reloadedProc.createEditorIfNeeded());
    if (editor != nullptr)
    {
        editor->setSize (1180, 620);
        editor->setVisible (true);

        juce::Image snapshot = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);

        juce::File outputFile (argc > 1 ? argv[1] : "C:/vst plugin/DaMA/PulseForge/docs/vox2d_preview.png");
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

    std::cerr << "ERROR: Failed to render GUI preview" << std::endl;
    return 1;
}
