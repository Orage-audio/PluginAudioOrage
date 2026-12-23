#include "PluginProcessor.h"
#include "PluginEditor.h"

DrumForgeAudioProcessor::DrumForgeAudioProcessor()
    : AudioProcessor (BusesProperties()
                      .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    activeNotes.reserve (64);
    pendingSubTriggers.reserve (128);

    // Initialize 4 Dedicated Drum Lanes
    static const DrumForge::DrumRole kDefaultRoles[DrumForge::kNumTracks] = {
        DrumForge::DrumRole::KickSub,
        DrumForge::DrumRole::SnareRim,
        DrumForge::DrumRole::HatsCymbal,
        DrumForge::DrumRole::PercFoley
    };
    static const char* kDefaultNames[DrumForge::kNumTracks] = {
        "LANE 1 : KICK & SUB",
        "LANE 2 : SNARE & RIM",
        "LANE 3 : HATS & RIDE",
        "LANE 4 : PERC & FOLEY"
    };
    static const uint32_t kDefaultSeeds[DrumForge::kNumTracks] = { 101, 202, 303, 404 };

    for (int t = 0; t < DrumForge::kNumTracks; ++t)
    {
        auto& trk = tracks[static_cast<size_t>(t)];
        trk.midiChannel  = 1;
        trk.role         = kDefaultRoles[t];
        trk.artist       = DrumForge::ArtistStyle::Masego;
        trk.baseMidiNote = DrumForge::getDefaultBaseMidiNoteForRole (trk.role);
        trk.name         = kDefaultNames[t];
        trk.muted        = false;
        trk.complexity   = 65.0f;
        trk.swing        = DrumForge::getArtistDefaultSwing (trk.artist);
        trk.humanize     = DrumForge::getArtistDefaultHumanize (trk.artist);
        trk.numSteps     = 16;
        trk.seed         = kDefaultSeeds[t];

        DrumForge::ArtistDrumGenerator::GenerationParams gp;
        gp.artist     = trk.artist;
        gp.role       = trk.role;
        gp.complexity = trk.complexity;
        gp.numSteps   = trk.numSteps;
        DrumForge::ArtistDrumGenerator::generatePattern (trk.pattern, gp, trk.seed);
    }

    // Hardware Serial Desk Controller Callbacks
    hardwareSerial.onGenerateTrigger = [this](int track)
    {
        if (track >= 0 && track < DrumForge::kNumTracks)
            juce::MessageManager::callAsync ([this, track] { triggerGenerateTrack (track, true); });
    };
    hardwareSerial.onSaveTrigger = [this](int track)
    {
        if (track >= 0 && track < DrumForge::kNumTracks)
            juce::MessageManager::callAsync ([this, track] { triggerSaveTrackSnapshot (track); });
    };
    hardwareSerial.onRecallTrigger = [this](int track)
    {
        if (track >= 0 && track < DrumForge::kNumTracks)
            juce::MessageManager::callAsync ([this, track] { triggerRecallTrackSnapshot (track); });
    };
    hardwareSerial.onMutateTrigger = [this](int track)
    {
        if (track >= 0 && track < DrumForge::kNumTracks)
            juce::MessageManager::callAsync ([this, track] { triggerRecallTrackSnapshot (track); });
    };

    for (int t = 0; t < DrumForge::kNumTracks; ++t)
    {
        const juce::String pfx = "t" + juce::String (t) + "_";
        apvts.addParameterListener (pfx + "complexity", this);
        apvts.addParameterListener (pfx + "swing", this);
        apvts.addParameterListener (pfx + "humanize", this);
        apvts.addParameterListener (pfx + "baseNote", this);
        apvts.addParameterListener (pfx + "artist", this);
        apvts.addParameterListener (pfx + "role", this);
        apvts.addParameterListener (pfx + "numSteps", this);
    }

    hardwareSerial.startAutoConnect();
    updatePlaybackSnapshot();
}

DrumForgeAudioProcessor::~DrumForgeAudioProcessor()
{
    for (int t = 0; t < DrumForge::kNumTracks; ++t)
    {
        const juce::String pfx = "t" + juce::String (t) + "_";
        apvts.removeParameterListener (pfx + "complexity", this);
        apvts.removeParameterListener (pfx + "swing", this);
        apvts.removeParameterListener (pfx + "humanize", this);
        apvts.removeParameterListener (pfx + "baseNote", this);
        apvts.removeParameterListener (pfx + "artist", this);
        apvts.removeParameterListener (pfx + "role", this);
        apvts.removeParameterListener (pfx + "numSteps", this);
    }
    hardwareSerial.stopAutoConnect();
}

juce::AudioProcessorValueTreeState::ParameterLayout DrumForgeAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    const juce::StringArray artistNames {
        "Masego (TrapHouseJazz)",
        "FKJ (Neo-Soul Live Loop)",
        "Bonobo (Organic Downtempo)",
        "Kiasmos (Hypnotic Pulse)",
        "Fisher (Tech House)",
        "Burial (Untrue 2-Step)",
        "Classic 909 (Chicago House)",
        "UK Garage (Club 2-Step)"
    };

    const juce::StringArray mapModeNames {
        "Ableton Drum Rack",
        "General MIDI Kit",
        "4-Pad Direct Note",
        "Volca Sample 2 (Multi)",
        "Volca Sample 2 (Single)"
    };

    const juce::StringArray roleNames {
        "Kick & Sub",
        "Snare & Rim",
        "Hats & Ride",
        "Perc & Foley"
    };

    const juce::StringArray stepChoiceNames { "4", "8", "16", "32" };

    // Global Parameters
    params.push_back (std::make_unique<juce::AudioParameterChoice> ("masterArtist", "Master Artist Style", artistNames, 0));
    params.push_back (std::make_unique<juce::AudioParameterChoice> ("drumMapMode",  "Drum Map Mode",       mapModeNames, 0));
    params.push_back (std::make_unique<juce::AudioParameterBool>   ("evolve8Bar",   "8-Bar Evolve & Fills", true));
    params.push_back (std::make_unique<juce::AudioParameterBool>   ("autoPlay",     "Free Run Audition",   false));
    params.push_back (std::make_unique<juce::AudioParameterBool>   ("previewDrums", "Preview Drum Synth",  true));
    params.push_back (std::make_unique<juce::AudioParameterInt>    ("tempoRatio",   "Global Tempo Ratio",  0, 10, 5));

    // Per-Lane Parameters (t0_ .. t3_)
    static const int kDefaultBaseNotes[DrumForge::kNumTracks] = { 36, 38, 42, 47 };

    for (int t = 0; t < DrumForge::kNumTracks; ++t)
    {
        const juce::String pfx = "t" + juce::String (t) + "_";
        const juce::String lbl = "Lane " + juce::String (t + 1) + " ";

        params.push_back (std::make_unique<juce::AudioParameterBool>   (pfx + "muted",       lbl + "Mute",        false));
        params.push_back (std::make_unique<juce::AudioParameterChoice> (pfx + "artist",      lbl + "Artist",      artistNames, 0));
        params.push_back (std::make_unique<juce::AudioParameterChoice> (pfx + "role",        lbl + "Drum Role",   roleNames, t));
        params.push_back (std::make_unique<juce::AudioParameterChoice> (pfx + "numSteps",    lbl + "Steps",       stepChoiceNames, 2)); // 16
        params.push_back (std::make_unique<juce::AudioParameterFloat>  (pfx + "complexity",  lbl + "Complexity",
                          juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 65.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat>  (pfx + "swing",       lbl + "Swing",
                          juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 54.0f));
        params.push_back (std::make_unique<juce::AudioParameterFloat>  (pfx + "humanize",    lbl + "Human Pocket",
                          juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 68.0f));
        params.push_back (std::make_unique<juce::AudioParameterInt>    (pfx + "baseNote",    lbl + "MIDI Note",   24, 84, kDefaultBaseNotes[t]));
        params.push_back (std::make_unique<juce::AudioParameterInt>    (pfx + "midiChannel", lbl + "MIDI Ch",     1, 16, 1));
        params.push_back (std::make_unique<juce::AudioParameterInt>    (pfx + "tempoRatio",  lbl + "Tempo Ratio", 0, 10, 5));
    }

    return { params.begin(), params.end() };
}

