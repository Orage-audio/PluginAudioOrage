#include "PluginProcessor.h"
#include "PluginEditor.h"

OrageUnmaskAudioProcessor::OrageUnmaskAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)
                        .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
}

OrageUnmaskAudioProcessor::~OrageUnmaskAudioProcessor()
{
}

juce::AudioProcessorValueTreeState::ParameterLayout OrageUnmaskAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "focus", 1 },
        "Profondita",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f),
        60.0f,
        juce::String(),
        juce::AudioProcessorParameter::genericParameter,
        [](float val, int) { return juce::String (juce::roundToInt (val)) + " %"; }));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "threshold", 1 },
        "Soglia",
        juce::NormalisableRange<float> (-48.0f, 0.0f, 0.5f),
        -24.0f,
        juce::String(),
        juce::AudioProcessorParameter::genericParameter,
        [](float val, int) { return juce::String (val, 1) + " dB"; }));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "release", 1 },
        "Rilascio",
        juce::NormalisableRange<float> (10.0f, 500.0f, 1.0f, 0.5f),
        45.0f,
        juce::String(),
        juce::AudioProcessorParameter::genericParameter,
        [](float val, int) { return juce::String (juce::roundToInt (val)) + " ms"; }));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "transientSafe", 1 },
        "Salva Attacchi",
        true));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "scHpFreq", 1 },
        "Filtro Sidechain",
        juce::NormalisableRange<float> (20.0f, 400.0f, 1.0f, 0.5f),
        80.0f,
        juce::String(),
        juce::AudioProcessorParameter::genericParameter,
        [](float val, int) { return juce::String (juce::roundToInt (val)) + " Hz"; }));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "bypass", 1 },
        "Bypass",
        false));

    return { params.begin(), params.end() };
}

const juce::String OrageUnmaskAudioProcessor::getName() const
{
    return "Orage Unmask";
}

bool OrageUnmaskAudioProcessor::acceptsMidi() const { return false; }
bool OrageUnmaskAudioProcessor::producesMidi() const { return false; }
bool OrageUnmaskAudioProcessor::isMidiEffect() const { return false; }
double OrageUnmaskAudioProcessor::getTailLengthSeconds() const { return 0.0; }

int OrageUnmaskAudioProcessor::getNumPrograms() { return 1; }
int OrageUnmaskAudioProcessor::getCurrentProgram() { return 0; }
void OrageUnmaskAudioProcessor::setCurrentProgram (int) {}
const juce::String OrageUnmaskAudioProcessor::getProgramName (int) { return "Default"; }
void OrageUnmaskAudioProcessor::changeProgramName (int, const juce::String&) {}

void OrageUnmaskAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    setLatencySamples (0);
    carverEngine.prepare (static_cast<float> (sampleRate), samplesPerBlock);
}

void OrageUnmaskAudioProcessor::releaseResources()
{
    carverEngine.reset();
}

bool OrageUnmaskAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    auto mainIn = layouts.getMainInputChannelSet();
    auto mainOut = layouts.getMainOutputChannelSet();

    if (mainIn != mainOut)
        return false;

    if (mainIn != juce::AudioChannelSet::mono() && mainIn != juce::AudioChannelSet::stereo())
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        auto scIn = layouts.getChannelSet (true, 1);
        if (scIn != juce::AudioChannelSet::disabled()
            && scIn != juce::AudioChannelSet::mono()
            && scIn != juce::AudioChannelSet::stereo())
            return false;
    }

    return true;
}

void OrageUnmaskAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    auto totalNumInputChannels  = getTotalNumInputChannels();
    auto totalNumOutputChannels = getTotalNumOutputChannels();

    for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    auto focusVal     = apvts.getRawParameterValue ("focus")->load();
    auto threshVal    = apvts.getRawParameterValue ("threshold")->load();
    auto relVal       = apvts.getRawParameterValue ("release")->load();
    auto transSafeVal = apvts.getRawParameterValue ("transientSafe")->load() > 0.5f;
    auto scHpVal      = apvts.getRawParameterValue ("scHpFreq")->load();
    auto bypassVal    = apvts.getRawParameterValue ("bypass")->load() > 0.5f;

    carverEngine.setParameters (focusVal, threshVal, relVal, transSafeVal, scHpVal, bypassVal);

    auto mainBuffer = getBusBuffer (buffer, true, 0);

    const float* const* scChannels = nullptr;
    int numScChannels = 0;

    if (getBusCount (true) > 1)
    {
        auto scBuffer = getBusBuffer (buffer, true, 1);
        numScChannels = scBuffer.getNumChannels();
        if (numScChannels > 0)
            scChannels = scBuffer.getArrayOfReadPointers();
    }

    carverEngine.process (mainBuffer.getArrayOfWritePointers(),
                          mainBuffer.getNumChannels(),
                          scChannels,
                          numScChannels,
                          buffer.getNumSamples());
}

bool OrageUnmaskAudioProcessor::hasEditor() const
{
    return true;
}

juce::AudioProcessorEditor* OrageUnmaskAudioProcessor::createEditor()
{
    return new OrageUnmaskAudioProcessorEditor (*this);
}

void OrageUnmaskAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void OrageUnmaskAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState.get() != nullptr)
    {
        if (xmlState->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new OrageUnmaskAudioProcessor();
}
