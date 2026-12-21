#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "LevelGuardEngine.h"
#include <array>
#include <atomic>
#include <vector>

class LevelGuardAudioProcessor : public juce::AudioProcessor
{
public:
    LevelGuardAudioProcessor();
    ~LevelGuardAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::AudioProcessorValueTreeState apvts;

    struct PresetData
    {
        juce::String name;
        int synthProfile;
        float ceilingDb;
        float inputGainDb;
        float filterTamerPct;
        float speedPct;
        float warmthPct;
        float outputTrimDb;
    };

    const std::vector<PresetData>& getPresets() const noexcept { return factoryPresets; }
    void loadPreset (int index);
    int getCurrentPresetIndex() const noexcept { return currentPresetIndex; }

    // One-Click "Fissa Volume Attuale" (Locks Ceiling to the active perceived level)
    bool lockToCurrentLiveLevel();

    // Real-time telemetry for UI meters and history graph
    float getInputPerceivedDb() const noexcept  { return engine.getInputPerceivedDb(); }
    float getOutputPerceivedDb() const noexcept { return engine.getOutputPerceivedDb(); }
    float getRiderGrDb() const noexcept         { return engine.getRiderGainReductionDb(); }
    float getTamerGrDb() const noexcept         { return engine.getTamerGainReductionDb(); }
    float getLastHoldPerceivedDb() const noexcept { return recentActivePerceivedDb.load (std::memory_order_relaxed); }

    struct HistoryPoint
    {
        float inPerceivedDb  = -60.0f;
        float outPerceivedDb = -60.0f;
        float totalGrDb      = 0.0f;
    };

    static constexpr int kHistorySize = 180;
    void getHistorySnapshot (std::array<HistoryPoint, kHistorySize>& dest) const noexcept;
    void pushHistoryFromUI() noexcept;

private:
    void initFactoryPresets();
    void setParamValue (const juce::String& paramID, float plainValue);

    DaMA::LevelGuardEngine engine;
    std::vector<PresetData> factoryPresets;
    int currentPresetIndex = 0;

    // Remembers the perceived loudness of the last 2.5 seconds of active playing
    // so the user can release the synth keys, click "FISSA VOLUME ORA", and still lock accurately!
    std::atomic<float> recentActivePerceivedDb { -14.0f };
    float holdEnvelopeDb = -60.0f;

    std::array<HistoryPoint, kHistorySize> historyRing {};
    std::atomic<int> historyWriteIdx { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LevelGuardAudioProcessor)
};