void DrumForgeAudioProcessor::parameterChanged (const juce::String& parameterID, float newValue)
{
    for (int t = 0; t < DrumForge::kNumTracks; ++t)
    {
        const juce::String pfx = "t" + juce::String (t) + "_";
        if (parameterID == pfx + "complexity")
        {
            tracks[static_cast<size_t>(t)].complexity = newValue;
            pendingComplexityUpdate[t].store (newValue);
            return;
        }
        if (parameterID == pfx + "swing" || parameterID == pfx + "humanize"
            || parameterID == pfx + "baseNote" || parameterID == pfx + "numSteps")
        {
            updatePlaybackSnapshot();
            return;
        }
    }
    updatePlaybackSnapshot();
}

void DrumForgeAudioProcessor::updatePlaybackSnapshot() noexcept
{
    const int nextIdx = 1 - activeSnapshotIndex.load (std::memory_order_relaxed);
    auto& snap = audioSnapshots[static_cast<size_t>(nextIdx)];

    if (auto* pMap = apvts.getRawParameterValue ("drumMapMode"))
        snap.drumMapMode = static_cast<DrumForge::DrumMapMode> (
            juce::jlimit (0, static_cast<int> (DrumForge::DrumMapMode::Count) - 1, static_cast<int> (pMap->load())));
    else
        snap.drumMapMode = DrumForge::DrumMapMode::AbletonDrumRack;

    if (auto* pEv = apvts.getRawParameterValue ("evolve8Bar"))
        snap.evolve8Bar = (pEv->load() > 0.5f);
    else
        snap.evolve8Bar = true;

    for (int t = 0; t < DrumForge::kNumTracks; ++t)
    {
        auto& dst = snap.tracks[static_cast<size_t>(t)];
        auto& src = tracks[static_cast<size_t>(t)];
        const juce::String pfx = "t" + juce::String (t) + "_";

        dst.steps       = src.pattern.steps;
        dst.phraseSteps = src.pattern.phraseSteps;

        if (auto* p = apvts.getRawParameterValue (pfx + "numSteps"))
        {
            const int sIdx = static_cast<int> (p->load());
            int n = 16;
            if (sIdx == 0) n = 4;
            else if (sIdx == 1) n = 8;
            else if (sIdx == 2) n = 16;
            else if (sIdx == 3) n = 32;
            dst.numSteps = n;
            src.pattern.numSteps = n;
            src.numSteps = n;
        }
        else
        {
            dst.numSteps = src.pattern.numSteps;
        }

        if (auto* p = apvts.getRawParameterValue (pfx + "midiChannel"))
            dst.midiChannel = static_cast<int> (p->load());
        else
            dst.midiChannel = src.midiChannel;

        if (auto* p = apvts.getRawParameterValue (pfx + "muted"))
            dst.muted = (p->load() > 0.5f);
        else
            dst.muted = src.muted;

        if (auto* p = apvts.getRawParameterValue (pfx + "artist"))
        {
            dst.artist = static_cast<DrumForge::ArtistStyle> (juce::jlimit (0, 7, static_cast<int> (p->load())));
            src.artist = dst.artist;
        }
        else
            dst.artist = src.artist;

        if (auto* p = apvts.getRawParameterValue (pfx + "role"))
        {
            dst.role = static_cast<DrumForge::DrumRole> (juce::jlimit (0, 3, static_cast<int> (p->load())));
            src.role = dst.role;
        }
        else
            dst.role = src.role;

        if (auto* p = apvts.getRawParameterValue (pfx + "baseNote"))
        {
            dst.baseMidiNote = static_cast<int> (p->load());
            src.baseMidiNote = dst.baseMidiNote;
        }
        else
            dst.baseMidiNote = src.baseMidiNote;

        if (auto* p = apvts.getRawParameterValue (pfx + "complexity"))
        {
            dst.complexity = p->load();
            src.complexity = dst.complexity;
        }
        else
            dst.complexity = src.complexity;

        if (auto* p = apvts.getRawParameterValue (pfx + "swing"))
        {
            dst.swing = p->load();
            src.swing = dst.swing;
        }
        else
            dst.swing = src.swing;

        if (auto* p = apvts.getRawParameterValue (pfx + "humanize"))
        {
            dst.humanize = p->load();
            src.humanize = dst.humanize;
        }
        else
            dst.humanize = src.humanize;

        if (auto* p = apvts.getRawParameterValue (pfx + "tempoRatio"))
        {
            dst.tempoRatioIdx = static_cast<int> (p->load());
            src.tempoRatioIdx = dst.tempoRatioIdx;
        }
        else
            dst.tempoRatioIdx = src.tempoRatioIdx;
    }

    activeSnapshotIndex.store (nextIdx, std::memory_order_release);
    patternRevision.fetch_add (1, std::memory_order_relaxed);
}

const juce::String DrumForgeAudioProcessor::getName() const { return JucePlugin_Name; }
bool DrumForgeAudioProcessor::acceptsMidi() const { return true; }
bool DrumForgeAudioProcessor::producesMidi() const { return true; }
bool DrumForgeAudioProcessor::isMidiEffect() const { return false; }
double DrumForgeAudioProcessor::getTailLengthSeconds() const { return 0.0; }
int DrumForgeAudioProcessor::getNumPrograms() { return 1; }
int DrumForgeAudioProcessor::getCurrentProgram() { return 0; }
void DrumForgeAudioProcessor::setCurrentProgram (int) {}
const juce::String DrumForgeAudioProcessor::getProgramName (int) { return {}; }
void DrumForgeAudioProcessor::changeProgramName (int, const juce::String&) {}

void DrumForgeAudioProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = (sampleRate > 1000.0) ? sampleRate : 44100.0;
    previewSynth.prepare (currentSampleRate);
    activeNotes.clear();
    pendingSubTriggers.clear();
    for (int t = 0; t < DrumForge::kNumTracks; ++t)
        lastTriggeredStepIndex[t] = -999999;
}

void DrumForgeAudioProcessor::releaseResources()
{
    previewSynth.reset();
}

bool DrumForgeAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
        && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    return true;
}

bool DrumForgeAudioProcessor::isTrackMuted (int idx) const noexcept
{
    idx = juce::jlimit (0, DrumForge::kNumTracks - 1, idx);
    const juce::String pfx = "t" + juce::String (idx) + "_";
    if (auto* p = apvts.getRawParameterValue (pfx + "muted"))
        return p->load() > 0.5f;
    return tracks[static_cast<size_t>(idx)].muted;
}

void DrumForgeAudioProcessor::setTrackMuted (int idx, bool muted)
{
    idx = juce::jlimit (0, DrumForge::kNumTracks - 1, idx);
    tracks[static_cast<size_t>(idx)].muted = muted;
    const juce::String pfx = "t" + juce::String (idx) + "_";
    if (auto* p = apvts.getParameter (pfx + "muted"))
        p->setValueNotifyingHost (muted ? 1.0f : 0.0f);
    updatePlaybackSnapshot();
}

int DrumForgeAudioProcessor::getTrackNumSteps (int trackIdx) const noexcept
{
    trackIdx = juce::jlimit (0, DrumForge::kNumTracks - 1, trackIdx);
    const juce::String pfx = "t" + juce::String (trackIdx) + "_";
    if (auto* p = apvts.getRawParameterValue (pfx + "numSteps"))
    {
        const int sIdx = static_cast<int> (p->load());
        if (sIdx == 0) return 4;
        if (sIdx == 1) return 8;
        if (sIdx == 2) return 16;
        if (sIdx == 3) return 32;
    }
    return tracks[static_cast<size_t>(trackIdx)].numSteps;
}

void DrumForgeAudioProcessor::setTrackNumSteps (int trackIdx, int numSteps)
{
    trackIdx = juce::jlimit (0, DrumForge::kNumTracks - 1, trackIdx);
    numSteps = juce::jlimit (4, DrumForge::kMaxSteps, numSteps);
    tracks[static_cast<size_t>(trackIdx)].numSteps = numSteps;
    tracks[static_cast<size_t>(trackIdx)].pattern.numSteps = numSteps;

    int choiceIdx = 2;
    if (numSteps == 4) choiceIdx = 0;
    else if (numSteps == 8) choiceIdx = 1;
    else if (numSteps == 16) choiceIdx = 2;
    else if (numSteps == 32) choiceIdx = 3;

    const juce::String pfx = "t" + juce::String (trackIdx) + "_";
    if (auto* p = apvts.getParameter (pfx + "numSteps"))
        p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (choiceIdx)));

    updatePlaybackSnapshot();
}

void DrumForgeAudioProcessor::setTrackArtist (int trackIdx, DrumForge::ArtistStyle artist)
{
    trackIdx = juce::jlimit (0, DrumForge::kNumTracks - 1, trackIdx);
    auto& trk = tracks[static_cast<size_t>(trackIdx)];
    trk.artist = artist;

    const juce::String pfx = "t" + juce::String (trackIdx) + "_";
    if (auto* p = apvts.getParameter (pfx + "artist"))
        p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (artist)));

    // Apply artist-calibrated default Swing & Human Pocket
    const float recSwing = DrumForge::getArtistDefaultSwing (artist);
    const float recHuman = DrumForge::getArtistDefaultHumanize (artist);
    trk.swing = recSwing;
    trk.humanize = recHuman;

    if (auto* pSw = apvts.getParameter (pfx + "swing"))
        pSw->setValueNotifyingHost (pSw->convertTo0to1 (recSwing));
    if (auto* pHu = apvts.getParameter (pfx + "humanize"))
        pHu->setValueNotifyingHost (pHu->convertTo0to1 (recHuman));

    updatePlaybackSnapshot();
}

void DrumForgeAudioProcessor::setTrackRole (int trackIdx, DrumForge::DrumRole role)
{
    trackIdx = juce::jlimit (0, DrumForge::kNumTracks - 1, trackIdx);
    auto& trk = tracks[static_cast<size_t>(trackIdx)];
    trk.role = role;
    trk.baseMidiNote = DrumForge::getDefaultBaseMidiNoteForRole (role);

    const juce::String pfx = "t" + juce::String (trackIdx) + "_";
    if (auto* p = apvts.getParameter (pfx + "role"))
        p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (role)));
    if (auto* pNote = apvts.getParameter (pfx + "baseNote"))
        pNote->setValueNotifyingHost (pNote->convertTo0to1 (static_cast<float> (trk.baseMidiNote)));

    updatePlaybackSnapshot();
}

void DrumForgeAudioProcessor::triggerGenerateTrack (int trackIdx, bool advanceSeed)
{
    trackIdx = juce::jlimit (0, DrumForge::kNumTracks - 1, trackIdx);
    const juce::ScopedLock sl (patternLock);
    auto& trk = tracks[static_cast<size_t>(trackIdx)];
    const juce::String pfx = "t" + juce::String (trackIdx) + "_";

    if (advanceSeed)
        trk.seed = trk.seed * 1664525u + 1013904223u + static_cast<uint32_t> (trackIdx * 97 + 17);

    if (auto* pArt = apvts.getRawParameterValue (pfx + "artist"))
        trk.artist = static_cast<DrumForge::ArtistStyle> (juce::jlimit (0, 7, static_cast<int> (pArt->load())));
    if (auto* pRole = apvts.getRawParameterValue (pfx + "role"))
        trk.role = static_cast<DrumForge::DrumRole> (juce::jlimit (0, 3, static_cast<int> (pRole->load())));
    if (auto* pComp = apvts.getRawParameterValue (pfx + "complexity"))
        trk.complexity = pComp->load();

    trk.numSteps = getTrackNumSteps (trackIdx);

    DrumForge::ArtistDrumGenerator::GenerationParams gp;
    gp.artist     = trk.artist;
    gp.role       = trk.role;
    gp.complexity = trk.complexity;
    gp.numSteps   = trk.numSteps;

    DrumForge::ArtistDrumGenerator::generatePattern (trk.pattern, gp, trk.seed);
    updatePlaybackSnapshot();
}

