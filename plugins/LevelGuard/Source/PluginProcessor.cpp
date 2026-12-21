#include "PluginProcessor.h"
#include "PluginEditor.h"

LevelGuardAudioProcessor::LevelGuardAudioProcessor()
    : AudioProcessor (BusesProperties()
                      .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    initFactoryPresets();
}

LevelGuardAudioProcessor::~LevelGuardAudioProcessor() = default;

juce::AudioProcessorValueTreeState::ParameterLayout LevelGuardAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "SYNTH_PROFILE", 1 },
        "Synth Profile",
        juce::StringArray {
            "1. Korg Minilogue (Poly / Filter)",
            "2. Behringer Crave (Mono Ladder 24dB)",
            "3. Preset Guard (Fast Jam)",
            "4. Synth Bus (Master Glue)"
        },
        0));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "CEILING_DB", 1 },
        "Perceived Ceiling",
        juce::NormalisableRange<float> (-36.0f, 0.0f, 0.1f),
        -14.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "INPUT_GAIN_DB", 1 },
        "Input Gain",
        juce::NormalisableRange<float> (-18.0f, 24.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "FILTER_TAMER", 1 },
        "Filter Sweep Tamer",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f),
        60.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "SPEED", 1 },
        "Clamp Speed",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f),
        65.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "WARMTH", 1 },
        "Analog Warmth",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f),
        25.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "OUTPUT_TRIM_DB", 1 },
        "Output Trim",
        juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "BYPASS", 1 },
        "Bypass",
        false));

    return { params.begin(), params.end() };
}

void LevelGuardAudioProcessor::initFactoryPresets()
{
    factoryPresets = {
        // Name, Profile, Ceiling(dB), InGain(dB), FilterTamer(%), Speed(%), Warmth(%), OutTrim(dB)
        { "1. Minilogue Live Guard",     0, -14.0f, 0.0f, 60.0f, 65.0f, 25.0f, 0.0f },
        { "2. Crave Cutoff Tamer",       1, -14.0f, 0.0f, 78.0f, 75.0f, 35.0f, 0.0f },
        { "3. Jamming Zero Pensieri",    2, -15.0f, 2.0f, 70.0f, 82.0f, 30.0f, 0.0f },
        { "4. Extreme Filter Shield",    1, -16.0f, 0.0f, 92.0f, 80.0f, 40.0f, 0.0f },
        { "5. Cambio Preset Guard",      2, -14.0f, 0.0f, 55.0f, 95.0f, 20.0f, 0.0f },
        { "6. Synth Bus Master Glue",    3, -12.0f, 0.0f, 45.0f, 50.0f, 35.0f, 0.0f }
    };
}

void LevelGuardAudioProcessor::setParamValue (const juce::String& paramID, float plainValue)
{
    if (auto* p = apvts.getParameter (paramID))
        p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
}

void LevelGuardAudioProcessor::loadPreset (int index)
{
    if (factoryPresets.empty())
        return;

    index = juce::jlimit (0, static_cast<int> (factoryPresets.size()) - 1, index);
    currentPresetIndex = index;
    const auto& pr = factoryPresets[static_cast<size_t> (index)];

    setParamValue ("SYNTH_PROFILE",  static_cast<float> (pr.synthProfile));
    setParamValue ("CEILING_DB",     pr.ceilingDb);
    setParamValue ("INPUT_GAIN_DB",  pr.inputGainDb);
    setParamValue ("FILTER_TAMER",   pr.filterTamerPct);
    setParamValue ("SPEED",          pr.speedPct);
    setParamValue ("WARMTH",         pr.warmthPct);
    setParamValue ("OUTPUT_TRIM_DB", pr.outputTrimDb);
    setParamValue ("BYPASS",         0.0f);
}

bool LevelGuardAudioProcessor::lockToCurrentLiveLevel()
{
    // Prefer instantaneous perceived input if actively playing right now,
    // otherwise use the 2.5s phrase hold so the user can release keys and click the button!
    float currentIn = engine.getInputPerceivedDb();
    float heldIn    = recentActivePerceivedDb.load (std::memory_order_relaxed);

    float targetCeiling = (currentIn > -42.0f) ? currentIn : heldIn;
    if (targetCeiling <= -45.0f)
        return false; // No active audio detected recently

    targetCeiling = juce::jlimit (-36.0f, 0.0f, targetCeiling);
    setParamValue ("CEILING_DB", targetCeiling);
    return true;
}

