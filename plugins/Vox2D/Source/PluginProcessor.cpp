#include "PluginProcessor.h"
#include "PluginEditor.h"

Vox2DAudioProcessor::Vox2DAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)
                        .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    initPresets();
    setLatencySamples (0); // 0.0 ms Latency in BOTH Live FX and Capture-Warp VocAlign playback!
}

void Vox2DAudioProcessor::initPresets()
{
    // name,
    // modAlign, modTune, modFormant, modFilter, modDrive, modHarmony, modSpace, modDelay, modReverb,
    // alignAmt, autoPhase, tuneSpeed, tuneSmooth, robotMode, formant, filter, drive, harmony, space, delayMix, delayType, reverbMix, reverbType,
    // rootNote, scaleType, voicingMode, chorusMorph
    presets = {
        { "1. Voce Cantautorato (Plate + 1/4)",
          false, true, false, false, true, false, false, true, true,
          85.0f, true, 48.0f, 68.0f, false,  0.0f,  0.0f, 18.0f,  0.0f, 20.0f, 22.0f, 2, 28.0f, 1,
          0, 1, 0, false },

        { "2. Intima & Acustica (Studio Room)",
          false, true, false, false, true, false, false, false, true,
          85.0f, true, 38.0f, 78.0f, false,  0.0f,  0.0f, 14.0f,  0.0f, 15.0f, 16.0f, 0, 24.0f, 0,
          0, 0, 0, false },

        { "3. Pop Moderno & Ballad Hall",
          false, true, false, false, true, false, true,  true,  true,
          85.0f, true, 72.0f, 42.0f, false,  4.0f,  0.0f, 26.0f, 15.0f, 34.0f, 28.0f, 3, 36.0f, 3,
          0, 0, 0, false },

        { "4. Doppia Voce Allineata (Sidechain)",
          true,  true, false, false, true, false, true,  false, true,
          90.0f, true, 45.0f, 60.0f, false,  0.0f,  0.0f, 18.0f,  0.0f, 52.0f, 18.0f, 0, 22.0f, 1,
          0, 1, 0, false },

        { "5. Ritornello Corale (Chamber + Ping-Pong)",
          false, true, false, false, true, true,  true,  true,  true,
          85.0f, true, 58.0f, 52.0f, false,  4.0f,  0.0f, 24.0f, 52.0f, 58.0f, 32.0f, 3, 38.0f, 2,
          0, 0, 1, true },

        { "6. Megafono & Radio Lo-Fi (Slapback)",
          false, true, true,  true,  true, false, false, true,  true,
          85.0f, true, 44.0f, 50.0f, false, 14.0f, 76.0f, 54.0f,  0.0f, 22.0f, 34.0f, 0, 18.0f, 0,
          2, 1, 0, false },

        { "7. Voce Robotica / Hard-Tune Aggressivo",
          false, true, true,  false, true, true,  true,  true,  true,
          85.0f, true, 98.0f,  0.0f, true,  28.0f,  0.0f, 38.0f, 38.0f, 44.0f, 28.0f, 1, 26.0f, 1,
          2, 1, 4, false },

        { "8. Init (Tutto Spento / Neutro)",
          false, false, false, false, false, false, false, false, false,
          85.0f, true, 50.0f, 65.0f, false,  0.0f,  0.0f,  0.0f,  0.0f,  0.0f, 20.0f, 2, 24.0f, 1,
          0, 0, 0, false }
    };
}

const juce::String Vox2DAudioProcessor::getProgramName (int index)
{
    if (index >= 0 && index < static_cast<int> (presets.size()))
        return presets[static_cast<size_t> (index)].name;
    return "Default";
}