void DrumForgeAudioProcessor::triggerGenerateFullKit (bool applyArtistSwingAndHuman)
{
    const juce::ScopedLock sl (patternLock);
    int masterIdx = 0;
    if (auto* pMaster = apvts.getRawParameterValue ("masterArtist"))
        masterIdx = juce::jlimit (0, 7, static_cast<int> (pMaster->load()));
    const auto masterStyle = static_cast<DrumForge::ArtistStyle> (masterIdx);

    const uint32_t sharedKitSeed = static_cast<uint32_t> (juce::Time::getMillisecondCounter() ^ 0x5A3C9E17u);

    for (int t = 0; t < DrumForge::kNumTracks; ++t)
    {
        auto& trk = tracks[static_cast<size_t>(t)];
        const juce::String pfx = "t" + juce::String (t) + "_";

        trk.artist = masterStyle;
        if (auto* pArt = apvts.getParameter (pfx + "artist"))
            pArt->setValueNotifyingHost (pArt->convertTo0to1 (static_cast<float> (masterIdx)));

        if (applyArtistSwingAndHuman)
        {
            const float recSw = DrumForge::getArtistDefaultSwing (masterStyle);
            const float recHu = DrumForge::getArtistDefaultHumanize (masterStyle);
            trk.swing    = recSw;
            trk.humanize = recHu;
            if (auto* pSw = apvts.getParameter (pfx + "swing"))
                pSw->setValueNotifyingHost (pSw->convertTo0to1 (recSw));
            if (auto* pHu = apvts.getParameter (pfx + "humanize"))
                pHu->setValueNotifyingHost (pHu->convertTo0to1 (recHu));
        }

        trk.seed = sharedKitSeed + static_cast<uint32_t> (t * 131);
        trk.numSteps = getTrackNumSteps (t);
        if (auto* pComp = apvts.getRawParameterValue (pfx + "complexity"))
            trk.complexity = pComp->load();

        DrumForge::ArtistDrumGenerator::GenerationParams gp;
        gp.artist     = trk.artist;
        gp.role       = trk.role;
        gp.complexity = trk.complexity;
        gp.numSteps   = trk.numSteps;

        DrumForge::ArtistDrumGenerator::generatePattern (trk.pattern, gp, trk.seed);
    }

    updatePlaybackSnapshot();
}

void DrumForgeAudioProcessor::triggerArtistFill()
{
    const juce::ScopedLock sl (patternLock);
    const uint32_t fillSeed = static_cast<uint32_t> (juce::Time::getMillisecondCounter());

    for (int t = 0; t < DrumForge::kNumTracks; ++t)
    {
        auto& trk = tracks[static_cast<size_t>(t)];
        DrumForge::ArtistDrumGenerator::injectArtistFillIntoActiveSteps (
            trk.pattern, trk.artist, trk.role, trk.complexity, fillSeed + static_cast<uint32_t> (t * 53));
    }
    updatePlaybackSnapshot();
}

void DrumForgeAudioProcessor::triggerNextVariation()
{
    for (int t = 0; t < DrumForge::kNumTracks; ++t)
        triggerGenerateTrack (t, true);
}

void DrumForgeAudioProcessor::updateTrackComplexity (int trackIdx, float newComplexity)
{
    trackIdx = juce::jlimit (0, DrumForge::kNumTracks - 1, trackIdx);
    const juce::ScopedLock sl (patternLock);
    auto& trk = tracks[static_cast<size_t>(trackIdx)];
    trk.complexity = juce::jlimit (0.0f, 100.0f, newComplexity);

    DrumForge::ArtistDrumGenerator::GenerationParams gp;
    gp.artist     = trk.artist;
    gp.role       = trk.role;
    gp.complexity = trk.complexity;
    gp.numSteps   = trk.numSteps;

    // Deterministic re-layering with same seed!
    DrumForge::ArtistDrumGenerator::generatePattern (trk.pattern, gp, trk.seed);
    updatePlaybackSnapshot();
}

void DrumForgeAudioProcessor::triggerSaveTrackSnapshot (int trackIdx)
{
    trackIdx = juce::jlimit (0, DrumForge::kNumTracks - 1, trackIdx);
    const juce::ScopedLock sl (patternLock);
    auto& trk = tracks[static_cast<size_t>(trackIdx)];
    trk.savedPattern = trk.pattern;
    trk.hasSavedPattern = true;
}

void DrumForgeAudioProcessor::triggerRecallTrackSnapshot (int trackIdx)
{
    trackIdx = juce::jlimit (0, DrumForge::kNumTracks - 1, trackIdx);
    const juce::ScopedLock sl (patternLock);
    auto& trk = tracks[static_cast<size_t>(trackIdx)];
    if (trk.hasSavedPattern)
    {
        trk.pattern = trk.savedPattern;
        updatePlaybackSnapshot();
    }
}

bool DrumForgeAudioProcessor::hasTrackSnapshot (int trackIdx) const
{
    trackIdx = juce::jlimit (0, DrumForge::kNumTracks - 1, trackIdx);
    return tracks[static_cast<size_t>(trackIdx)].hasSavedPattern;
}

juce::String DrumForgeAudioProcessor::getLastTriggeredDrumLabel() const
{
    const int n = lastTriggeredNote.load();
    const int ch = lastTriggeredChannel.load();
    const auto r = static_cast<DrumForge::DrumRole> (juce::jlimit (0, 3, lastTriggeredRole.load()));
    const int a = juce::jlimit (0, 3, lastTriggeredArtic.load());

    const auto mapMode = (apvts.getRawParameterValue ("drumMapMode") != nullptr)
        ? static_cast<DrumForge::DrumMapMode> (
              juce::jlimit (0, static_cast<int> (DrumForge::DrumMapMode::Count) - 1,
                            static_cast<int> (apvts.getRawParameterValue ("drumMapMode")->load())))
        : DrumForge::DrumMapMode::AbletonDrumRack;

    if (DrumForge::isVolcaMultiChannelMode (mapMode))
        return DrumForge::getArticulationBadge (r, a) + " Part " + juce::String (ch) + " (Ch" + juce::String (ch) + ")";

    if (mapMode == DrumForge::DrumMapMode::VolcaSample2Single)
    {
        const int part = juce::jlimit (1, 10, n - 47);
        return DrumForge::getArticulationBadge (r, a) + " Part " + juce::String (part) + " (#" + juce::String (n) + ")";
    }

    return DrumForge::getArticulationBadge (r, a) + " " + DrumForge::getMidiNoteName (n) + " (#" + juce::String (n) + ")";
}

void DrumForgeAudioProcessor::sendMidiOut (int trackIdx, const juce::MidiMessage& msg,
                                           juce::MidiBuffer& midiOut, int sampleOffset)
{
    midiOut.addEvent (msg, juce::jmax (0, sampleOffset));

    trackIdx = juce::jlimit (0, DrumForge::kNumTracks - 1, trackIdx);
    const auto& trk = tracks[static_cast<size_t>(trackIdx)];
    const juce::String& target = trk.targetHwDevice;

    if (target.isEmpty() || target == "DAW Only")
        return;

    if (midiOutLock.tryEnter())
    {
        for (auto& port : activeHardwareOuts)
        {
            if (port.device != nullptr)
            {
                if (target == "All USB Synths" || port.name == target || port.name.containsIgnoreCase (target))
                {
                    port.device->sendMessageNow (msg);
                }
            }
        }
        midiOutLock.exit();
    }
}

void DrumForgeAudioProcessor::stopAllActiveNotes (juce::MidiBuffer& midiOut, int sampleOffset)
{
    for (const auto& an : activeNotes)
    {
        if (an.midiNote >= 0)
            sendMidiOut (an.trackIndex, juce::MidiMessage::noteOff (an.channel, an.midiNote), midiOut, sampleOffset);
    }
    activeNotes.clear();
    pendingSubTriggers.clear();
    previewSynth.reset();
}

