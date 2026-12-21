#include <iostream>
#include <cmath>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI guiInit;

    LevelGuardAudioProcessor processor;
    processor.prepareToPlay (48000.0, 512);

    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    double phase1 = 0.0, phase2 = 0.0;

    for (int step = 0; step < LevelGuardAudioProcessor::kHistorySize; ++step)
    {
        const float t = static_cast<float> (step) / static_cast<float> (LevelGuardAudioProcessor::kHistorySize - 1);
        float ampDb = -20.0f;
        if (t < 0.22f)
            ampDb = -26.0f + std::sin (t * 25.0f) * 3.0f;
        else if (t < 0.58f)
            ampDb = -14.0f + std::sin ((t - 0.22f) / 0.36f * juce::MathConstants<float>::pi) * 11.5f;
        else if (t < 0.78f)
            ampDb = -24.0f - std::sin ((t - 0.58f) / 0.20f * juce::MathConstants<float>::pi) * 7.0f;
        else
            ampDb = -14.0f + ((t - 0.78f) / 0.22f) * 9.5f;

        const float gain = juce::Decibels::decibelsToGain (ampDb);

        for (int b = 0; b < 3; ++b)
        {
            for (int i = 0; i < 512; ++i)
            {
                const float s1 = static_cast<float> (std::sin (phase1));
                const float s2 = static_cast<float> (std::sin (phase2));
                phase1 += juce::MathConstants<double>::twoPi * 110.0 / 48000.0;
                phase2 += juce::MathConstants<double>::twoPi * 2200.0 / 48000.0;

                const float sample = (0.45f * s1 + 0.55f * s2) * gain;
                buf.setSample (0, i, sample);
                buf.setSample (1, i, sample);
            }
            processor.processBlock (buf, midi);
        }
        processor.pushHistoryFromUI();
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditorIfNeeded());
    if (editor != nullptr)
    {
        editor->setSize (780, 430);
        editor->setVisible (true);

        juce::Image snapshot = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);

        juce::File outputFile (argc > 1 ? argv[1] : "C:/vst plugin/DaMA/PulseForge/docs/levelguard_preview.png");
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
