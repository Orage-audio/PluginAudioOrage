#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include "DrumPatternData.h"
#include "ArtistDrumGenerator.h"
#include "DrumPreviewSynth.h"
#include "HardwareControllerSerial.h"
#include <atomic>
#include <random>

class DrumForgeAudioProcessor : public juce::AudioProcessor,
                                public juce::AudioProcessorValueTreeState::Listener
{
public:
    DrumForgeAudioProcessor();
    ~DrumForgeAudioProcessor() override;

    void parameterChanged (const juce::String& parameterID, float newValue) override;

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

    //==========================================================================
    // 4-Lane Drum Kit & Pattern Management
    //==========================================================================
    DrumForge::DrumTrackData& getTrack (int idx)
    {
        return tracks[static_cast<size_t>(juce::jlimit (0, DrumForge::kNumTracks - 1, idx))];
    }
    const DrumForge::DrumTrackData& getTrack (int idx) const
    {
        return tracks[static_cast<size_t>(juce::jlimit (0, DrumForge::kNumTracks - 1, idx))];
    }

    bool isTrackMuted (int idx) const noexcept;
    void setTrackMuted (int idx, bool muted);
    int  getTrackNumSteps (int trackIdx) const noexcept;
    void setTrackNumSteps (int trackIdx, int numSteps);
    void setTrackArtist (int trackIdx, DrumForge::ArtistStyle artist);
    void setTrackRole (int trackIdx, DrumForge::DrumRole role);

    void triggerGenerateFullKit (bool applyArtistSwingAndHuman = true);
    void triggerGenerateTrack (int trackIdx, bool advanceSeed = true);
    void triggerArtistFill();
    void triggerNextVariation();
    void updateTrackComplexity (int trackIdx, float newComplexity);

    void triggerSaveTrackSnapshot (int trackIdx);
    void triggerRecallTrackSnapshot (int trackIdx);
    bool hasTrackSnapshot (int trackIdx) const;

    // Export full 4-lane kit (8 bars) or single lane to a drag-and-drop .mid file
    juce::File exportKitToTempMidiFile (int singleTrackOnly = -1);

    //==========================================================================
    // Direct Hardware USB MIDI Output
    //==========================================================================
    juce::StringArray getAvailableHardwareMidiOuts() const;
    juce::String getTrackTargetHardwareMidi (int trackIdx) const;
    void setTrackTargetHardwareMidi (int trackIdx, const juce::String& devName);
    void setAllTracksTargetHardwareMidi (const juce::String& devName);
    bool autoRouteVolcaUsbIfDetected();
    void ensureHardwareMidiOutOpen (const juce::String& deviceName);
    void syncAllTracksToHardware();

    uint32_t getPatternRevision() const noexcept { return patternRevision.load (std::memory_order_relaxed); }

    //==========================================================================
    // UI Telemetry
    //==========================================================================
    int getTrackPlayStep (int trackIdx) const noexcept
    {
        trackIdx = juce::jlimit (0, DrumForge::kNumTracks - 1, trackIdx);
        return trackPlaySteps[static_cast<size_t>(trackIdx)].load();
    }
    int getCurrentTransportBar() const noexcept { return currentTransportBar.load(); }
    int getLastTriggeredNote() const noexcept { return lastTriggeredNote.load(); }
    juce::String getLastTriggeredDrumLabel() const;
    bool isTransportRunning() const noexcept { return transportRunning.load(); }
    double getCurrentHostBpm() const noexcept { return currentHostBpm.load(); }

    //==========================================================================
    // Lock-Free Audio Playback Snapshot
    //==========================================================================
    struct TrackPlaybackSnapshot
    {
        std::array<DrumForge::DrumStepData, DrumForge::kMaxSteps> steps {};
        std::array<DrumForge::DrumStepData, DrumForge::kFullPhraseSteps> phraseSteps {};
        int numSteps = 16;
        int midiChannel = 1;
        bool muted = false;
        DrumForge::ArtistStyle artist = DrumForge::ArtistStyle::Masego;
        DrumForge::DrumRole role = DrumForge::DrumRole::KickSub;
        int baseMidiNote = 36;
        float complexity = 65.0f;
        float swing = 54.0f;
        float humanize = 68.0f;
        int tempoRatioIdx = 5;
    };

    struct PlaybackSnapshot
    {
        std::array<TrackPlaybackSnapshot, DrumForge::kNumTracks> tracks {};
        DrumForge::DrumMapMode drumMapMode = DrumForge::DrumMapMode::AbletonDrumRack;
        bool evolve8Bar = true;
    };

    void updatePlaybackSnapshot() noexcept;
    const PlaybackSnapshot& getPlaybackSnapshot() const noexcept
    {
        return audioSnapshots[static_cast<size_t>(activeSnapshotIndex.load (std::memory_order_acquire))];
    }

    juce::AudioProcessorValueTreeState apvts;
    mutable juce::CriticalSection patternLock;
    HardwareControllerSerial hardwareSerial;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    void triggerStepEventsForTrack (int trackIdx, int stepIdx, int currentBar,
                                    double stepDurationSamples, int sampleOffset,
                                    juce::MidiBuffer& midiOut, const PlaybackSnapshot& snap);
    void sendMidiOut (int trackIdx, const juce::MidiMessage& msg, juce::MidiBuffer& midiOut, int sampleOffset);
    void stopAllActiveNotes (juce::MidiBuffer& midiOut, int sampleOffset);

    std::array<DrumForge::DrumTrackData, DrumForge::kNumTracks> tracks;
    PlaybackSnapshot audioSnapshots[2];
    std::atomic<int> activeSnapshotIndex { 0 };
    std::atomic<uint32_t> patternRevision { 1 };

    struct ActiveNote
    {
        int midiNote = -1;
        int channel = 1;
        double remainingSamples = 0.0;
        int trackIndex = 0;
    };
    std::vector<ActiveNote> activeNotes;

    struct PendingSubTrigger
    {
        int midiNote = 36;
        int channel = 1;
        int velocity = 100;
        double delaySamples = 0.0;
        double durationSamples = 1000.0;
        int trackIndex = 0;
        DrumForge::DrumRole role = DrumForge::DrumRole::KickSub;
        int articulation = 0;
        DrumForge::ArtistStyle artist = DrumForge::ArtistStyle::Masego;
        bool sendVolcaLevelCC = false;
    };
    std::vector<PendingSubTrigger> pendingSubTriggers;

    DrumForge::DrumPreviewSynth previewSynth;

    double currentSampleRate = 44100.0;
    double internalPpqPosition = 0.0;
    double lastExpectedNextBlockPpq = -1.0;
    bool wasPlayingLastBlock = false;
    int lastTriggeredStepIndex[DrumForge::kNumTracks] = { -999999, -999999, -999999, -999999 };
    std::atomic<float> pendingComplexityUpdate[DrumForge::kNumTracks] = { -1.0f, -1.0f, -1.0f, -1.0f };

    std::atomic<int> trackPlaySteps[DrumForge::kNumTracks] = { { 0 }, { 0 }, { 0 }, { 0 } };
    std::atomic<int> currentTransportBar { 0 };
    std::atomic<int> lastTriggeredNote { 36 };
    std::atomic<int> lastTriggeredChannel { 1 };
    std::atomic<int> lastTriggeredRole { 0 };
    std::atomic<int> lastTriggeredArtic { 0 };
    std::atomic<bool> transportRunning { false };
    std::atomic<double> currentHostBpm { 120.0 };

    std::mt19937 probRng { 0xD4A1F02Eu };

    struct HardwarePort
    {
        juce::String name;
        std::unique_ptr<juce::MidiOutput> device;
    };
    mutable juce::CriticalSection midiOutLock;
    juce::StringArray enabledHardwareMidiNames;
    std::vector<HardwarePort> activeHardwareOuts;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrumForgeAudioProcessor)
};
