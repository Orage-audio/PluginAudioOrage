#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace OrageCordaParams;

OrageCordaAudioProcessor::OrageCordaAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ORAGE_CORDA_STATE", createParameterLayout())
{
    pGuitarSection = apvts.getRawParameterValue (GUITAR_SECTION);
    pBypassAll     = apvts.getRawParameterValue (BYPASS_ALL);
    pOutGain       = apvts.getRawParameterValue (OUT_GAIN);

    pModEq         = apvts.getRawParameterValue (MOD_EQ);
    pWarmth        = apvts.getRawParameterValue (WARMTH);
    pEqHpf         = apvts.getRawParameterValue (EQ_HPF);
    pEqLowMid      = apvts.getRawParameterValue (EQ_LOWMID);
    pEqHighMid     = apvts.getRawParameterValue (EQ_HIGHMID);
    pEqAir         = apvts.getRawParameterValue (EQ_AIR);
    pEqSilkCab     = apvts.getRawParameterValue (EQ_SILK_CAB);

    pModComp       = apvts.getRawParameterValue (MOD_COMP);
    pCompThresh    = apvts.getRawParameterValue (COMP_THRESH);
    pCompAmount    = apvts.getRawParameterValue (COMP_AMOUNT);
    pCompAttack    = apvts.getRawParameterValue (COMP_ATTACK);
    pCompMix       = apvts.getRawParameterValue (COMP_MIX);

    pModWarp       = apvts.getRawParameterValue (MOD_WARP);
    pWarpGrid      = apvts.getRawParameterValue (WARP_GRID);
    pWarpStrength  = apvts.getRawParameterValue (WARP_STRENGTH);
    pWarpPocket    = apvts.getRawParameterValue (WARP_POCKET);
    pWarpSwing     = apvts.getRawParameterValue (WARP_SWING);
    pWarpSens      = apvts.getRawParameterValue (WARP_SENS);
    pWarpAbOrig    = apvts.getRawParameterValue (WARP_AB_ORIG);

    pModDelay      = apvts.getRawParameterValue (MOD_DELAY);
    pDelayType     = apvts.getRawParameterValue (DELAY_TYPE);
    pDelayMix      = apvts.getRawParameterValue (DELAY_MIX);
    pDelayFeedback = apvts.getRawParameterValue (DELAY_FEEDBACK);
    pDelayTone     = apvts.getRawParameterValue (DELAY_TONE);
    pDelayDuck     = apvts.getRawParameterValue (DELAY_DUCK);

    pModReverb     = apvts.getRawParameterValue (MOD_REVERB);
    pReverbType    = apvts.getRawParameterValue (REVERB_TYPE);
    pReverbMix     = apvts.getRawParameterValue (REVERB_MIX);
    pReverbDecay   = apvts.getRawParameterValue (REVERB_DECAY);
    pReverbPreDel  = apvts.getRawParameterValue (REVERB_PREDELAY);
    pReverbTone    = apvts.getRawParameterValue (REVERB_TONE);
}

OrageCordaAudioProcessor::~OrageCordaAudioProcessor() = default;