void Vox2DAudioProcessor::loadPreset (int index)
{
    if (index < 0 || index >= static_cast<int> (presets.size()))
        return;

    currentPresetIndex = index;
    const auto& p = presets[static_cast<size_t> (index)];

    auto setParam = [this] (const char* id, float plainVal)
    {
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (plainVal));
    };

    setParam ("MOD_ALIGN",        p.modAlign       ? 1.0f : 0.0f);
    setParam ("MOD_TUNE",         p.modTune        ? 1.0f : 0.0f);
    setParam ("MOD_FORMANT",      p.modFormant     ? 1.0f : 0.0f);
    setParam ("MOD_FILTER",       p.modFilter      ? 1.0f : 0.0f);
    setParam ("MOD_DRIVE",        p.modDrive       ? 1.0f : 0.0f);
    setParam ("MOD_HARMONY",      p.modHarmony     ? 1.0f : 0.0f);
    setParam ("MOD_SPACE",        p.modSpace       ? 1.0f : 0.0f);
    setParam ("MOD_DELAY",        p.modDelay       ? 1.0f : 0.0f);
    setParam ("MOD_REVERB",       p.modReverb      ? 1.0f : 0.0f);

    setParam ("ALIGN_AMOUNT",     p.alignAmount);
    setParam ("ALIGN_AUTO_PHASE", p.alignAutoPhase ? 1.0f : 0.0f);
    setParam ("TUNE_SPEED",       p.tuneSpeed);
    setParam ("TUNE_HUMANIZE",    p.tuneHumanize);
    setParam ("ROBOT_MODE",       p.robotMode      ? 1.0f : 0.0f);
    setParam ("FORMANT",          p.formant);
    setParam ("MEGAPHONE",        p.megaphone);
    setParam ("DRIVE",            p.drive);
    setParam ("HARMONY",          p.harmony);
    setParam ("STEREO_SPACE",     p.stereoSpace);
    setParam ("DELAY_MIX",        p.delayMix);
    setParam ("DELAY_TYPE",       static_cast<float> (p.delayType));
    setParam ("REVERB_MIX",       p.reverbMix);
    setParam ("REVERB_TYPE",      static_cast<float> (p.reverbType));
    setParam ("ROOT_NOTE",        static_cast<float> (p.rootNote));
    setParam ("SCALE_TYPE",       static_cast<float> (p.scaleType));
    setParam ("VOICING_MODE",     static_cast<float> (p.voicingMode));
    setParam ("CHORUS_MORPH",     p.chorusMorph    ? 1.0f : 0.0f);
}

juce::AudioProcessorValueTreeState::ParameterLayout Vox2DAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    auto pctFormat = [] (float v, int) { return juce::String (static_cast<int> (std::round (v))) + " %"; };
    auto signedPctFormat = [] (float v, int)
    {
        const int iv = static_cast<int> (std::round (v));
        return (iv > 0 ? "+" : "") + juce::String (iv) + " %";
    };

    // 9 Modular Power Switches
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "MOD_ALIGN", 1 },   "Allinea Sidechain On/Off", false));
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "MOD_TUNE", 1 },    "Intonazione On/Off", true));
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "MOD_FORMANT", 1 }, "Formante On/Off", false));
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "MOD_FILTER", 1 },  "Filtro Radio On/Off", false));
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "MOD_DRIVE", 1 },   "Saturazione On/Off", true));
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "MOD_HARMONY", 1 }, "Armonie On/Off", false));
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "MOD_SPACE", 1 },   "Stereo Doubler On/Off", false));
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "MOD_DELAY", 1 },   "Delay Vocale On/Off", true));
    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "MOD_REVERB", 1 },  "Riverbero Vocale On/Off", true));

    // Align Module
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "ALIGN_AMOUNT", 1 }, "Allineamento Sidechain",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 85.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (pctFormat)));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "ALIGN_AUTO_PHASE", 1 }, "Auto Fase 180", true));

    // Pitch & Auto-Tune Module
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "TUNE_SPEED", 1 }, "Velocita Intonazione",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 48.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (pctFormat)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "TUNE_HUMANIZE", 1 }, "Dolcezza Cambio Note",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 68.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (pctFormat)));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "ROBOT_MODE", 1 }, "Voce Robotica", false));

    // Formant, Filter, Drive, Harmony, Stereo, Delay, Reverb
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "FORMANT", 1 }, "Timbro Formante",
        juce::NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (signedPctFormat)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "MEGAPHONE", 1 }, "Filtro Radio / Megafono",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (pctFormat)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "DRIVE", 1 }, "Saturazione Valvola",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 18.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (pctFormat)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "HARMONY", 1 }, "Livello Armonie",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (pctFormat)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "STEREO_SPACE", 1 }, "Ampiezza Stereo Doubler",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 20.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (pctFormat)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "DELAY_MIX", 1 }, "Mix Delay Vocale",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 22.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (pctFormat)));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "DELAY_TYPE", 1 }, "Tipo Delay",
        juce::StringArray {
            "Tape Slap",
            "1/8 Sync",
            "1/4 Ballad",
            "Ping-Pong"
        }, 2));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "REVERB_MIX", 1 }, "Mix Riverbero Vocale",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 28.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction (pctFormat)));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "REVERB_TYPE", 1 }, "Tipo Riverbero",
        juce::StringArray {
            "Studio Room",
            "Vintage Plate",
            "Warm Chamber",
            "Concert Hall"
        }, 1));

    // Key, Scale, Voicing
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "ROOT_NOTE", 1 }, "Tonalita (Key)",
        juce::StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "SCALE_TYPE", 1 }, "Scala",
        juce::StringArray {
            "Maggiore",
            "Minore",
            "Cromatica",
            "Blocco MIDI"
        }, 1));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "VOICING_MODE", 1 }, "Accordo Armonie",
        juce::StringArray {
            "Duetto (+3a)",
            "Coro (3a + 5a)",
            "Ottava Bassa",
            "Ottave (-/+1)",
            "Quinte & Ottave"
        }, 0));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "CHORUS_MORPH", 1 }, "Apri Ritornello", false));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "BYPASS", 1 }, "Bypass", false));

    return { params.begin(), params.end() };
}