void DrumForgeAudioProcessor::triggerStepEventsForTrack (int trackIdx, int stepIdx, int currentBar,
                                                         double stepDurationSamples, int sampleOffset,
                                                         juce::MidiBuffer& midiOut, const PlaybackSnapshot& snap)
{
    const auto& trackSnap = snap.tracks[static_cast<size_t>(trackIdx)];
    if (trackSnap.muted)
        return;

    // If 8-BAR EVOLVE is ON and lane is in 16-step bar mode, read from the 8-bar evolving phrase!
    const int bar = ((currentBar % 8) + 8) % 8;
    const DrumForge::DrumStepData& step = (snap.evolve8Bar && trackSnap.numSteps == 16)
        ? trackSnap.phraseSteps[static_cast<size_t>(bar * 16 + (stepIdx % 16))]
        : trackSnap.steps[static_cast<size_t>(stepIdx % DrumForge::kMaxSteps)];

    if (!step.active)
        return;

    if (step.probability < 100)
    {
        int roll = std::uniform_int_distribution<int> (1, 100) (probRng);
        if (roll > step.probability)
            return;
    }

    hardwareSerial.sendStepFlash (trackIdx, stepIdx, step.accent);

    const int midiChan = DrumForge::computeDrumMidiChannel (trackSnap.role, step.articulation,
                                                            trackSnap.baseMidiNote, trackSnap.midiChannel,
                                                            snap.drumMapMode);
    const int midiNote = DrumForge::computeDrumMidiNote (trackSnap.role, step.articulation,
                                                         trackSnap.baseMidiNote, snap.drumMapMode);
    const bool sendVolcaCC = DrumForge::isVolcaMultiChannelMode (snap.drumMapMode);

    const float humanNorm = juce::jlimit (0.0f, 1.0f, trackSnap.humanize * 0.01f);

    // Subtle velocity humanization (+/- 4 vel scaled by HUMAN knob)
    int velJitter = 0;
    if (humanNorm > 0.05f)
    {
        velJitter = static_cast<int> (std::round (
            static_cast<float> (std::uniform_int_distribution<int> (-5, 5) (probRng)) * humanNorm));
    }

    const int baseVel = step.accent ? juce::jmax (step.velocity, 118) : step.velocity;
    const int finalVel = juce::jlimit (1, 127, baseVel + (step.accent ? 8 : 0) + velJitter);

    // Artist Pocket Micro-Timing Nudge (positive ms delays the hit sample-accurately)
    const float effectiveNudgeMs = juce::jmax (0.0f, step.microNudgeMs * humanNorm);
    const double nudgeSamples = (effectiveNudgeMs * 0.001) * currentSampleRate;

    const double noteLenSamples = juce::jmax (128.0, stepDurationSamples * juce::jlimit (0.15, 0.90, static_cast<double> (step.gate)));
    const int ratchets = juce::jlimit (1, 4, step.ratchet);

    lastTriggeredNote.store (midiNote);
    lastTriggeredChannel.store (midiChan);
    lastTriggeredRole.store (static_cast<int> (trackSnap.role));
    lastTriggeredArtic.store (step.articulation);

    auto fireNoteNow = [&] (int velToSend, double durSamples)
    {
        // Korg Volca Sample 2 ignores Note Velocity natively: send CC 7 (Level) per-Part channel first!
        if (sendVolcaCC)
            sendMidiOut (trackIdx, juce::MidiMessage::controllerEvent (midiChan, 7, velToSend), midiOut, sampleOffset);

        sendMidiOut (trackIdx, juce::MidiMessage::noteOn (midiChan, midiNote, static_cast<juce::uint8> (velToSend)),
                     midiOut, sampleOffset);
        previewSynth.triggerDrum (trackSnap.role, step.articulation, velToSend, trackSnap.artist);
        activeNotes.push_back ({ midiNote, midiChan, durSamples, trackIdx });
    };

    if (ratchets > 1)
    {
        // Multi-hit Ratchet / Trap Hi-Hat Roll / Snare Roll
        const double subStepSamples = stepDurationSamples / static_cast<double> (ratchets);
        const double subGateSamples = juce::jmax (96.0, subStepSamples * 0.62);

        for (int r = 0; r < ratchets; ++r)
        {
            const double delaySamp = nudgeSamples + static_cast<double> (r) * subStepSamples;
            // Expressive roll velocity curve (slightly softer middle ticks, strong first & last)
            const float rollScale = (r == 0) ? 1.0f : (0.74f + 0.08f * static_cast<float> (r));
            const int subVel = juce::jlimit (1, 127, static_cast<int> (std::round (static_cast<float> (finalVel) * rollScale)));

            if (delaySamp < 1.0)
            {
                fireNoteNow (subVel, subGateSamples);
            }
            else
            {
                pendingSubTriggers.push_back ({
                    midiNote, midiChan, subVel, delaySamp, subGateSamples,
                    trackIdx, trackSnap.role, step.articulation, trackSnap.artist, sendVolcaCC
                });
            }
        }
    }
    else if (step.flam)
    {
        // Authentic Drummer Flam: Grace note first (54% vel), followed 22ms later by main hit (100% vel)
        const int graceVel = juce::jlimit (18, 100, static_cast<int> (finalVel * 0.54f));
        const double flamGapSamples = 0.022 * currentSampleRate;
        const double graceDur = juce::jmax (64.0, flamGapSamples * 0.80);

        // 1. Grace note at nudgeSamples
        if (nudgeSamples < 1.0)
        {
            fireNoteNow (graceVel, graceDur);
        }
        else
        {
            pendingSubTriggers.push_back ({
                midiNote, midiChan, graceVel, nudgeSamples, graceDur,
                trackIdx, trackSnap.role, step.articulation, trackSnap.artist, sendVolcaCC
            });
        }

        // 2. Main hit at nudgeSamples + flamGapSamples
        pendingSubTriggers.push_back ({
            midiNote, midiChan, finalVel, nudgeSamples + flamGapSamples, noteLenSamples,
            trackIdx, trackSnap.role, step.articulation, trackSnap.artist, sendVolcaCC
        });
    }
    else
    {
        // Standard Single Drum Hit (with optional artist pocket micro-delay)
        if (nudgeSamples < 1.0)
        {
            fireNoteNow (finalVel, noteLenSamples);
        }
        else
        {
            pendingSubTriggers.push_back ({
                midiNote, midiChan, finalVel, nudgeSamples, noteLenSamples,
                trackIdx, trackSnap.role, step.articulation, trackSnap.artist, sendVolcaCC
            });
        }
    }
}

void DrumForgeAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0)
        return;

    const double hostSr = getSampleRate();
    if (hostSr > 1000.0 && std::abs (hostSr - currentSampleRate) > 1.0)
    {
        currentSampleRate = hostSr;
        previewSynth.prepare (currentSampleRate);
    }

    previewSynth.setEnabled (apvts.getRawParameterValue ("previewDrums")->load() > 0.5f);
    midiMessages.clear();

    // 1. Ableton Live Sample-Accurate Host Transport Sync
    double hostBpm = currentHostBpm.load();
    bool hostIsPlaying = false;
    bool hasHostPpq = false;
    double blockStartPpq = internalPpqPosition;

    if (auto* currentPlayHead = getPlayHead())
    {
        if (auto posInfo = currentPlayHead->getPosition())
        {
            if (auto bpmOpt = posInfo->getBpm())
            {
                if (*bpmOpt > 20.0)
                    hostBpm = *bpmOpt;
            }

            hostIsPlaying = posInfo->getIsPlaying();
            if (hostIsPlaying)
            {
                if (auto ppqOpt = posInfo->getPpqPosition())
                {
                    blockStartPpq = *ppqOpt;
                    hasHostPpq = true;
                }
            }
        }
    }

    currentHostBpm.store (hostBpm);

    const bool freeRunAudition = apvts.getRawParameterValue ("autoPlay")->load() > 0.5f;
    const bool shouldPlay = hostIsPlaying || freeRunAudition;
    transportRunning.store (shouldPlay);

    if (!shouldPlay)
    {
        if (wasPlayingLastBlock || !activeNotes.empty() || !pendingSubTriggers.empty())
            stopAllActiveNotes (midiMessages, 0);

        wasPlayingLastBlock = false;
        for (int t = 0; t < DrumForge::kNumTracks; ++t)
            lastTriggeredStepIndex[t] = -999999;
        lastExpectedNextBlockPpq = -1.0;
        internalPpqPosition = 0.0;
        return;
    }

    const double ppqPerSample = (hostBpm / 60.0) / currentSampleRate;

    const bool transportJustStarted = !wasPlayingLastBlock;
    const bool hostSeekedOrLooped   = hasHostPpq && (lastExpectedNextBlockPpq >= 0.0)
                                   && (std::abs (blockStartPpq - lastExpectedNextBlockPpq) > 0.015);

    if (transportJustStarted || hostSeekedOrLooped)
    {
        stopAllActiveNotes (midiMessages, 0);
        for (int t = 0; t < DrumForge::kNumTracks; ++t)
            lastTriggeredStepIndex[t] = -999999;
        if (!hasHostPpq && transportJustStarted)
            blockStartPpq = 0.0;
    }

    wasPlayingLastBlock = true;
    const auto& playbackSnap = audioSnapshots[static_cast<size_t>(activeSnapshotIndex.load (std::memory_order_acquire))];

    // 2. Sample-by-sample Active Note-Offs & Pending Micro-Nudge / Flam / Ratchet Sub-Triggers
    for (int s = 0; s < numSamples; ++s)
    {
        for (int i = static_cast<int> (activeNotes.size()) - 1; i >= 0; --i)
        {
            auto& an = activeNotes[static_cast<size_t>(i)];
            an.remainingSamples -= 1.0;
            if (an.remainingSamples <= 0.0)
            {
                sendMidiOut (an.trackIndex, juce::MidiMessage::noteOff (an.channel, an.midiNote), midiMessages, s);
                activeNotes.erase (activeNotes.begin() + i);
            }
        }

        for (int i = static_cast<int> (pendingSubTriggers.size()) - 1; i >= 0; --i)
        {
            auto& sub = pendingSubTriggers[static_cast<size_t>(i)];
            sub.delaySamples -= 1.0;
            if (sub.delaySamples <= 0.0)
            {
                // Ensure any previous same note on this channel is closed before retriggering
                for (int a = static_cast<int> (activeNotes.size()) - 1; a >= 0; --a)
                {
                    if (activeNotes[static_cast<size_t>(a)].midiNote == sub.midiNote
                        && activeNotes[static_cast<size_t>(a)].channel == sub.channel)
                    {
                        sendMidiOut (sub.trackIndex, juce::MidiMessage::noteOff (sub.channel, sub.midiNote), midiMessages, juce::jmax (0, s - 1));
                        activeNotes.erase (activeNotes.begin() + a);
                    }
                }

                if (sub.sendVolcaLevelCC)
                    sendMidiOut (sub.trackIndex, juce::MidiMessage::controllerEvent (sub.channel, 7, sub.velocity), midiMessages, s);

                sendMidiOut (sub.trackIndex,
                             juce::MidiMessage::noteOn (sub.channel, sub.midiNote, static_cast<juce::uint8> (sub.velocity)),
                             midiMessages, s);
                previewSynth.triggerDrum (sub.role, sub.articulation, sub.velocity, sub.artist);
                activeNotes.push_back ({ sub.midiNote, sub.channel, sub.durationSamples, sub.trackIndex });
                pendingSubTriggers.erase (pendingSubTriggers.begin() + i);
            }
        }
    }

    // 3. Global 8-Bar Phrase Position (0..7)
    const int calculatedBar = (blockStartPpq >= 0.0)
                            ? (static_cast<int> (std::floor (blockStartPpq / 4.0)) % 8)
                            : 0;
    const int safeBar = (calculatedBar + 8) % 8;
    currentTransportBar.store (safeBar);

    // 4. Advance all 4 Drum Lanes sample-accurately locked to PPQ
    for (int t = 0; t < DrumForge::kNumTracks; ++t)
    {
        const auto& trackSnap = playbackSnap.tracks[static_cast<size_t>(t)];
        if (trackSnap.muted)
            continue;

        const double trackTempoMult = DrumForge::getTempoRatioMultiplier (trackSnap.tempoRatioIdx);
        const double stepLengthPpq = 0.25 / trackTempoMult; // 1/16th note base grid
        const double stepDurationSamples = stepLengthPpq / ppqPerSample;
        const double trackSwing = static_cast<double> (trackSnap.swing) * 0.01 * 0.42;

        for (int s = 0; s < numSamples; ++s)
        {
            const double currentPpq = blockStartPpq + static_cast<double> (s) * ppqPerSample;
            if (currentPpq >= 0.0)
            {
                const double rawStepFloat = currentPpq / stepLengthPpq;
                const int pairIndex = static_cast<int> (std::floor (rawStepFloat / 2.0));
                const double posInPair = rawStepFloat - static_cast<double> (pairIndex * 2);

                const int unmodStepIndex = (posInPair < (1.0 + trackSwing))
                                         ? (pairIndex * 2)
                                         : (pairIndex * 2 + 1);

                if (unmodStepIndex != lastTriggeredStepIndex[t])
                {
                    lastTriggeredStepIndex[t] = unmodStepIndex;
                    const int effectiveStepCount = juce::jmax (1, trackSnap.numSteps);
                    const int wrappedStep = ((unmodStepIndex % effectiveStepCount) + effectiveStepCount) % effectiveStepCount;
                    trackPlaySteps[static_cast<size_t>(t)].store (wrappedStep);

                    const int barAtSample = (static_cast<int> (std::floor (currentPpq / 4.0)) % 8 + 8) % 8;

                    if (wrappedStep == 0)
                    {
                        float pendingC = pendingComplexityUpdate[t].exchange (-1.0f);
                        if (pendingC >= 0.0f)
                        {
                            auto& trk = tracks[static_cast<size_t>(t)];
                            DrumForge::ArtistDrumGenerator::GenerationParams gp;
                            gp.artist     = trk.artist;
                            gp.role       = trk.role;
                            gp.complexity = pendingC;
                            gp.numSteps   = trk.numSteps;
                            DrumForge::ArtistDrumGenerator::generatePattern (trk.pattern, gp, trk.seed);
                            updatePlaybackSnapshot();
                        }
                    }

                    triggerStepEventsForTrack (t, wrappedStep, barAtSample, stepDurationSamples, s, midiMessages, playbackSnap);
                }
            }
        }
    }

    const double blockEndPpq = blockStartPpq + static_cast<double> (numSamples) * ppqPerSample;
    lastExpectedNextBlockPpq = blockEndPpq;
    internalPpqPosition      = blockEndPpq;

    // 5. Render internal Preview Drum Synth
    previewSynth.render (buffer, 0, numSamples);
}