juce::AudioProcessorValueTreeState::ParameterLayout OrageCordaAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // Global
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        GUITAR_SECTION, "Sezione Chitarra", juce::StringArray { "Acustica", "Elettrica" }, 0));
    params.push_back (std::make_unique<juce::AudioParameterBool> (BYPASS_ALL, "Bypass", false));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        OUT_GAIN, "Uscita", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f));

    // Module 1: Preamp & EQ
    params.push_back (std::make_unique<juce::AudioParameterBool> (MOD_EQ, "Preamp & EQ", true));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        WARMTH, "Calore", juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 20.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        EQ_HPF, "Taglia Bassi", juce::NormalisableRange<float> (20.0f, 220.0f, 1.0f, 0.65f), 75.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        EQ_LOWMID, "Cassa / Corpo", juce::NormalisableRange<float> (-10.0f, 8.0f, 0.1f), -2.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        EQ_HIGHMID, "Presenza / Morso", juce::NormalisableRange<float> (-8.0f, 8.0f, 0.1f), 1.2f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        EQ_AIR, "Aria / Brillantezza", juce::NormalisableRange<float> (-6.0f, 10.0f, 0.1f), 2.4f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        EQ_SILK_CAB, "Seta Corde / Tono Cab", juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 32.0f));

    // Module 2: Compressor
    params.push_back (std::make_unique<juce::AudioParameterBool> (MOD_COMP, "Compressore", true));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        COMP_THRESH, "Soglia", juce::NormalisableRange<float> (-36.0f, 0.0f, 0.2f), -18.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        COMP_AMOUNT, "Intensita", juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 40.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        COMP_ATTACK, "Attacco", juce::NormalisableRange<float> (3.0f, 45.0f, 0.5f), 24.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        COMP_MIX, "Mix Parallelo", juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 80.0f));

    // Module 3: Timing & Human Warp
    params.push_back (std::make_unique<juce::AudioParameterBool> (MOD_WARP, "Timing & Warp", true));
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        WARP_GRID, "Griglia", juce::StringArray { "1/4", "1/8", "1/16", "1/8 Terzine" }, 1));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        WARP_STRENGTH, "Forza Warp", juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 55.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        WARP_POCKET, "Umanita Pocket", juce::NormalisableRange<float> (0.0f, 30.0f, 0.5f), 10.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        WARP_SWING, "Swing", juce::NormalisableRange<float> (0.0f, 50.0f, 0.5f), 0.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        WARP_SENS, "Sensibilita", juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 55.0f));
    params.push_back (std::make_unique<juce::AudioParameterBool> (WARP_AB_ORIG, "Confronto Originale", false));

    // Module 4: Delay
    params.push_back (std::make_unique<juce::AudioParameterBool> (MOD_DELAY, "Delay", true));
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        DELAY_TYPE, "Tipo Delay", juce::StringArray { "Nastro Slap", "1/8 Sync", "1/4 Caldo", "Stereo Aria" }, 2));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        DELAY_MIX, "Mix Delay", juce::NormalisableRange<float> (0.0f, 80.0f, 0.5f), 15.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        DELAY_FEEDBACK, "Ripetizioni", juce::NormalisableRange<float> (0.0f, 80.0f, 0.5f), 28.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        DELAY_TONE, "Tono Delay", juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 55.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        DELAY_DUCK, "Ducking", juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 48.0f));

    // Module 5: Reverb
    params.push_back (std::make_unique<juce::AudioParameterBool> (MOD_REVERB, "Riverbero", true));
    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        REVERB_TYPE, "Tipo Riverbero", juce::StringArray { "Stanza / Molla", "Plate Caldo", "Camera Studio", "Sala Intima" }, 0));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        REVERB_MIX, "Mix Riverbero", juce::NormalisableRange<float> (0.0f, 80.0f, 0.5f), 22.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        REVERB_DECAY, "Decadimento", juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 35.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        REVERB_PREDELAY, "Pre-Delay", juce::NormalisableRange<float> (0.0f, 90.0f, 0.5f), 22.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        REVERB_TONE, "Tono Riverbero", juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 58.0f));

    return { params.begin(), params.end() };
}

juce::StringArray OrageCordaAudioProcessor::getPresetNames()
{
    return {
        "1. Acustica Intima (Fingerpicking)",
        "2. Classica Mediterranea (Calda)",
        "3. Acustica Ritmica (Strumming)",
        "4. Acustica Sola (Voce e Chitarra)",
        "5. Elettrica Clean Blues-Jazz",
        "6. Elettrica Soul / Funky Pulita",
        "7. Elettrica Solista Cantabile",
        "8. Neutra / Init (Tutto Spento)"
    };
}

int OrageCordaAudioProcessor::getNumPrograms() { return getPresetNames().size(); }

const juce::String OrageCordaAudioProcessor::getProgramName (int index)
{
    const auto names = getPresetNames();
    if (juce::isPositiveAndBelow (index, names.size()))
        return names[index];
    return {};
}

