#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Vox2DEngine.h"
#include "VocalAlignEngine.h"
#include <array>
#include <atomic>
#include <vector>

class Vox2DAudioProcessor : public juce::AudioProcessor
{
public:
    struct Preset
    {
        juce::String name;

        // 9 Module ON/OFF switches
        bool  modAlign;
        bool  modTune;
        bool  modFormant;
        bool  modFilter;
        bool  modDrive;
        bool  modHarmony;
        bool  modSpace;
        bool  modDelay;
        bool  modReverb;

        // Module parameters
        float alignAmount;
        bool  alignAutoPhase;
        float tuneSpeed;
        float tuneHumanize; // Dolcezza cambio note
        bool  robotMode;
        float formant;
        float megaphone;
        float drive;
        float harmony;
        float stereoSpace;
        float delayMix;
        int   delayType;
        float reverbMix;
        int   reverbType;

        // Key / Scale / Voicing / Morph
        int   rootNote;
        int   scaleType;
        int   voicingMode;
        bool  chorusMorph;
    };

    struct HistoryPoint
    {
        float inDb        = -60.0f;
        float outDb       = -60.0f;
        float pitchCents  = 0.0f;
        float stereoWidth = 0.0f;
    };

    static constexpr int kHistorySize = 120;

    Vox2DAudioProcessor();
    ~Vox2DAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Orage VOX"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.5; }

    int getNumPrograms() override { return static_cast<int> (presets.size()); }
    int getCurrentProgram() override { return currentPresetIndex; }
    void setCurrentProgram (int index) override { loadPreset (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::AudioProcessorValueTreeState apvts;

    const std::vector<Preset>& getPresets() const noexcept { return presets; }
    int getCurrentPresetIndex() const noexcept { return currentPresetIndex; }
    void loadPreset (int index);

    // VocAlign-Style Capture & Warping Controls
    void toggleAlignCapture() noexcept { vocalAligner.toggleCapture(); }
    void clearAlignCapture() noexcept  { vocalAligner.clearCapture(); }
    Vox2D::VocalAlignEngine& getVocalAligner() noexcept { return vocalAligner; }

    Vox2D::VocalAlignEngine::State getAlignState() const noexcept { return vocalAligner.getState(); }
    bool  isSidechainLive() const noexcept        { return vocalAligner.isSidechainLive(); }
    bool  hadGuideInCapture() const noexcept      { return vocalAligner.hadGuideInCapture(); }
    float getAlignShiftMs() const noexcept        { return vocalAligner.getAvgShiftMs(); }
    float getPhaseCorrelation() const noexcept    { return vocalAligner.getPhaseCorrelation(); }
    bool  isPolarityInverted() const noexcept     { return vocalAligner.isPolarityInverted(); }
    float getCapturedDurationSec() const noexcept { return vocalAligner.getCapturedDurationSec(); }
    void  getAlignWaveformSnapshot (Vox2D::VocalAlignEngine::WaveformSnapshot& dest) const noexcept
    {
        vocalAligner.getWaveformSnapshot (dest);
    }

    // Real-time Telemetry for Orage Display
    float getInputLevelDb() const noexcept       { return inLevelDbAtom.load (std::memory_order_relaxed); }
    float getOutputLevelDb() const noexcept      { return outLevelDbAtom.load (std::memory_order_relaxed); }
    float getDetectedMidiFloat() const noexcept  { return detectedMidiAtom.load (std::memory_order_relaxed); }
    int   getTargetMidiNote() const noexcept     { return targetMidiAtom.load (std::memory_order_relaxed); }
    float getVoicedConfidence() const noexcept   { return confidenceAtom.load (std::memory_order_relaxed); }
    float getDetectedFreqHz() const noexcept     { return detectedHzAtom.load (std::memory_order_relaxed); }
    float getStereoWidthMetric() const noexcept  { return stereoWidthAtom.load (std::memory_order_relaxed); }

    void pushHistoryFromUI() noexcept;
    void getHistorySnapshot (std::array<HistoryPoint, kHistorySize>& dest) const noexcept;

    static juce::String midiNoteToName (int midiNote) noexcept;

private:
    void initPresets();

    Vox2D::VocalAlignEngine vocalAligner;
    Vox2D::Engine engine;
    std::vector<Preset> presets;
    int currentPresetIndex = 0;

    int64_t fallbackSamplePos = 0;

    std::atomic<float> inLevelDbAtom     { -60.0f };
    std::atomic<float> outLevelDbAtom    { -60.0f };
    std::atomic<float> detectedMidiAtom  { 60.0f };
    std::atomic<int>   targetMidiAtom    { 60 };
    std::atomic<float> confidenceAtom    { 0.0f };
    std::atomic<float> detectedHzAtom    { 261.6f };
    std::atomic<float> stereoWidthAtom   { 0.25f };

    std::array<HistoryPoint, kHistorySize> historyBuffer {};
    int historyWriteIdx = 0;
    mutable juce::SpinLock historyLock;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Vox2DAudioProcessor)
};