void Vox2DAudioProcessor::prepareToPlay (double sampleRate, int)
{
    const double safeSr = (sampleRate > 8000.0) ? sampleRate : 48000.0;
    vocalAligner.prepare (safeSr);
    engine.prepare (safeSr);
    fallbackSamplePos = 0;
    setLatencySamples (0);
}

void Vox2DAudioProcessor::releaseResources()
{
}

bool Vox2DAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    if (in != out && ! (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo()))
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void Vox2DAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0)
        return;

    auto mainIo = getBusBuffer (buffer, false, 0);
    const int mainInCh  = getChannelCountOfBus (true, 0);
    const int mainOutCh = mainIo.getNumChannels();

    for (int ch = mainInCh; ch < mainOutCh; ++ch)
        mainIo.clear (ch, 0, numSamples);

    if (mainInCh == 1 && mainOutCh > 1)
        mainIo.copyFrom (1, 0, mainIo, 0, 0, numSamples);

    juce::AudioBuffer<float> scBus;
    const juce::AudioBuffer<float>* scPtr = nullptr;
    if (getBusCount (true) > 1)
    {
        if (auto* bus = getBus (true, 1); bus != nullptr && bus->isEnabled())
        {
            scBus = getBusBuffer (buffer, true, 1);
            if (scBus.getNumChannels() > 0)
                scPtr = &scBus;
        }
    }

    for (const auto metadata : midiMessages)
        engine.handleMidiMessage (metadata.getMessage());

    // Read DAW Transport Timeline Position & Host BPM
    bool isPlaying = false;
    int64_t transportSamplePos = fallbackSamplePos;
    double hostBpm = 120.0;

    if (auto* ph = getPlayHead())
    {
        if (auto posInfo = ph->getPosition())
        {
            isPlaying = posInfo->getIsPlaying();
            if (auto tSamples = posInfo->getTimeInSamples())
                transportSamplePos = *tSamples;
            if (auto b = posInfo->getBpm())
                if (*b > 30.0 && *b < 300.0)
                    hostBpm = *b;
        }
    }
    else
    {
        isPlaying = true;
    }
    fallbackSamplePos += numSamples;

    // Measure input RMS level
    float inRms = mainIo.getRMSLevel (0, 0, numSamples);
    if (mainOutCh > 1)
        inRms = 0.5f * (inRms + mainIo.getRMSLevel (1, 0, numSamples));
    inLevelDbAtom.store (juce::Decibels::gainToDecibels (inRms, -60.0f), std::memory_order_relaxed);

    const bool isBypassed = apvts.getRawParameterValue ("BYPASS")->load() > 0.5f;

    Vox2D::Engine::Params p;
    p.modAlign       = apvts.getRawParameterValue ("MOD_ALIGN")->load() > 0.5f;
    p.modTune        = apvts.getRawParameterValue ("MOD_TUNE")->load() > 0.5f;
    p.modFormant     = apvts.getRawParameterValue ("MOD_FORMANT")->load() > 0.5f;
    p.modFilter      = apvts.getRawParameterValue ("MOD_FILTER")->load() > 0.5f;
    p.modDrive       = apvts.getRawParameterValue ("MOD_DRIVE")->load() > 0.5f;
    p.modHarmony     = apvts.getRawParameterValue ("MOD_HARMONY")->load() > 0.5f;
    p.modSpace       = apvts.getRawParameterValue ("MOD_SPACE")->load() > 0.5f;
    p.modDelay       = apvts.getRawParameterValue ("MOD_DELAY")->load() > 0.5f;
    p.modReverb      = apvts.getRawParameterValue ("MOD_REVERB")->load() > 0.5f;

    p.alignPct       = apvts.getRawParameterValue ("ALIGN_AMOUNT")->load();
    p.alignAutoPhase = apvts.getRawParameterValue ("ALIGN_AUTO_PHASE")->load() > 0.5f;
    p.tuneSpeedPct   = apvts.getRawParameterValue ("TUNE_SPEED")->load();
    p.tuneSmoothPct  = apvts.getRawParameterValue ("TUNE_HUMANIZE")->load();
    p.robotMode      = apvts.getRawParameterValue ("ROBOT_MODE")->load() > 0.5f;
    p.formantPct     = apvts.getRawParameterValue ("FORMANT")->load();
    p.filterPct      = apvts.getRawParameterValue ("MEGAPHONE")->load();
    p.drivePct       = apvts.getRawParameterValue ("DRIVE")->load();
    p.harmonyPct     = apvts.getRawParameterValue ("HARMONY")->load();
    p.spacePct       = apvts.getRawParameterValue ("STEREO_SPACE")->load();
    p.delayPct       = apvts.getRawParameterValue ("DELAY_MIX")->load();
    p.delayType      = static_cast<int> (apvts.getRawParameterValue ("DELAY_TYPE")->load());
    p.reverbPct      = apvts.getRawParameterValue ("REVERB_MIX")->load();
    p.reverbType     = static_cast<int> (apvts.getRawParameterValue ("REVERB_TYPE")->load());

    p.rootNote       = static_cast<int> (apvts.getRawParameterValue ("ROOT_NOTE")->load());
    p.scaleType      = static_cast<int> (apvts.getRawParameterValue ("SCALE_TYPE")->load());
    p.voicingMode    = static_cast<int> (apvts.getRawParameterValue ("VOICING_MODE")->load());
    p.chorusMorph    = apvts.getRawParameterValue ("CHORUS_MORPH")->load() > 0.5f;
    p.hostBpm        = hostBpm;

    // 1. VocAlign-style Sidechain Capture + DTW/WSOLA Synced Playback (0.0 ms latency!)
    vocalAligner.requestReprocessIfReady (p.alignPct * 0.01f, p.alignAutoPhase);
    vocalAligner.processBlock (mainIo, scPtr, p.modAlign && ! isBypassed, isPlaying, transportSamplePos);

    // 2. Remaining 8 Modular Vocal Effects (0.0 ms latency!)
    engine.setParameters (p);
    if (! isBypassed)
        engine.processBlock (mainIo);

    // Measure output RMS & stereo width
    float outRms = mainIo.getRMSLevel (0, 0, numSamples);
    if (mainOutCh > 1)
        outRms = 0.5f * (outRms + mainIo.getRMSLevel (1, 0, numSamples));
    outLevelDbAtom.store (juce::Decibels::gainToDecibels (outRms, -60.0f), std::memory_order_relaxed);

    if (mainOutCh > 1)
    {
        const float* l = mainIo.getReadPointer (0);
        const float* r = mainIo.getReadPointer (1);
        float midE = 1.0e-6f, sideE = 0.0f;
        for (int i = 0; i < numSamples; i += 2)
        {
            const float m = 0.5f * (l[i] + r[i]);
            const float s = 0.5f * (l[i] - r[i]);
            midE  += m * m;
            sideE += s * s;
        }
        const float rawWidth = juce::jlimit (0.05f, 1.0f, std::sqrt (sideE / midE));
        const float prevW    = stereoWidthAtom.load (std::memory_order_relaxed);
        stereoWidthAtom.store (0.75f * prevW + 0.25f * rawWidth, std::memory_order_relaxed);
    }

    detectedMidiAtom.store (engine.getDetectedMidiFloat(), std::memory_order_relaxed);
    targetMidiAtom.store   (engine.getTargetMidiNote(),    std::memory_order_relaxed);
    confidenceAtom.store   (engine.getVoicedConfidence(),  std::memory_order_relaxed);
    detectedHzAtom.store   (engine.getDetectedFreqHz(),    std::memory_order_relaxed);
}

