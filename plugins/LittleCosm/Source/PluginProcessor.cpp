#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
ChromaCosmAudioProcessor::ChromaCosmAudioProcessor()
    : AudioProcessor (BusesProperties()
                      .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    presetManager = std::make_unique<ChromaCosm::CosmPresetManager> (apvts);
    presetManager->updateLoadedSnapshot();
}

ChromaCosmAudioProcessor::~ChromaCosmAudioProcessor()
{
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout ChromaCosmAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // Global Order & Calibration
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "chromaOrder", "Routing Order",
        juce::StringArray {
            "CHAR > MOVE > DIFF > TEXT",
            "TEXT > CHAR > MOVE > DIFF",
            "DIFF > CHAR > MOVE > TEXT",
            "MOVE > DIFF > CHAR > TEXT",
            "CHAR > DIFF > MOVE > TEXT",
            "CHAR > MOVE > TEXT > DIFF",
            "MOVE > CHAR > DIFF > TEXT",
            "TEXT > DIFF > MOVE > CHAR"
        }, 0));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "chromaCalib", "Input Calibration",
        juce::StringArray { "LO-GAIN", "LINE", "HOT / INST", "HIGH HEADROOM" }, 1));

    // Module A: CHARACTER (Yellow / Ochre panel)
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "charType", "Character Mode",
        juce::StringArray { "OFF", "DRIVE", "SWEETEN", "FUZZ", "HOWL", "SWELL" }, 0));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "charTilt", "Character Tilt", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.50f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "charAmount", "Character Amount", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.00f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "charVol", "Character Effect Vol", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.75f));

    // Module B: MOVEMENT (Petrol Teal panel)
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "moveType", "Movement Mode",
        juce::StringArray { "OFF", "DOUBLER", "VIBRATO", "PHASER", "TREMOLO", "PITCH" }, 0));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "moveRate", "Movement Rate", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.35f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "moveAmount", "Movement Amount", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.00f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "moveDrift", "Movement Drift", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.25f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "moveVol", "Movement Effect Vol", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.75f));

    // Module C: DIFFUSION (Crimson Red panel)
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "diffType", "Diffusion Mode",
        juce::StringArray { "OFF", "CASCADE", "REELS", "SPACE", "COLLAGE", "REVERSE" }, 0));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "diffTime", "Diffusion Time", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.40f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "diffAmount", "Diffusion Amount", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.00f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "diffDrift", "Diffusion Drift", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.25f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "diffVol", "Diffusion Effect Vol", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.75f));

    // Module D: TEXTURE (Olive Slate panel)
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "textType", "Texture Mode",
        juce::StringArray { "OFF", "FILTER", "SQUASH", "CASSETTE", "BROKEN", "INTERFERENCE" }, 0));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "textTilt", "Texture Tilt/Freq", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.50f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "textAmount", "Texture Amount", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.00f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "textVol", "Texture Effect Vol", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.75f));

    // Master Controls
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "chromaMix", "Master Dry/Wet", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 1.00f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "globalTilt", "Master Tilt EQ", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.50f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "chromaLevel", "Master Output", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.75f));
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        "chromaBypass", "Master Bypass", false));
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        "chromaCapture", "Capture Looper", false));

    return { params.begin(), params.end() };
}

//==============================================================================
void ChromaCosmAudioProcessor::loadPreset (int index)
{
    if (presetManager != nullptr)
    {
        presetManager->loadPreset (index);
        pendingUiSync.store (true, std::memory_order_release);
    }
}

void ChromaCosmAudioProcessor::triggerTapTempo()
{
    double nowSec = juce::Time::getMillisecondCounterHiRes() * 0.001;
    double delta = nowSec - lastTapTimeSec;
    lastTapTimeSec = nowSec;

    if (delta > 0.18 && delta < 2.2)
    {
        double tappedBpm = juce::jlimit (40.0, 240.0, 60.0 / delta);
        manualTapBpm.store (tappedBpm);
        currentBpm.store (tappedBpm);
    }
}

void ChromaCosmAudioProcessor::getScopeData (std::array<float, 128>& outScope) const
{
    int w = scopeWriteIdx.load();
    for (int i = 0; i < 128; ++i)
        outScope[i] = scopeRing[(w + i) & 127];
}

const juce::String ChromaCosmAudioProcessor::getName() const { return JucePlugin_Name; }
bool ChromaCosmAudioProcessor::acceptsMidi() const  { return true; }
bool ChromaCosmAudioProcessor::producesMidi() const { return false; }
bool ChromaCosmAudioProcessor::isMidiEffect() const { return false; }
double ChromaCosmAudioProcessor::getTailLengthSeconds() const { return 3.0; }

int ChromaCosmAudioProcessor::getNumPrograms()
{
    return presetManager != nullptr ? juce::jmax (1, presetManager->getNumPresets()) : 1;
}
int ChromaCosmAudioProcessor::getCurrentProgram()
{
    return presetManager != nullptr ? presetManager->getCurrentIndex() : 0;
}
void ChromaCosmAudioProcessor::setCurrentProgram (int index) { loadPreset (index); }
const juce::String ChromaCosmAudioProcessor::getProgramName (int index)
{
    if (presetManager != nullptr && index >= 0 && index < presetManager->getNumPresets())
        return presetManager->getPresets()[static_cast<size_t> (index)].name;
    return {};
}
void ChromaCosmAudioProcessor::changeProgramName (int index, const juce::String& newName)
{
    if (presetManager != nullptr && index == presetManager->getCurrentIndex() && newName.trim().isNotEmpty())
    {
        presetManager->renameCurrentPreset (newName);
        pendingUiSync.store (true, std::memory_order_release);
    }
}

void ChromaCosmAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    setLatencySamples (0);
    chromaEngine.prepare (sampleRate, samplesPerBlock);
}

void ChromaCosmAudioProcessor::releaseResources() {}

bool ChromaCosmAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;

    return true;
}

void ChromaCosmAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int totalNumInputChannels  = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    for (int i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, numSamples);

    // Input meter
    float inPeak = 0.0f;
    for (int ch = 0; ch < totalNumInputChannels; ++ch)
        inPeak = juce::jmax (inPeak, buffer.getMagnitude (ch, 0, numSamples));
    inputMeter.store (0.75f * inputMeter.load() + 0.25f * inPeak);

    // DAW Tempo or manual Tap
    double bpm = 120.0;
    if (manualTapBpm.load() > 30.0)
    {
        bpm = manualTapBpm.load();
    }
    else if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
            if (auto hostBpm = pos->getBpm())
                if (*hostBpm > 20.0)
                    bpm = *hostBpm;
    }
    currentBpm.store (bpm);

    // Populate Chroma Console parameters
    ChromaCosm::ChromaEngine::Parameters cp;
    cp.routingPreset = static_cast<int> (apvts.getRawParameterValue ("chromaOrder")->load());
    cp.calibration   = static_cast<int> (apvts.getRawParameterValue ("chromaCalib")->load());

    cp.charType      = static_cast<int> (apvts.getRawParameterValue ("charType")->load());
    cp.charTilt      = apvts.getRawParameterValue ("charTilt")->load();
    cp.charAmount    = apvts.getRawParameterValue ("charAmount")->load();
    cp.charVol       = apvts.getRawParameterValue ("charVol")->load();

    cp.moveType      = static_cast<int> (apvts.getRawParameterValue ("moveType")->load());
    cp.moveRate      = apvts.getRawParameterValue ("moveRate")->load();
    cp.moveAmount    = apvts.getRawParameterValue ("moveAmount")->load();
    cp.moveDrift     = apvts.getRawParameterValue ("moveDrift")->load();
    cp.moveVol       = apvts.getRawParameterValue ("moveVol")->load();

    cp.diffType      = static_cast<int> (apvts.getRawParameterValue ("diffType")->load());
    cp.diffTime      = apvts.getRawParameterValue ("diffTime")->load();
    cp.diffAmount    = apvts.getRawParameterValue ("diffAmount")->load();
    cp.diffDrift     = apvts.getRawParameterValue ("diffDrift")->load();
    cp.diffVol       = apvts.getRawParameterValue ("diffVol")->load();

    cp.textType      = static_cast<int> (apvts.getRawParameterValue ("textType")->load());
    cp.textTilt      = apvts.getRawParameterValue ("textTilt")->load();
    cp.textAmount    = apvts.getRawParameterValue ("textAmount")->load();
    cp.textVol       = apvts.getRawParameterValue ("textVol")->load();

    cp.masterMix     = apvts.getRawParameterValue ("chromaMix")->load();
    cp.globalTilt    = apvts.getRawParameterValue ("globalTilt")->load();
    cp.outputLevel   = apvts.getRawParameterValue ("chromaLevel")->load();
    cp.bypass        = apvts.getRawParameterValue ("chromaBypass")->load() > 0.5f;
    cp.captureActive = apvts.getRawParameterValue ("chromaCapture")->load() > 0.5f;
    cp.bpm           = bpm;

    // Process Chroma Engine
    chromaEngine.processBlock (buffer, cp);

    // Output meter & oscilloscope update
    float outPeak = 0.0f;
    for (int ch = 0; ch < totalNumOutputChannels; ++ch)
        outPeak = juce::jmax (outPeak, buffer.getMagnitude (ch, 0, numSamples));
    outputMeter.store (0.75f * outputMeter.load() + 0.25f * outPeak);

    const float* outL = buffer.getReadPointer (0);
    int w = scopeWriteIdx.load();
    int step = juce::jmax (1, numSamples / 16);
    for (int s = 0; s < numSamples; s += step)
    {
        scopeRing[w] = outL[s];
        w = (w + 1) & 127;
    }
    scopeWriteIdx.store (w);
}

//==============================================================================
bool ChromaCosmAudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* ChromaCosmAudioProcessor::createEditor()
{
    return new ChromaCosmAudioProcessorEditor (*this);
}

//==============================================================================
void ChromaCosmAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    if (presetManager != nullptr)
        xml->setAttribute ("currentPresetName", presetManager->getCurrentPresetName());
    copyXmlToBinary (*xml, destData);
}

void ChromaCosmAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState.get() != nullptr && xmlState->hasTagName (apvts.state.getType()))
    {
        const juce::String savedName = xmlState->getStringAttribute ("currentPresetName", {});
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
        if (presetManager != nullptr)
        {
            if (savedName.isNotEmpty())
                presetManager->setCurrentPresetNameOnly (savedName);
            presetManager->updateLoadedSnapshot();
            pendingUiSync.store (true, std::memory_order_release);
        }
    }
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ChromaCosmAudioProcessor();
}
