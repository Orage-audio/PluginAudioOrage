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

    plf::OrageBalancerAudioProcessor proc (false);
    proc.prepareToPlay (sr, blkSize);

    auto cfg = proc.getSettingsCopy();
    cfg.mode = plf::Mode::Master;
    cfg.applyReferenceCurve (plf::ReferenceCurve::AllPurpose);
    cfg.tonalView = plf::TonalViewMode::Fine;
    cfg.eqEnabled = true;
    cfg.eqSpectralEnabled = true;
    cfg.eqDynamicsEnabled = true;
    cfg.eqAmountPct = 80.0;
    proc.updateSettings (cfg);

    juce::AudioBuffer<float> buf (2, blkSize);
    juce::MidiBuffer midi;
    bool allFinite = true;

    // Synthesize a broadband musical signal (pink-like noise + bass groove + vocal mid + hi-hat shimmer)
    uint32_t rng = 0x12345678u;
    auto nextWhite = [&]() -> float
    {
        rng = rng * 1664525u + 1013904223u;
        return (static_cast<float> (rng & 0xFFFFu) / 32768.0f) - 1.0f;
    };
    float pink0 = 0.0f, pink1 = 0.0f, pink2 = 0.0f;

    const int totalBlocks = static_cast<int> ((6.0 * sr) / blkSize);
    for (int b = 0; b < totalBlocks; ++b)
    {
        for (int i = 0; i < blkSize; ++i)
        {
            const double t = static_cast<double> (b * blkSize + i) / sr;
            const float w = nextWhite();
            pink0 = 0.997f * pink0 + w * 0.029f;
            pink1 = 0.985f * pink1 + w * 0.032f;
            pink2 = 0.950f * pink2 + w * 0.048f;
            const float pink = (pink0 + pink1 + pink2 + w * 0.018f) * 0.25f;

            const double kickEnv = std::exp (-std::fmod (t, 0.5) * 10.0);
            const float sub  = static_cast<float> (0.24 * kickEnv * std::sin (2.0 * 3.14159265 * 46.0 * t));
            const float bass = static_cast<float> (0.20 * std::sin (2.0 * 3.14159265 * 105.0 * t));
            const float mid  = static_cast<float> (0.09 * std::sin (2.0 * 3.14159265 * 920.0 * t));
            const float side = static_cast<float> (0.04 * std::sin (2.0 * 3.14159265 * 2400.0 * t));

            buf.setSample (0, i, pink + sub + bass + mid + side);
            buf.setSample (1, i, pink * 0.94f + sub + bass + mid - side);
        }

        proc.processBlock (buf, midi);
        if ((b % 8) == 7)
            proc.drainAnalysisSynchronously();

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
    proc.drainAnalysisSynchronously();

    const auto snap = proc.getSnapshotCopy();
    std::cout << "ORAGE BALANCER v1.1 DSP CHECK -> Finite: " << (allFinite ? "YES" : "NO")
              << " | TonalValid: " << (snap.tonalSpectrumValid ? "YES" : "NO")
              << " | Match: " << snap.tonalMatchPct << "%"
              << " | ST LUFS: " << snap.shortTermLufs
              << " | TruePeak: " << snap.truePeakMaxDb << " dBTP" << std::endl;

    if (! allFinite || ! snap.tonalSpectrumValid || ! std::isfinite (snap.shortTermLufs))
    {
        std::cerr << "ERROR: Orage Balancer v1.1 DSP verification failed!" << std::endl;
        return 1;
    }

    // Verify switching Reference Curve dynamically updates corridor & EQ without crash
    {
        auto testCfg = proc.getSettingsCopy();
        testCfg.applyReferenceCurve (plf::ReferenceCurve::RockAlt);
        proc.updateSettings (testCfg);
        const auto rockSnap = proc.getSnapshotCopy();
        std::cout << "REFERENCE SWITCH CHECK (Rock/Alt) -> Match: " << rockSnap.tonalMatchPct << "%" << std::endl;

        // Restore All-Purpose for main preview
        testCfg.applyReferenceCurve (plf::ReferenceCurve::AllPurpose);
        proc.updateSettings (testCfg);
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditorIfNeeded());
    if (editor != nullptr)
    {
        editor->setSize (1180, 840);
        editor->setVisible (true);
        if (auto* ed = dynamic_cast<plf::OrageBalancerAudioProcessorEditor*> (editor.get()))
            ed->refreshDisplayNow();

        juce::Image snapshot = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::File outputFile (argc > 1 ? argv[1] : "C:/vst plugin/DaMA/PluginAudioOrage/docs/balancer_preview.png");
        outputFile.getParentDirectory().createDirectory();
        outputFile.deleteFile();

        juce::FileOutputStream stream (outputFile);
        if (stream.openedOk())
        {
            juce::PNGImageFormat png;
            png.writeImageToStream (snapshot, stream);
            std::cout << "SUCCESS: FINE preview written to: " << outputFile.getFullPathName() << std::endl;
        }

        // Also render BROAD view preview into scratch folder for visual audit
        auto broadCfg = proc.getSettingsCopy();
        broadCfg.tonalView = plf::TonalViewMode::Broad;
        proc.updateSettings (broadCfg);
        if (auto* ed = dynamic_cast<plf::OrageBalancerAudioProcessorEditor*> (editor.get()))
            ed->refreshDisplayNow();

        juce::Image broadShot = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::File broadFile ("C:/Users/daniele/.gemini/antigravity/brain/4439ec60-6e2d-47fb-9ce3-7c56d0e52719/scratch/balancer_broad_preview.png");
        broadFile.getParentDirectory().createDirectory();
        broadFile.deleteFile();
        juce::FileOutputStream broadStream (broadFile);
        if (broadStream.openedOk())
        {
            juce::PNGImageFormat png;
            png.writeImageToStream (broadShot, broadStream);
            std::cout << "SUCCESS: BROAD preview written to: " << broadFile.getFullPathName() << std::endl;
        }
        return 0;
    }

    std::cerr << "ERROR: Failed to render Orage Balancer GUI preview!" << std::endl;
    return 2;
}