void Vox2DAudioProcessor::pushHistoryFromUI() noexcept
{
    HistoryPoint pt;
    pt.inDb  = inLevelDbAtom.load (std::memory_order_relaxed);
    pt.outDb = outLevelDbAtom.load (std::memory_order_relaxed);

    const float detMidi = detectedMidiAtom.load (std::memory_order_relaxed);
    const int   tgtMidi = targetMidiAtom.load (std::memory_order_relaxed);
    const float conf    = confidenceAtom.load (std::memory_order_relaxed);
    pt.pitchCents  = (conf > 0.15f) ? juce::jlimit (-100.0f, 100.0f, (detMidi - static_cast<float> (tgtMidi)) * 100.0f) : 0.0f;
    pt.stereoWidth = stereoWidthAtom.load (std::memory_order_relaxed);

    const juce::SpinLock::ScopedLockType sl (historyLock);
    historyBuffer[static_cast<size_t> (historyWriteIdx)] = pt;
    historyWriteIdx = (historyWriteIdx + 1) % kHistorySize;
}

void Vox2DAudioProcessor::getHistorySnapshot (std::array<HistoryPoint, kHistorySize>& dest) const noexcept
{
    const juce::SpinLock::ScopedLockType sl (historyLock);
    for (int i = 0; i < kHistorySize; ++i)
    {
        const int idx = (historyWriteIdx + i) % kHistorySize;
        dest[static_cast<size_t> (i)] = historyBuffer[static_cast<size_t> (idx)];
    }
}