//==============================================================================
// Export Full 4-Lane 8-Bar Evolving Kit (or Single Lane) to .MID File for Drag & Drop
//==============================================================================
juce::File DrumForgeAudioProcessor::exportKitToTempMidiFile (int singleTrackOnly)
{
    const juce::ScopedLock sl (patternLock);
    const auto& snap = getPlaybackSnapshot();

    const int ticksPerQuarter = 960;
    const double bpm = juce::jmax (40.0, currentHostBpm.load());
    const double ticksPerMs = (static_cast<double> (ticksPerQuarter) * (bpm / 60.0)) / 1000.0;

    juce::MidiMessageSequence seq;

    // Export 8 full bars (128 16th-steps) when 8-BAR EVOLVE is on, or 2 bars (32 steps) otherwise
    const int totalExportBars = snap.evolve8Bar ? 8 : 2;
    const int totalSteps16 = totalExportBars * 16;

    for (int t = 0; t < DrumForge::kNumTracks; ++t)
    {
        if (singleTrackOnly >= 0 && t != singleTrackOnly)
            continue;

        const auto& trk = snap.tracks[static_cast<size_t>(t)];
        if (trk.muted && singleTrackOnly < 0)
            continue;

        const double tempoMult  = DrumForge::getTempoRatioMultiplier (trk.tempoRatioIdx);
        const double stepTicks  = (ticksPerQuarter * 0.25) / tempoMult;
        const double swingPct   = static_cast<double> (trk.swing) * 0.01 * 0.42;
        const double humanNorm  = static_cast<double> (trk.humanize) * 0.01;
        const int laneStepLen   = juce::jmax (4, trk.numSteps);
        const bool sendVolcaCC  = DrumForge::isVolcaMultiChannelMode (snap.drumMapMode);

        for (int gStep = 0; gStep < totalSteps16; ++gStep)
        {
            const int bar = (gStep / 16) % 8;
            const int stepInBar = gStep % 16;

            const DrumForge::DrumStepData& step = (snap.evolve8Bar && laneStepLen == 16)
                ? trk.phraseSteps[static_cast<size_t>(bar * 16 + stepInBar)]
                : trk.steps[static_cast<size_t>(gStep % laneStepLen)];

            if (!step.active)
                continue;

            const int midiChan = DrumForge::computeDrumMidiChannel (trk.role, step.articulation,
                                                                    trk.baseMidiNote, trk.midiChannel,
                                                                    snap.drumMapMode);
            const int midiNote = DrumForge::computeDrumMidiNote (trk.role, step.articulation,
                                                                 trk.baseMidiNote, snap.drumMapMode);

            const double swingOffsetTicks = (gStep % 2 == 1) ? (stepTicks * swingPct) : 0.0;
            // In MIDI export we can apply BOTH negative (early) and positive (late) micro-timing nudges!
            const double nudgeTicks = static_cast<double> (step.microNudgeMs) * humanNorm * ticksPerMs;
            const double startTick = juce::jmax (0.0, static_cast<double> (gStep) * stepTicks + swingOffsetTicks + nudgeTicks);

            const int baseVel = step.accent ? juce::jmax (step.velocity, 118) : step.velocity;
            const int finalVel = juce::jlimit (1, 127, baseVel + (step.accent ? 8 : 0));
            const int ratchets = juce::jlimit (1, 4, step.ratchet);

            auto addMidiHit = [&] (int velVal, double tOn, double tOff)
            {
                if (sendVolcaCC)
                    seq.addEvent (juce::MidiMessage::controllerEvent (midiChan, 7, velVal), juce::jmax (0.0, tOn - 1.0));
                seq.addEvent (juce::MidiMessage::noteOn (midiChan, midiNote, static_cast<juce::uint8> (velVal)), tOn);
                seq.addEvent (juce::MidiMessage::noteOff (midiChan, midiNote), tOff);
            };

            if (ratchets > 1)
            {
                const double subLen = stepTicks / static_cast<double> (ratchets);
                for (int r = 0; r < ratchets; ++r)
                {
                    const double tOn = startTick + static_cast<double> (r) * subLen;
                    const double tOff = tOn + subLen * 0.62;
                    const float rollScale = (r == 0) ? 1.0f : (0.74f + 0.08f * static_cast<float> (r));
                    const int subVel = juce::jlimit (1, 127, static_cast<int> (std::round (static_cast<float> (finalVel) * rollScale)));
                    addMidiHit (subVel, tOn, tOff);
                }
            }
            else if (step.flam)
            {
                const double flamGapTicks = juce::jmax (24.0, 22.0 * ticksPerMs);
                const int graceVel = juce::jlimit (18, 100, static_cast<int> (finalVel * 0.54f));
                const double graceOn = juce::jmax (0.0, startTick - flamGapTicks * 0.5);
                const double graceOff = graceOn + flamGapTicks * 0.42;
                const double mainOn = graceOn + flamGapTicks * 0.5;
                const double mainOff = mainOn + stepTicks * juce::jlimit (0.20, 0.85, static_cast<double> (step.gate));

                addMidiHit (graceVel, graceOn, graceOff);
                addMidiHit (finalVel, mainOn, mainOff);
            }
            else
            {
                const double gateLen = stepTicks * juce::jlimit (0.20, 0.85, static_cast<double> (step.gate));
                addMidiHit (finalVel, startTick, startTick + gateLen);
            }
        }
    }

    seq.sort();
    seq.updateMatchedPairs();

    juce::MidiFile midiFile;
    midiFile.setTicksPerQuarterNote (ticksPerQuarter);
    midiFile.addTrack (seq);

    int masterIdx = 0;
    if (auto* pMaster = apvts.getRawParameterValue ("masterArtist"))
        masterIdx = juce::jlimit (0, 7, static_cast<int> (pMaster->load()));
    const juce::String artistTag = DrumForge::getArtistName (static_cast<DrumForge::ArtistStyle> (masterIdx))
                                       .upToFirstOccurrenceOf (" ", false, false);
    const juce::String mapSuffix = DrumForge::isVolcaMapMode (snap.drumMapMode) ? "_Volca2" : "";

    const juce::String fileName = (singleTrackOnly >= 0)
        ? ("DrumForge_" + artistTag + mapSuffix + "_Lane" + juce::String (singleTrackOnly + 1) + ".mid")
        : ("DrumForge_" + artistTag + mapSuffix + "_FullKit_8Bars.mid");

    juce::File tempFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (fileName);
    tempFile.deleteFile();
    if (auto stream = std::unique_ptr<juce::FileOutputStream> (tempFile.createOutputStream()))
        midiFile.writeTo (*stream);

    return tempFile;
}