void OrageCordaAudioProcessor::setParamDenorm (const char* paramId, float plainValue)
{
    if (auto* p = apvts.getParameter (paramId))
        p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
}

void OrageCordaAudioProcessor::loadPreset (int index)
{
    currentPresetIndex = juce::jlimit (0, getNumPrograms() - 1, index);
    setParamDenorm (BYPASS_ALL, 0.0f);
    setParamDenorm (WARP_AB_ORIG, 0.0f);
    setParamDenorm (OUT_GAIN, 0.0f);

    switch (currentPresetIndex)
    {
        case 0: // 1. Acustica Intima (MARO hortela / Fingerpicking)
            setParamDenorm (GUITAR_SECTION, 0.0f);
            setParamDenorm (MOD_EQ, 1.0f);
            setParamDenorm (WARMTH, 22.0f);
            setParamDenorm (EQ_HPF, 72.0f);
            setParamDenorm (EQ_LOWMID, -2.2f);
            setParamDenorm (EQ_HIGHMID, 1.2f);
            setParamDenorm (EQ_AIR, 2.6f);
            setParamDenorm (EQ_SILK_CAB, 34.0f);
            setParamDenorm (MOD_COMP, 1.0f);
            setParamDenorm (COMP_THRESH, -18.5f);
            setParamDenorm (COMP_AMOUNT, 38.0f);
            setParamDenorm (COMP_ATTACK, 26.0f);
            setParamDenorm (COMP_MIX, 78.0f);
            setParamDenorm (MOD_WARP, 1.0f);
            setParamDenorm (WARP_GRID, 1.0f);
            setParamDenorm (WARP_STRENGTH, 50.0f);
            setParamDenorm (WARP_POCKET, 12.0f);
            setParamDenorm (WARP_SWING, 0.0f);
            setParamDenorm (WARP_SENS, 58.0f);
            setParamDenorm (MOD_DELAY, 1.0f);
            setParamDenorm (DELAY_TYPE, 2.0f);
            setParamDenorm (DELAY_MIX, 13.0f);
            setParamDenorm (DELAY_FEEDBACK, 26.0f);
            setParamDenorm (DELAY_TONE, 52.0f);
            setParamDenorm (DELAY_DUCK, 55.0f);
            setParamDenorm (MOD_REVERB, 1.0f);
            setParamDenorm (REVERB_TYPE, 0.0f); // Stanza Legno
            setParamDenorm (REVERB_MIX, 22.0f);
            setParamDenorm (REVERB_DECAY, 34.0f);
            setParamDenorm (REVERB_PREDELAY, 24.0f);
            setParamDenorm (REVERB_TONE, 58.0f);
            break;

        case 1: // 2. Classica Mediterranea (Calda, stile Pino Daniele nylon)
            setParamDenorm (GUITAR_SECTION, 0.0f);
            setParamDenorm (MOD_EQ, 1.0f);
            setParamDenorm (WARMTH, 30.0f);
            setParamDenorm (EQ_HPF, 64.0f);
            setParamDenorm (EQ_LOWMID, -1.2f);
            setParamDenorm (EQ_HIGHMID, 1.8f);
            setParamDenorm (EQ_AIR, 1.8f);
            setParamDenorm (EQ_SILK_CAB, 40.0f);
            setParamDenorm (MOD_COMP, 1.0f);
            setParamDenorm (COMP_THRESH, -17.0f);
            setParamDenorm (COMP_AMOUNT, 44.0f);
            setParamDenorm (COMP_ATTACK, 24.0f);
            setParamDenorm (COMP_MIX, 82.0f);
            setParamDenorm (MOD_WARP, 1.0f);
            setParamDenorm (WARP_GRID, 1.0f);
            setParamDenorm (WARP_STRENGTH, 45.0f);
            setParamDenorm (WARP_POCKET, 14.0f);
            setParamDenorm (WARP_SWING, 8.0f);
            setParamDenorm (WARP_SENS, 55.0f);
            setParamDenorm (MOD_DELAY, 1.0f);
            setParamDenorm (DELAY_TYPE, 0.0f); // Nastro Slap
            setParamDenorm (DELAY_MIX, 12.0f);
            setParamDenorm (DELAY_FEEDBACK, 16.0f);
            setParamDenorm (DELAY_TONE, 46.0f);
            setParamDenorm (DELAY_DUCK, 40.0f);
            setParamDenorm (MOD_REVERB, 1.0f);
            setParamDenorm (REVERB_TYPE, 1.0f); // Plate Caldo
            setParamDenorm (REVERB_MIX, 24.0f);
            setParamDenorm (REVERB_DECAY, 44.0f);
            setParamDenorm (REVERB_PREDELAY, 28.0f);
            setParamDenorm (REVERB_TONE, 50.0f);
            break;

        case 2: // 3. Acustica Ritmica (Strumming Aperto)
            setParamDenorm (GUITAR_SECTION, 0.0f);
            setParamDenorm (MOD_EQ, 1.0f);
            setParamDenorm (WARMTH, 18.0f);
            setParamDenorm (EQ_HPF, 96.0f);
            setParamDenorm (EQ_LOWMID, -3.5f);
            setParamDenorm (EQ_HIGHMID, 1.6f);
            setParamDenorm (EQ_AIR, 3.2f);
            setParamDenorm (EQ_SILK_CAB, 45.0f);
            setParamDenorm (MOD_COMP, 1.0f);
            setParamDenorm (COMP_THRESH, -21.0f);
            setParamDenorm (COMP_AMOUNT, 56.0f);
            setParamDenorm (COMP_ATTACK, 16.0f);
            setParamDenorm (COMP_MIX, 72.0f);
            setParamDenorm (MOD_WARP, 1.0f);
            setParamDenorm (WARP_GRID, 2.0f); // 1/16
            setParamDenorm (WARP_STRENGTH, 65.0f);
            setParamDenorm (WARP_POCKET, 8.0f);
            setParamDenorm (WARP_SWING, 0.0f);
            setParamDenorm (WARP_SENS, 62.0f);
            setParamDenorm (MOD_DELAY, 0.0f);
            setParamDenorm (DELAY_MIX, 10.0f);
            setParamDenorm (MOD_REVERB, 1.0f);
            setParamDenorm (REVERB_TYPE, 0.0f);
            setParamDenorm (REVERB_MIX, 15.0f);
            setParamDenorm (REVERB_DECAY, 24.0f);
            setParamDenorm (REVERB_PREDELAY, 16.0f);
            setParamDenorm (REVERB_TONE, 60.0f);
            break;

        case 3: // 4. Acustica Sola (Voce e Chitarra)
            setParamDenorm (GUITAR_SECTION, 0.0f);
            setParamDenorm (MOD_EQ, 1.0f);
            setParamDenorm (WARMTH, 26.0f);
            setParamDenorm (EQ_HPF, 58.0f);
            setParamDenorm (EQ_LOWMID, -0.8f);
            setParamDenorm (EQ_HIGHMID, 0.8f);
            setParamDenorm (EQ_AIR, 3.0f);
            setParamDenorm (EQ_SILK_CAB, 30.0f);
            setParamDenorm (MOD_COMP, 1.0f);
            setParamDenorm (COMP_THRESH, -16.5f);
            setParamDenorm (COMP_AMOUNT, 34.0f);
            setParamDenorm (COMP_ATTACK, 28.0f);
            setParamDenorm (COMP_MIX, 70.0f);
            setParamDenorm (MOD_WARP, 1.0f);
            setParamDenorm (WARP_GRID, 1.0f);
            setParamDenorm (WARP_STRENGTH, 35.0f);
            setParamDenorm (WARP_POCKET, 15.0f);
            setParamDenorm (WARP_SWING, 0.0f);
            setParamDenorm (MOD_DELAY, 1.0f);
            setParamDenorm (DELAY_TYPE, 3.0f); // Stereo Aria
            setParamDenorm (DELAY_MIX, 18.0f);
            setParamDenorm (DELAY_FEEDBACK, 30.0f);
            setParamDenorm (DELAY_TONE, 58.0f);
            setParamDenorm (DELAY_DUCK, 62.0f);
            setParamDenorm (MOD_REVERB, 1.0f);
            setParamDenorm (REVERB_TYPE, 2.0f); // Camera Studio
            setParamDenorm (REVERB_MIX, 30.0f);
            setParamDenorm (REVERB_DECAY, 52.0f);
            setParamDenorm (REVERB_PREDELAY, 32.0f);
            setParamDenorm (REVERB_TONE, 62.0f);
            break;

        case 4: // 5. Elettrica Clean Blues-Jazz (Pino Daniele clean)
            setParamDenorm (GUITAR_SECTION, 1.0f);
            setParamDenorm (MOD_EQ, 1.0f);
            setParamDenorm (WARMTH, 28.0f);
            setParamDenorm (EQ_HPF, 88.0f);
            setParamDenorm (EQ_LOWMID, 2.0f);
            setParamDenorm (EQ_HIGHMID, 1.0f);
            setParamDenorm (EQ_AIR, 0.8f);
            setParamDenorm (EQ_SILK_CAB, 44.0f); // Tono Cab caldo
            setParamDenorm (MOD_COMP, 1.0f);
            setParamDenorm (COMP_THRESH, -19.0f);
            setParamDenorm (COMP_AMOUNT, 48.0f);
            setParamDenorm (COMP_ATTACK, 14.0f);
            setParamDenorm (COMP_MIX, 84.0f);
            setParamDenorm (MOD_WARP, 1.0f);
            setParamDenorm (WARP_GRID, 1.0f);
            setParamDenorm (WARP_STRENGTH, 50.0f);
            setParamDenorm (WARP_POCKET, 12.0f);
            setParamDenorm (WARP_SWING, 14.0f);
            setParamDenorm (MOD_DELAY, 1.0f);
            setParamDenorm (DELAY_TYPE, 2.0f); // 1/4 Blues-Jazz
            setParamDenorm (DELAY_MIX, 18.0f);
            setParamDenorm (DELAY_FEEDBACK, 30.0f);
            setParamDenorm (DELAY_TONE, 44.0f);
            setParamDenorm (DELAY_DUCK, 52.0f);
            setParamDenorm (MOD_REVERB, 1.0f);
            setParamDenorm (REVERB_TYPE, 0.0f); // Molla Vintage
            setParamDenorm (REVERB_MIX, 24.0f);
            setParamDenorm (REVERB_DECAY, 42.0f);
            setParamDenorm (REVERB_PREDELAY, 18.0f);
            setParamDenorm (REVERB_TONE, 52.0f);
            break;

        case 5: // 6. Elettrica Soul / Funky Pulita
            setParamDenorm (GUITAR_SECTION, 1.0f);
            setParamDenorm (MOD_EQ, 1.0f);
            setParamDenorm (WARMTH, 16.0f);
            setParamDenorm (EQ_HPF, 112.0f);
            setParamDenorm (EQ_LOWMID, -1.0f);
            setParamDenorm (EQ_HIGHMID, 2.2f);
            setParamDenorm (EQ_AIR, 2.4f);
            setParamDenorm (EQ_SILK_CAB, 24.0f);
            setParamDenorm (MOD_COMP, 1.0f);
            setParamDenorm (COMP_THRESH, -22.5f);
            setParamDenorm (COMP_AMOUNT, 64.0f);
            setParamDenorm (COMP_ATTACK, 9.0f);
            setParamDenorm (COMP_MIX, 88.0f);
            setParamDenorm (MOD_WARP, 1.0f);
            setParamDenorm (WARP_GRID, 2.0f); // 1/16
            setParamDenorm (WARP_STRENGTH, 68.0f);
            setParamDenorm (WARP_POCKET, 8.0f);
            setParamDenorm (WARP_SWING, 10.0f);
            setParamDenorm (MOD_DELAY, 1.0f);
            setParamDenorm (DELAY_TYPE, 0.0f); // Nastro Slap
            setParamDenorm (DELAY_MIX, 15.0f);
            setParamDenorm (DELAY_FEEDBACK, 18.0f);
            setParamDenorm (DELAY_TONE, 56.0f);
            setParamDenorm (DELAY_DUCK, 38.0f);
            setParamDenorm (MOD_REVERB, 1.0f);
            setParamDenorm (REVERB_TYPE, 2.0f); // Stanza Studio
            setParamDenorm (REVERB_MIX, 16.0f);
            setParamDenorm (REVERB_DECAY, 26.0f);
            setParamDenorm (REVERB_PREDELAY, 14.0f);
            setParamDenorm (REVERB_TONE, 58.0f);
            break;

        case 6: // 7. Elettrica Solista Cantabile (Edge-of-Breakup)
            setParamDenorm (GUITAR_SECTION, 1.0f);
            setParamDenorm (MOD_EQ, 1.0f);
            setParamDenorm (WARMTH, 52.0f);
            setParamDenorm (EQ_HPF, 95.0f);
            setParamDenorm (EQ_LOWMID, 2.4f);
            setParamDenorm (EQ_HIGHMID, 2.0f);
            setParamDenorm (EQ_AIR, 0.4f);
            setParamDenorm (EQ_SILK_CAB, 56.0f);
            setParamDenorm (MOD_COMP, 1.0f);
            setParamDenorm (COMP_THRESH, -21.0f);
            setParamDenorm (COMP_AMOUNT, 58.0f);
            setParamDenorm (COMP_ATTACK, 11.0f);
            setParamDenorm (COMP_MIX, 90.0f);
            setParamDenorm (MOD_WARP, 1.0f);
            setParamDenorm (WARP_GRID, 1.0f);
            setParamDenorm (WARP_STRENGTH, 40.0f);
            setParamDenorm (WARP_POCKET, 14.0f);
            setParamDenorm (WARP_SWING, 0.0f);
            setParamDenorm (MOD_DELAY, 1.0f);
            setParamDenorm (DELAY_TYPE, 1.0f); // 1/8 Puntato
            setParamDenorm (DELAY_MIX, 22.0f);
            setParamDenorm (DELAY_FEEDBACK, 36.0f);
            setParamDenorm (DELAY_TONE, 42.0f);
            setParamDenorm (DELAY_DUCK, 60.0f);
            setParamDenorm (MOD_REVERB, 1.0f);
            setParamDenorm (REVERB_TYPE, 1.0f); // Plate Caldo
            setParamDenorm (REVERB_MIX, 26.0f);
            setParamDenorm (REVERB_DECAY, 54.0f);
            setParamDenorm (REVERB_PREDELAY, 30.0f);
            setParamDenorm (REVERB_TONE, 48.0f);
            break;

        default: // 8. Neutra / Init
            setParamDenorm (GUITAR_SECTION, 0.0f);
            setParamDenorm (MOD_EQ, 0.0f);
            setParamDenorm (WARMTH, 0.0f);
            setParamDenorm (EQ_HPF, 20.0f);
            setParamDenorm (EQ_LOWMID, 0.0f);
            setParamDenorm (EQ_HIGHMID, 0.0f);
            setParamDenorm (EQ_AIR, 0.0f);
            setParamDenorm (EQ_SILK_CAB, 0.0f);
            setParamDenorm (MOD_COMP, 0.0f);
            setParamDenorm (COMP_THRESH, -18.0f);
            setParamDenorm (COMP_AMOUNT, 0.0f);
            setParamDenorm (COMP_ATTACK, 20.0f);
            setParamDenorm (COMP_MIX, 100.0f);
            setParamDenorm (MOD_WARP, 0.0f);
            setParamDenorm (MOD_DELAY, 0.0f);
            setParamDenorm (MOD_REVERB, 0.0f);
            break;
    }
}

void OrageCordaAudioProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = (sampleRate > 8000.0) ? sampleRate : 48000.0;
    channelEngine.prepare (currentSampleRate);
    warpEngine.prepare (currentSampleRate);
}

void OrageCordaAudioProcessor::releaseResources() {}

#ifndef JucePlugin_PreferredChannelConfigurations
bool OrageCordaAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto outSet = layouts.getMainOutputChannelSet();
    if (outSet != juce::AudioChannelSet::mono() && outSet != juce::AudioChannelSet::stereo())
        return false;

    const auto inSet = layouts.getMainInputChannelSet();
    if (inSet != juce::AudioChannelSet::mono() && inSet != juce::AudioChannelSet::stereo())
        return false;

    return true;
}
#endif

OrageCordaDSP::ChannelParams OrageCordaAudioProcessor::buildChannelParamsSnapshot (double bpm) const noexcept
{
    OrageCordaDSP::ChannelParams p;
    p.guitarSection = static_cast<int> (std::round (pGuitarSection->load (std::memory_order_relaxed)));
    p.bypassAll     = (pBypassAll->load (std::memory_order_relaxed) >= 0.5f);
    p.outGainDb     = pOutGain->load (std::memory_order_relaxed);

    p.eqOn          = (pModEq->load (std::memory_order_relaxed) >= 0.5f);
    p.warmth        = pWarmth->load (std::memory_order_relaxed) * 0.01f;
    p.hpfHz         = pEqHpf->load (std::memory_order_relaxed);
    p.lowMidDb      = pEqLowMid->load (std::memory_order_relaxed);
    p.highMidDb     = pEqHighMid->load (std::memory_order_relaxed);
    p.airDb         = pEqAir->load (std::memory_order_relaxed);
    p.silkOrCab     = pEqSilkCab->load (std::memory_order_relaxed) * 0.01f;

    p.compOn        = (pModComp->load (std::memory_order_relaxed) >= 0.5f);
    p.compThreshDb  = pCompThresh->load (std::memory_order_relaxed);
    p.compAmount    = pCompAmount->load (std::memory_order_relaxed) * 0.01f;
    p.compAttackMs  = pCompAttack->load (std::memory_order_relaxed);
    p.compMix       = pCompMix->load (std::memory_order_relaxed) * 0.01f;

    p.delayOn       = (pModDelay->load (std::memory_order_relaxed) >= 0.5f);
    p.delayType     = static_cast<int> (std::round (pDelayType->load (std::memory_order_relaxed)));
    p.delayMix      = pDelayMix->load (std::memory_order_relaxed) * 0.01f;
    p.delayFeedback = pDelayFeedback->load (std::memory_order_relaxed) * 0.01f;
    p.delayTone     = pDelayTone->load (std::memory_order_relaxed) * 0.01f;
    p.delayDuck     = pDelayDuck->load (std::memory_order_relaxed) * 0.01f;

    p.reverbOn      = (pModReverb->load (std::memory_order_relaxed) >= 0.5f);
    p.reverbType    = static_cast<int> (std::round (pReverbType->load (std::memory_order_relaxed)));
    p.reverbMix     = pReverbMix->load (std::memory_order_relaxed) * 0.01f;
    p.reverbDecay   = pReverbDecay->load (std::memory_order_relaxed) * 0.01f;
    p.reverbPreDel  = pReverbPreDel->load (std::memory_order_relaxed);
    p.reverbTone    = pReverbTone->load (std::memory_order_relaxed) * 0.01f;

    p.hostBpm       = bpm;
    return p;
}