juce::String Vox2DAudioProcessor::midiNoteToName (int midiNote) noexcept
{
    static const char* kNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int n = juce::jlimit (24, 96, midiNote);
    const int oct = (n / 12) - 1;
    return juce::String (kNames[n % 12]) + juce::String (oct);
}

//==============================================================================
// Project State Persistence: APVTS XML + Compressed 16-bit GZIP VocAlign Capture!
//==============================================================================
void Vox2DAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::MemoryBlock xmlBlock;
    {
        auto state = apvts.copyState();
        std::unique_ptr<juce::XmlElement> xml (state.createXml());
        copyXmlToBinary (*xml, xmlBlock);
    }

    juce::MemoryOutputStream out (destData, false);
    out.write ("OVX2", 4);
    out.writeInt (static_cast<int> (xmlBlock.getSize()));
    out.write (xmlBlock.getData(), xmlBlock.getSize());

    // Append compressed VocAlign capture (if present) so Ableton .als saves aligned vocal!
    vocalAligner.saveCaptureToMemory (out);
}

void Vox2DAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 4)
        return;

    const char* bytes = static_cast<const char*> (data);
    if (bytes[0] == 'O' && bytes[1] == 'V' && bytes[2] == 'X' && bytes[3] == '2')
    {
        juce::MemoryInputStream in (data, static_cast<size_t> (sizeInBytes), false);
        in.skipNextBytes (4);
        const int xmlSize = in.readInt();
        if (xmlSize > 0 && xmlSize <= in.getNumBytesRemaining())
        {
            juce::MemoryBlock xmlBlock (static_cast<size_t> (xmlSize));
            in.read (xmlBlock.getData(), xmlSize);
            std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (xmlBlock.getData(), xmlSize));
            if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
                apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
        }

        const float alignAmt  = apvts.getRawParameterValue ("ALIGN_AMOUNT")->load() * 0.01f;
        const bool  autoPhase = apvts.getRawParameterValue ("ALIGN_AUTO_PHASE")->load() > 0.5f;
        vocalAligner.loadCaptureFromMemory (in, alignAmt, autoPhase);
        return;
    }

    // Legacy XML fallback for older saved sessions
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

juce::AudioProcessorEditor* Vox2DAudioProcessor::createEditor()
{
    return new Vox2DAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Vox2DAudioProcessor();
}
