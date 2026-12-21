#pragma once

#include "AdaptiveEqEngine.h"
#include "AnalysisSnapshot.h"
#include "BandAnalyzer.h"
#include "LoudnessMeter.h"
#include "PlateauDetector.h"
#include "StereoAnalyzer.h"
#include "TargetSettings.h"
#include "TruePeakMeter.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <vector>

namespace plf
{

// Processore audio VST3 "Orage Balancer":
// Analizzatore Master/Mix ITU-R BS.1770 a latenza zero con bilanciatore adattivo a 8 bande
// e controllo Loudness/True-Peak. In bypass il segnale passa BIT-IDENTICO.
class OrageBalancerAudioProcessor : public juce::AudioProcessor
{
public:
    explicit OrageBalancerAudioProcessor(bool startBackgroundThread = true);
    ~OrageBalancerAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Orage Balancer"; }

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Target Studio"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    void requestReset();
    void requestResetEqCurve();
    TargetSettings getSettingsCopy() const;
    void updateSettings(const TargetSettings& newSettings);
    AnalysisSnapshot getSnapshotCopy() const;

    void drainAnalysisSynchronously();

    static juce::String formatReportText(const AnalysisSnapshot& snap, const TargetSettings& cfg);

private:
    class AnalysisThread : public juce::Thread
    {
    public:
        explicit AnalysisThread(OrageBalancerAudioProcessor& ownerProcessor)
            : juce::Thread("OrageBalancerAnalysis"), owner(ownerProcessor) {}

        void run() override;

    private:
        OrageBalancerAudioProcessor& owner;
    };

    void drainFifoInternal();
    void resetAllDspModules(bool alsoResetEq);
    void publishSnapshot(const TargetSettings& cfg);

    static constexpr int kFifoCapacity = 131072;
    static constexpr int kChunkSize    = 512;

    const bool backgroundThreadEnabled;

    juce::AbstractFifo fifo { kFifoCapacity };
    std::vector<float> fifoPreL;
    std::vector<float> fifoPreR;
    std::vector<float> fifoPostL;
    std::vector<float> fifoPostR;

    std::array<float, kChunkSize> chunkPreL{};
    std::array<float, kChunkSize> chunkPreR{};
    std::array<float, kChunkSize> chunkPostL{};
    std::array<float, kChunkSize> chunkPostR{};

    std::atomic<bool>     playHeadSeen     { false };
    std::atomic<bool>     transportPlaying { false };
    std::atomic<bool>     eqEnabledAtomic  { false };
    std::atomic<bool>     eqSpectralAtomic { true };
    std::atomic<bool>     eqDynamicsAtomic { true };
    std::atomic<float>    eqAmount01Atomic { 1.0f };
    std::atomic<uint64_t> resetGeneration    { 1 };
    uint64_t              processedResetGen  { 1 };
    std::atomic<uint64_t> resetEqGeneration  { 1 };
    uint64_t              processedResetEqGen{ 1 };
    std::atomic<uint64_t> reSolveGeneration  { 1 };
    uint64_t              processedReSolveGen{ 1 };
    std::atomic<bool>     pendingCurveLoad   { false };

    double currentSampleRate = 48000.0;
    bool   monoMode          = false;

    LoudnessMeter    loudnessMeter;
    LoudnessMeter    preEqLoudnessMeter;
    TruePeakMeter    truePeakMeter;
    BandAnalyzer     bandAnalyzer;
    StereoAnalyzer   stereoAnalyzer;
    PlateauDetector  plateauDetector;
    AdaptiveEqEngine adaptiveEq;

    double plateauTickAccumSec = 0.0;
    double silenceAccumSec     = 0.0;

    mutable juce::SpinLock settingsLock;
    TargetSettings         settings;

    mutable juce::SpinLock snapshotLock;
    AnalysisSnapshot       latestSnapshot;

    std::unique_ptr<AnalysisThread> analysisThread;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OrageBalancerAudioProcessor)
};

} // namespace plf