OrageCordaDSP::GuitarWarpEngine::WarpParams OrageCordaAudioProcessor::buildWarpParamsSnapshot() const noexcept
{
    OrageCordaDSP::GuitarWarpEngine::WarpParams wp;
    wp.moduleOn      = (pModWarp->load (std::memory_order_relaxed) >= 0.5f);
    wp.gridDivision  = static_cast<int> (std::round (pWarpGrid->load (std::memory_order_relaxed)));
    wp.warpStrength  = pWarpStrength->load (std::memory_order_relaxed) * 0.01f;
    wp.humanPocketMs = pWarpPocket->load (std::memory_order_relaxed);
    wp.swingAmount   = pWarpSwing->load (std::memory_order_relaxed) * 0.01f;
    wp.sensitivity   = pWarpSens->load (std::memory_order_relaxed) * 0.01f;
    wp.compareOrig   = (pWarpAbOrig->load (std::memory_order_relaxed) >= 0.5f);
    return wp;
}

void OrageCordaAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalNumInputChannels  = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();
    for (int i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    if (buffer.getNumSamples() <= 0 || buffer.getNumChannels() <= 0)
        return;

    // Extract DAW transport (BPM, PPQ, exact sample position)
    bool isPlaying = false;
    int64_t timeInSamples = 0;
    double ppqPos = 0.0;
    double bpm = 96.0;

    if (auto* ph = getPlayHead())
    {
        if (const auto pos = ph->getPosition())
        {
            isPlaying = pos->getIsPlaying();
            if (const auto tSamp = pos->getTimeInSamples())
                timeInSamples = *tSamp;
            if (const auto ppq = pos->getPpqPosition())
                ppqPos = *ppq;
            if (const auto b = pos->getBpm())
                if (*b > 20.0 && *b < 300.0)
                    bpm = *b;
        }
    }
    lastHostBpmAtom.store (bpm, std::memory_order_relaxed);

    const auto chParams   = buildChannelParamsSnapshot (bpm);
    const auto warpParams = buildWarpParamsSnapshot();

    // Signal flow:
    // 1. Timing & Human Warp (works on clean dry guitar transients BEFORE reverb/delay tails!)
    if (! chParams.bypassAll)
        warpEngine.processBlock (buffer, warpParams, isPlaying, timeInSamples, ppqPos, bpm);

    // 2. Guitar Channel Strip: Preamp -> Voiced EQ -> Opto/FET Comp -> Delay -> Reverb -> Out
    channelEngine.processChannelBlock (buffer, chParams);
}