const juce::String LevelGuardAudioProcessor::getName() const { return JucePlugin_Name; }
bool LevelGuardAudioProcessor::acceptsMidi() const { return false; }
bool LevelGuardAudioProcessor::producesMidi() const { return false; }
bool LevelGuardAudioProcessor::isMidiEffect() const { return false; }
double LevelGuardAudioProcessor::getTailLengthSeconds() const { return 0.0; }

int LevelGuardAudioProcessor::getNumPrograms()
{
    return juce::jmax (1, static_cast<int> (factoryPresets.size()));
}

int LevelGuardAudioProcessor::getCurrentProgram() { return currentPresetIndex; }

void LevelGuardAudioProcessor::setCurrentProgram (int index)
{
    loadPreset (index);
}

const juce::String LevelGuardAudioProcessor::getProgramName (int index)
{
    if (index >= 0 && index < static_cast<int> (factoryPresets.size()))
        return factoryPresets[static_cast<size_t> (index)].name;
    return {};
}

void LevelGuardAudioProcessor::changeProgramName (int, const juce::String&) {}

void LevelGuardAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
}

void LevelGuardAudioProcessor::releaseResources() {}

bool LevelGuardAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto outSet = layouts.getMainOutputChannelSet();
    const auto inSet  = layouts.getMainInputChannelSet();

    if (outSet != juce::AudioChannelSet::mono() && outSet != juce::AudioChannelSet::stereo())
        return false;

    return outSet == inSet;
}

void LevelGuardAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalNumInputChannels  = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();

    for (int i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    if (buffer.getNumSamples() == 0)
        return;

    const int profile    = static_cast<int> (apvts.getRawParameterValue ("SYNTH_PROFILE")->load());
    const float ceiling  = apvts.getRawParameterValue ("CEILING_DB")->load();
    const float inGain   = apvts.getRawParameterValue ("INPUT_GAIN_DB")->load();
    const float tamerPct = apvts.getRawParameterValue ("FILTER_TAMER")->load() * 0.01f;
    const float speedPct = apvts.getRawParameterValue ("SPEED")->load() * 0.01f;
    const float warmth   = apvts.getRawParameterValue ("WARMTH")->load() * 0.01f;
    const float outTrim  = apvts.getRawParameterValue ("OUTPUT_TRIM_DB")->load();
    const bool bypassed  = apvts.getRawParameterValue ("BYPASS")->load() > 0.5f;

    engine.setParameters (profile, inGain, ceiling, tamerPct, speedPct, warmth, outTrim, bypassed);
    engine.process (buffer);

    // Update 2.5-second active phrase perceived level memory for "LOCK LIVE LEVEL" button
    const float currentInDb = engine.getInputPerceivedDb();
    if (currentInDb > -44.0f)
    {
        if (currentInDb > holdEnvelopeDb)
            holdEnvelopeDb += 0.35f * (currentInDb - holdEnvelopeDb);
        else
            holdEnvelopeDb += 0.015f * (currentInDb - holdEnvelopeDb);

        recentActivePerceivedDb.store (juce::jlimit (-36.0f, 0.0f, holdEnvelopeDb), std::memory_order_relaxed);
    }
}

void LevelGuardAudioProcessor::pushHistoryFromUI() noexcept
{
    int idx = historyWriteIdx.load (std::memory_order_relaxed);
    HistoryPoint pt;
    pt.inPerceivedDb  = engine.getInputPerceivedDb();
    pt.outPerceivedDb = engine.getOutputPerceivedDb();
    pt.totalGrDb      = engine.getRiderGainReductionDb() + engine.getTamerGainReductionDb() * 0.5f;

    historyRing[static_cast<size_t> (idx)] = pt;
    idx = (idx + 1) % kHistorySize;
    historyWriteIdx.store (idx, std::memory_order_relaxed);
}

void LevelGuardAudioProcessor::getHistorySnapshot (std::array<HistoryPoint, kHistorySize>& dest) const noexcept
{
    const int writeIdx = historyWriteIdx.load (std::memory_order_relaxed);
    for (int i = 0; i < kHistorySize; ++i)
    {
        const int srcIdx = (writeIdx + i) % kHistorySize;
        dest[static_cast<size_t> (i)] = historyRing[static_cast<size_t> (srcIdx)];
    }
}

bool LevelGuardAudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* LevelGuardAudioProcessor::createEditor()
{
    return new LevelGuardAudioProcessorEditor (*this);
}

void LevelGuardAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void LevelGuardAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LevelGuardAudioProcessor();
}
