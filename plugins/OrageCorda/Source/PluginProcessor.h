#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "GuitarChannelEngine.h"
#include "GuitarWarpEngine.h"

namespace OrageCordaParams
{
    inline constexpr const char* GUITAR_SECTION = "GUITAR_SECTION";
    inline constexpr const char* BYPASS_ALL     = "BYPASS_ALL";
    inline constexpr const char* OUT_GAIN       = "OUT_GAIN";

    inline constexpr const char* MOD_EQ         = "MOD_EQ";
    inline constexpr const char* WARMTH         = "WARMTH";
    inline constexpr const char* EQ_HPF         = "EQ_HPF";
    inline constexpr const char* EQ_LOWMID      = "EQ_LOWMID";
    inline constexpr const char* EQ_HIGHMID     = "EQ_HIGHMID";
    inline constexpr const char* EQ_AIR         = "EQ_AIR";
    inline constexpr const char* EQ_SILK_CAB    = "EQ_SILK_CAB";

    inline constexpr const char* MOD_COMP       = "MOD_COMP";
    inline constexpr const char* COMP_THRESH    = "COMP_THRESH";
    inline constexpr const char* COMP_AMOUNT    = "COMP_AMOUNT";
    inline constexpr const char* COMP_ATTACK    = "COMP_ATTACK";
    inline constexpr const char* COMP_MIX       = "COMP_MIX";

    inline constexpr const char* MOD_WARP       = "MOD_WARP";
    inline constexpr const char* WARP_GRID      = "WARP_GRID";
    inline constexpr const char* WARP_STRENGTH  = "WARP_STRENGTH";
    inline constexpr const char* WARP_POCKET    = "WARP_POCKET";
    inline constexpr const char* WARP_SWING     = "WARP_SWING";
    inline constexpr const char* WARP_SENS      = "WARP_SENS";
    inline constexpr const char* WARP_AB_ORIG   = "WARP_AB_ORIG";

    inline constexpr const char* MOD_DELAY      = "MOD_DELAY";
    inline constexpr const char* DELAY_TYPE     = "DELAY_TYPE";
    inline constexpr const char* DELAY_MIX      = "DELAY_MIX";
    inline constexpr const char* DELAY_FEEDBACK = "DELAY_FEEDBACK";
    inline constexpr const char* DELAY_TONE     = "DELAY_TONE";
    inline constexpr const char* DELAY_DUCK     = "DELAY_DUCK";

    inline constexpr const char* MOD_REVERB     = "MOD_REVERB";
    inline constexpr const char* REVERB_TYPE    = "REVERB_TYPE";
    inline constexpr const char* REVERB_MIX     = "REVERB_MIX";
    inline constexpr const char* REVERB_DECAY   = "REVERB_DECAY";
    inline constexpr const char* REVERB_PREDELAY= "REVERB_PREDELAY";
    inline constexpr const char* REVERB_TONE    = "REVERB_TONE";
}

class OrageCordaAudioProcessor : public juce::AudioProcessor
{
public:
    OrageCordaAudioProcessor();
    ~OrageCordaAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Orage Corda"; }

    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPresetIndex; }
    void setCurrentProgram (int index) override { loadPreset (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void loadPreset (int index);
    static juce::StringArray getPresetNames();

    OrageCordaDSP::ChannelParams buildChannelParamsSnapshot (double bpm) const noexcept;
    OrageCordaDSP::GuitarWarpEngine::WarpParams buildWarpParamsSnapshot() const noexcept;

    // UI Helpers
    OrageCordaDSP::GuitarChannelEngine& getChannelEngine() noexcept { return channelEngine; }
    OrageCordaDSP::GuitarWarpEngine&    getWarpEngine() noexcept    { return warpEngine; }

    void toggleWarpCapture() noexcept { warpEngine.toggleCapture(); }
    void clearWarpCapture() noexcept  { warpEngine.clearCapture(); }

    double getCurrentSampleRate() const noexcept { return currentSampleRate; }
    double getLastHostBpm() const noexcept       { return lastHostBpmAtom.load (std::memory_order_relaxed); }

    juce::AudioProcessorValueTreeState apvts;

private:
    void setParamDenorm (const char* paramId, float plainValue);

    OrageCordaDSP::GuitarChannelEngine channelEngine;
    OrageCordaDSP::GuitarWarpEngine    warpEngine;

    double currentSampleRate = 48000.0;
    int currentPresetIndex = 0;
    std::atomic<double> lastHostBpmAtom { 96.0 };

    // Cached atomic pointers (100% realtime-safe read in processBlock)
    std::atomic<float>* pGuitarSection = nullptr;
    std::atomic<float>* pBypassAll     = nullptr;
    std::atomic<float>* pOutGain       = nullptr;

    std::atomic<float>* pModEq         = nullptr;
    std::atomic<float>* pWarmth        = nullptr;
    std::atomic<float>* pEqHpf         = nullptr;
    std::atomic<float>* pEqLowMid      = nullptr;
    std::atomic<float>* pEqHighMid     = nullptr;
    std::atomic<float>* pEqAir         = nullptr;
    std::atomic<float>* pEqSilkCab     = nullptr;

    std::atomic<float>* pModComp       = nullptr;
    std::atomic<float>* pCompThresh    = nullptr;
    std::atomic<float>* pCompAmount    = nullptr;
    std::atomic<float>* pCompAttack    = nullptr;
    std::atomic<float>* pCompMix       = nullptr;

    std::atomic<float>* pModWarp       = nullptr;
    std::atomic<float>* pWarpGrid      = nullptr;
    std::atomic<float>* pWarpStrength  = nullptr;
    std::atomic<float>* pWarpPocket    = nullptr;
    std::atomic<float>* pWarpSwing     = nullptr;
    std::atomic<float>* pWarpSens      = nullptr;
    std::atomic<float>* pWarpAbOrig    = nullptr;

    std::atomic<float>* pModDelay      = nullptr;
    std::atomic<float>* pDelayType     = nullptr;
    std::atomic<float>* pDelayMix      = nullptr;
    std::atomic<float>* pDelayFeedback = nullptr;
    std::atomic<float>* pDelayTone     = nullptr;
    std::atomic<float>* pDelayDuck     = nullptr;

    std::atomic<float>* pModReverb     = nullptr;
    std::atomic<float>* pReverbType    = nullptr;
    std::atomic<float>* pReverbMix     = nullptr;
    std::atomic<float>* pReverbDecay   = nullptr;
    std::atomic<float>* pReverbPreDel  = nullptr;
    std::atomic<float>* pReverbTone    = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OrageCordaAudioProcessor)
};