juce::AudioProcessorEditor* OrageCordaAudioProcessor::createEditor()
{
    return new OrageCordaAudioProcessorEditor (*this);
}

//==============================================================================
// State Persistence (APVTS XML + Captured Warped Guitar PCM+GZIP!)
//==============================================================================
static constexpr uint32_t kCordaStateMagic = 0x4F524344; // "ORCD"

void OrageCordaAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::MemoryOutputStream out (destData, false);
    out.writeInt (static_cast<int> (kCordaStateMagic));
    out.writeInt (1); // version

    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    juce::MemoryBlock xmlBlock;
    copyXmlToBinary (*xml, xmlBlock);

    out.writeInt (static_cast<int> (xmlBlock.getSize()));
    out.write (xmlBlock.getData(), xmlBlock.getSize());

    warpEngine.saveCaptureToMemory (out);
}

void OrageCordaAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 8)
        return;

    juce::MemoryInputStream in (data, static_cast<size_t> (sizeInBytes), false);
    const uint32_t magic = static_cast<uint32_t> (in.readInt());
    if (magic == kCordaStateMagic)
    {
        const int version = in.readInt();
        juce::ignoreUnused (version);

        const int xmlSize = in.readInt();
        if (xmlSize > 0 && xmlSize <= in.getNumBytesRemaining())
        {
            juce::MemoryBlock xmlBlock (static_cast<size_t> (xmlSize));
            in.read (xmlBlock.getData(), xmlSize);
            if (auto xml = getXmlFromBinary (xmlBlock.getData(), xmlSize))
                if (xml->hasTagName (apvts.state.getType()))
                    apvts.replaceState (juce::ValueTree::fromXml (*xml));
        }

        warpEngine.loadCaptureFromMemory (in, buildWarpParamsSnapshot());
    }
    else
    {
        if (auto xml = getXmlFromBinary (data, sizeInBytes))
            if (xml->hasTagName (apvts.state.getType()))
                apvts.replaceState (juce::ValueTree::fromXml (*xml));
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new OrageCordaAudioProcessor();
}
