#include <iostream>
#include <cmath>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI guiInit;

    const double sr = 48000.0;
    const int blkSize = 512;

    OrageUnmaskAudioProcessor proc;
    proc.prepareToPlay (sr, blkSize);

    // Feed 4-channel buffer (Main L/R = rich synth pad, Sidechain L/R = vocal-like formant signal)
    juce::AudioBuffer<float> buf (4, blkSize);
    juce::MidiBuffer midi;
    bool allFinite = true;

    for (int b = 0; b < 40; ++b)
    {
        for (int i = 0; i < blkSize; ++i)
        {
            const double t = static_cast<double> (b * blkSize + i) / sr;
            // Background pad with low-mid + mid + presence energy
            const float pad = 0.22f * static_cast<float> (std::sin (2.0 * 3.14159265 * 260.0 * t))
                            + 0.18f * static_cast<float> (std::sin (2.0 * 3.14159265 * 780.0 * t))
                            + 0.16f * static_cast<float> (std::sin (2.0 * 3.14159265 * 2300.0 * t))
                            + 0.10f * static_cast<float> (std::sin (2.0 * 3.14159265 * 5200.0 * t));

            // Sidechain protagonist vocal formants
            const float vocal = 0.35f * static_cast<float> (std::sin (2.0 * 3.14159265 * 280.0 * t))
                              + 0.32f * static_cast<float> (std::sin (2.0 * 3.14159265 * 2200.0 * t))
                              + 0.18f * static_cast<float> (std::sin (2.0 * 3.14159265 * 4900.0 * t));

            buf.setSample (0, i, pad);
            buf.setSample (1, i, pad * 0.95f);
            buf.setSample (2, i, vocal);
            buf.setSample (3, i, vocal);
        }

        proc.processBlock (buf, midi);

        for (int ch = 0; ch < 2; ++ch)
        {
            for (int i = 0; i < blkSize; ++i)
            {
                const float v = buf.getSample (ch, i);
                if (! std::isfinite (v) || std::abs (v) > 4.0f)
                    allFinite = false;
            }
        }
    }

    const auto t = proc.getEngine().getTelemetry();
    std::cout << "ORAGE UNMASK DSP CHECK -> Finite: " << (allFinite ? "YES" : "NO")
              << " | SC Active: " << (t.isSidechainActive ? "YES" : "NO")
              << " | Max Headroom Gained: " << t.maxHeadroomGainedDb << " dB" << std::endl;

    if (! allFinite || ! t.isSidechainActive || t.maxHeadroomGainedDb < 1.0f)
    {
        std::cerr << "ERROR: Orage Unmask DSP verification failed!" << std::endl;
        return 1;
    }

    // Render GUI screenshot for visual audit
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditorIfNeeded());
    if (editor != nullptr)
    {
        editor->setSize (940, 620);
        editor->setVisible (true);
        // Trigger several display refreshes so smoothed spectrum & cuts settle nicely for preview
        for (int k = 0; k < 12; ++k)
            if (auto* ed = dynamic_cast<OrageUnmaskAudioProcessorEditor*> (editor.get()))
                ed->refreshDisplayNow();

        juce::Image snapshot = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::File outputFile (argc > 1 ? argv[1] : "C:/vst plugin/DaMA/PluginAudioOrage/docs/unmask_preview.png");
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

    std::cerr << "ERROR: Failed to render Orage Unmask GUI preview!" << std::endl;
    return 2;
}
