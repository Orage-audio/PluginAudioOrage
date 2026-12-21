#include <iostream>
#include <set>
#include <vector>
#include <cmath>
#include <juce_gui_basics/juce_gui_basics.h>
#include "../Source/PluginProcessor.h"

static bool isNoteInScale (int midiNote, int rootKey, PulseForge::ScaleType scale)
{
    const auto& ints = PulseForge::getScaleIntervals (scale);
    const int pc = ((midiNote - rootKey) % 12 + 12) % 12;
    for (int s : ints)
        if (s == pc) return true;
    return false;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI guiInit;

    PulseForgeAudioProcessor proc;
    proc.prepareToPlay (44100.0, 512);

    const int rootKey = 0; // C
    const PulseForge::ScaleType scale = PulseForge::ScaleType::MinorNatural;
    if (auto* p = proc.apvts.getParameter ("scale"))
        p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (scale)));
    if (auto* p = proc.apvts.getParameter ("rootNote"))
        p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (rootKey)));

    bool allPass = true;
    int totalNotesChecked = 0;
    int outOfScaleNotes = 0;
    int maxChordJumpSemitones = 0;

    for (int gIdx = 0; gIdx < static_cast<int> (PulseForge::GenreStyle::Count); ++gIdx)
    {
        const auto genre = static_cast<PulseForge::GenreStyle> (gIdx);
        const auto& hStyle = PulseForge::getGenreHarmonicStyle (genre);

        // Set Track 0 = Bass, Track 1 = ClassicArp, Track 2 = PolyChordStab in this artist/genre
        for (int t = 0; t < 3; ++t)
        {
            proc.setTrackGenre (t, genre);
            const auto role = (t == 0) ? PulseForge::InstrumentRole::MonoBass
                            : (t == 1) ? PulseForge::InstrumentRole::ClassicArp
                                       : PulseForge::InstrumentRole::PolyChordStab;
            proc.setTrackRole (t, role);
            proc.triggerGenerateTrack (t);
        }

        const auto& snap = proc.getPlaybackSnapshot();

        // 1. Check Melody Contour Preservation on Track 1 (Arp) with PROGRESSION ON vs OFF
        std::set<int> rawArpNotes;
        std::set<int> progArpNotesBar0;
        const int arpRootMidi = 36 + 12; // C3
        for (int s = 0; s < 16; ++s)
        {
            const auto& st = snap.tracks[1].steps[static_cast<size_t>(s)];
            if (!st.active) continue;
            rawArpNotes.insert (proc.computeStepMidiNote (s, st, arpRootMidi, scale, 3));
            progArpNotesBar0.insert (proc.computeHarmonicStepMidiNote (1, s, st, arpRootMidi, scale, 0, 0, genre,
                                                                       PulseForge::InstrumentRole::ClassicArp, true, 3));
        }

        if (rawArpNotes.size() >= 2 && progArpNotesBar0.size() < 2)
        {
            std::cerr << "FAIL [" << hStyle.shortArtistName << "]: Progression flattened Arp melody to 1 monotone note!\n";
            allPass = false;
        }

        // 2. Check all 8 progressions x 8 bars for scale purity, voice-leading jumps, and chord coherence
        for (int pIdx = 0; pIdx < 8; ++pIdx)
        {
            int prevChordRoot = -999;
            for (int bar = 0; bar < 8; ++bar)
            {
                const int barDeg = PulseForge::getGenreProgressionDegree (genre, pIdx, bar);
                const int barSemi = PulseForge::scaleDegreeToSemitone (barDeg, scale);
                if (prevChordRoot != -999)
                {
                    int jump = std::abs (barSemi - prevChordRoot);
                    if (jump > maxChordJumpSemitones) maxChordJumpSemitones = jump;
                    if (jump > 7)
                    {
                        std::cerr << "FAIL [" << hStyle.shortArtistName << " P" << (pIdx + 1)
                                  << " bar " << bar << "]: Unmusical chord root jump of " << jump << " semitones!\n";
                        allPass = false;
                    }
                }
                prevChordRoot = barSemi;

                // Test Track 0 (Bass), Track 1 (Arp), Track 2 (Chords)
                for (int t = 0; t < 3; ++t)
                {
                    const auto role = snap.tracks[static_cast<size_t>(t)].role;
                    const int baseOct = (t == 0) ? 1 : 2;
                    const int rMidi = (baseOct + 1) * 12 + rootKey;

                    for (int s = 0; s < 16; ++s)
                    {
                        const auto& st = snap.tracks[static_cast<size_t>(t)].steps[static_cast<size_t>(s)];
                        if (!st.active) continue;

                        const int n = proc.computeHarmonicStepMidiNote (t, s, st, rMidi, scale, bar, pIdx, genre, role, true, 3);
                        auto chordNotes = PulseForge::buildChordVoicingNotes (n, st, rMidi, scale, role, 0,
                                                                              hStyle.preferredChordType, hStyle.smoothVoiceLeading);
                        for (int cn : chordNotes)
                        {
                            totalNotesChecked++;
                            if (!isNoteInScale (cn, rootKey, scale))
                                outOfScaleNotes++;
                        }

                        // Verify OFF bypass is bit-for-bit identical to computeStepMidiNote
                        const int offNote = proc.computeHarmonicStepMidiNote (t, s, st, rMidi, scale, bar, pIdx, genre, role, false, 3);
                        const int rawNote = proc.computeStepMidiNote (s, st, rMidi, scale, 3);
                        if (offNote != rawNote)
                        {
                            std::cerr << "FAIL [" << hStyle.shortArtistName << "]: PROGRESSION OFF did not bypass identically!\n";
                            allPass = false;
                        }
                    }
                }
            }
        }

        std::cout << "  [OK] " << hStyle.shortArtistName
                  << " | P1: " << PulseForge::getGenreProgressionDef (genre, 0).label
                  << " | Arp unique notes (raw=" << rawArpNotes.size()
                  << ", prog=" << progArpNotesBar0.size() << ")\n";
    }

    std::cout << "\nTotal notes verified: " << totalNotesChecked
              << " | Out-of-scale: " << outOfScaleNotes
              << " | Max chord root jump: " << maxChordJumpSemitones << " st\n";

    if (outOfScaleNotes > 0)
    {
        std::cerr << "FAIL: Found " << outOfScaleNotes << " out-of-scale notes!\n";
        allPass = false;
    }

    if (allPass)
    {
        std::cout << "PASS: All 12 composer progression profiles, voice-leading, chord purity & ON/OFF bypass PASSED 100%!\n";
        return 0;
    }
    return 1;
}