//==============================================================================
// Hardware MIDI Output Management
//==============================================================================
juce::StringArray DrumForgeAudioProcessor::getAvailableHardwareMidiOuts() const
{
    juce::StringArray list;
    for (const auto& dev : juce::MidiOutput::getAvailableDevices())
        list.add (dev.name);
    return list;
}

juce::String DrumForgeAudioProcessor::getTrackTargetHardwareMidi (int trackIdx) const
{
    trackIdx = juce::jlimit (0, DrumForge::kNumTracks - 1, trackIdx);
    const juce::ScopedLock sl (midiOutLock);
    return tracks[static_cast<size_t>(trackIdx)].targetHwDevice;
}

void DrumForgeAudioProcessor::setTrackTargetHardwareMidi (int trackIdx, const juce::String& devName)
{
    trackIdx = juce::jlimit (0, DrumForge::kNumTracks - 1, trackIdx);
    {
        const juce::ScopedLock sl (midiOutLock);
        tracks[static_cast<size_t>(trackIdx)].targetHwDevice = devName;
    }

    if (devName == "All USB Synths")
    {
        for (const auto& dev : juce::MidiOutput::getAvailableDevices())
            ensureHardwareMidiOutOpen (dev.name);
    }
    else if (devName != "DAW Only" && devName.isNotEmpty())
    {
        ensureHardwareMidiOutOpen (devName);
    }
}

void DrumForgeAudioProcessor::setAllTracksTargetHardwareMidi (const juce::String& devName)
{
    for (int t = 0; t < DrumForge::kNumTracks; ++t)
        setTrackTargetHardwareMidi (t, devName);
}

bool DrumForgeAudioProcessor::autoRouteVolcaUsbIfDetected()
{
    for (const auto& dev : juce::MidiOutput::getAvailableDevices())
    {
        if (dev.name.containsIgnoreCase ("volca"))
        {
            setAllTracksTargetHardwareMidi (dev.name);
            return true;
        }
    }
    return false;
}

void DrumForgeAudioProcessor::ensureHardwareMidiOutOpen (const juce::String& deviceName)
{
    const juce::ScopedLock sl (midiOutLock);
    if (enabledHardwareMidiNames.contains (deviceName))
        return;

    for (const auto& dev : juce::MidiOutput::getAvailableDevices())
    {
        if (dev.name == deviceName)
        {
            auto out = juce::MidiOutput::openDevice (dev.identifier);
            if (out != nullptr)
            {
                enabledHardwareMidiNames.add (deviceName);
                activeHardwareOuts.push_back ({ deviceName, std::move (out) });
            }
            break;
        }
    }
}

void DrumForgeAudioProcessor::syncAllTracksToHardware()
{
    for (int t = 0; t < DrumForge::kNumTracks; ++t)
    {
        const auto& trk = tracks[static_cast<size_t>(t)];
        hardwareSerial.sendTrackName (t, trk.name);
        hardwareSerial.sendTrackSteps (t, trk.numSteps);
    }
}

//==============================================================================
// State Save / Restore
//==============================================================================
void DrumForgeAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());

    for (int t = 0; t < DrumForge::kNumTracks; ++t)
    {
        const auto& trk = tracks[static_cast<size_t>(t)];
        auto* trkXml = xml->createNewChildElement ("DrumLane_" + juce::String (t));
        trkXml->setAttribute ("seed", static_cast<int> (trk.seed));
        trkXml->setAttribute ("targetHw", trk.targetHwDevice);

        for (int s = 0; s < DrumForge::kMaxSteps; ++s)
        {
            const auto& st = trk.pattern.steps[static_cast<size_t>(s)];
            auto* sXml = trkXml->createNewChildElement ("S" + juce::String (s));
            sXml->setAttribute ("act", st.active);
            sXml->setAttribute ("art", st.articulation);
            sXml->setAttribute ("vel", st.velocity);
            sXml->setAttribute ("acc", st.accent);
            sXml->setAttribute ("flm", st.flam);
            sXml->setAttribute ("rat", st.ratchet);
            sXml->setAttribute ("ndg", static_cast<double> (st.microNudgeMs));
        }
    }

    copyXmlToBinary (*xml, destData);
}

void DrumForgeAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
    {
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));

        const juce::ScopedLock sl (patternLock);
        for (int t = 0; t < DrumForge::kNumTracks; ++t)
        {
            auto& trk = tracks[static_cast<size_t>(t)];
            if (auto* trkXml = xmlState->getChildByName ("DrumLane_" + juce::String (t)))
            {
                trk.seed = static_cast<uint32_t> (trkXml->getIntAttribute ("seed", static_cast<int> (trk.seed)));
                trk.targetHwDevice = trkXml->getStringAttribute ("targetHw", "DAW Only");

                // First regenerate 8-bar phrase from seed & parameters
                DrumForge::ArtistDrumGenerator::GenerationParams gp;
                gp.artist     = trk.artist;
                gp.role       = trk.role;
                gp.complexity = trk.complexity;
                gp.numSteps   = getTrackNumSteps (t);
                DrumForge::ArtistDrumGenerator::generatePattern (trk.pattern, gp, trk.seed);

                // Then overlay saved active steps
                for (int s = 0; s < DrumForge::kMaxSteps; ++s)
                {
                    if (auto* sXml = trkXml->getChildByName ("S" + juce::String (s)))
                    {
                        auto& st = trk.pattern.steps[static_cast<size_t>(s)];
                        st.active       = sXml->getBoolAttribute ("act", st.active);
                        st.articulation = sXml->getIntAttribute ("art", st.articulation);
                        st.velocity     = sXml->getIntAttribute ("vel", st.velocity);
                        st.accent       = sXml->getBoolAttribute ("acc", st.accent);
                        st.flam         = sXml->getBoolAttribute ("flm", st.flam);
                        st.ratchet      = sXml->getIntAttribute ("rat", st.ratchet);
                        st.microNudgeMs = static_cast<float> (sXml->getDoubleAttribute ("ndg", st.microNudgeMs));
                    }
                }
            }
        }
        updatePlaybackSnapshot();
    }
}

bool DrumForgeAudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* DrumForgeAudioProcessor::createEditor()
{
    return new DrumForgeAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DrumForgeAudioProcessor();
}
