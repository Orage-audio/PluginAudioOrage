#pragma once
#include "DrumPatternData.h"
#include <vector>
#include <cmath>
#include <algorithm>

namespace DrumForge
{

//==============================================================================
// Layered Candidate Drum Event (128-Step / 8-Bar Phrase Architecture)
//==============================================================================
struct CandidateDrumEvent
{
    int bar = 0;                     // 0..7
    int stepInBar = 0;               // 0..15
    float activationThreshold = 0.0f;// 0..100: active when complexity >= threshold
    int articulation = 0;            // 0..3 role-specific articulation
    int velocity = 100;              // 1..127
    bool accent = false;             // Accent boost
    bool flam = false;               // Grace-note flam before hit
    int ratchet = 1;                 // 1, 2, 3, or 4 sub-step repeats
    float microNudgeMs = 0.0f;       // -25..+25 ms artist pocket micro-timing offset
    float gate = 0.45f;
};

class ArtistDrumGenerator
{
public:
    struct GenerationParams
    {
        ArtistStyle artist = ArtistStyle::Masego;
        DrumRole role = DrumRole::KickSub;
        float complexity = 65.0f; // 0..100
        int numSteps = 16;        // 4, 8, 16, 32
    };

    static uint32_t hashSeed (uint32_t seed, uint32_t salt) noexcept
    {
        uint32_t h = seed ^ (salt * 0x45d9f3bu);
        h = ((h >> 16) ^ h) * 0x45d9f3bu;
        h = ((h >> 16) ^ h) * 0x45d9f3bu;
        return (h >> 16) ^ h;
    }

    //==========================================================================
    // Build Full 8-Bar (128-Step) Evolving Candidate List for Any Artist & Role
    //==========================================================================
    static std::vector<CandidateDrumEvent> buildArtistCandidates (ArtistStyle artist,
                                                                  DrumRole role,
                                                                  uint32_t seed)
    {
        std::vector<CandidateDrumEvent> events;
        events.reserve (128);

        for (int bar = 0; bar < 8; ++bar)
        {
            const bool isEvenBar   = (bar % 2 == 1);
            const bool isTurnBar4  = (bar == 3);
            const bool isFillBar8  = (bar == 7);
            const uint32_t barHash = hashSeed (seed, static_cast<uint32_t> (bar * 31 + static_cast<int> (role) * 7 + 13));
            const int archIdx      = static_cast<int> (hashSeed (seed, 99) % 4); // 4 distinct song archetypes per artist

            switch (artist)
            {
                case ArtistStyle::Masego:
                    buildMasegoBar (events, role, bar, archIdx, isEvenBar, isTurnBar4, isFillBar8, barHash);
                    break;
                case ArtistStyle::FKJ:
                    buildFKJBar (events, role, bar, archIdx, isEvenBar, isTurnBar4, isFillBar8, barHash);
                    break;
                case ArtistStyle::Bonobo:
                    buildBonoboBar (events, role, bar, archIdx, isEvenBar, isTurnBar4, isFillBar8, barHash);
                    break;
                case ArtistStyle::Kiasmos:
                    buildKiasmosBar (events, role, bar, archIdx, isEvenBar, isTurnBar4, isFillBar8, barHash);
                    break;
                case ArtistStyle::Fisher:
                    buildFisherBar (events, role, bar, archIdx, isEvenBar, isTurnBar4, isFillBar8, barHash);
                    break;
                case ArtistStyle::Burial:
                    buildBurialBar (events, role, bar, archIdx, isEvenBar, isTurnBar4, isFillBar8, barHash);
                    break;
                case ArtistStyle::Classic909:
                    buildClassic909Bar (events, role, bar, archIdx, isEvenBar, isTurnBar4, isFillBar8, barHash);
                    break;
                case ArtistStyle::UKGarage:
                default:
                    buildUKGarageBar (events, role, bar, archIdx, isEvenBar, isTurnBar4, isFillBar8, barHash);
                    break;
            }
        }

        return events;
    }

    //==========================================================================
    // Materialize 32-Step Active Pattern + 128-Step Phrase from Complexity
    //==========================================================================
    static void generatePattern (DrumPatternBank& outPattern,
                                 const GenerationParams& params,
                                 uint32_t seed)
    {
        outPattern.numSteps = juce::jlimit (4, kMaxSteps, params.numSteps);

        // Clear all steps first
        for (auto& s : outPattern.steps)
            s = DrumStepData{};
        for (auto& s : outPattern.phraseSteps)
            s = DrumStepData{};

        const auto candidates = buildArtistCandidates (params.artist, params.role, seed);
        const float comp = juce::jlimit (0.0f, 100.0f, params.complexity);

        for (const auto& ev : candidates)
        {
            if (comp >= ev.activationThreshold)
            {
                const int globalIdx = juce::jlimit (0, kFullPhraseSteps - 1, ev.bar * 16 + ev.stepInBar);
                auto& dst = outPattern.phraseSteps[static_cast<size_t>(globalIdx)];

                dst.active       = true;
                dst.articulation = juce::jlimit (0, 3, ev.articulation);
                dst.velocity     = juce::jlimit (1, 127, ev.velocity);
                dst.accent       = ev.accent;
                dst.flam         = ev.flam && (comp >= 30.0f);
                dst.ratchet      = (comp >= 35.0f) ? juce::jlimit (1, 4, ev.ratchet) : 1;
                dst.microNudgeMs = ev.microNudgeMs;
                dst.probability  = 100;
                dst.gate         = ev.gate;
            }
        }

        // Copy Bars 0 & 1 (first 32 steps) into the immediate visible loop steps[]
        // If 16-step view is active, Bar 0 is steps 0..15, Bar 1 is steps 16..31
        for (int i = 0; i < kMaxSteps; ++i)
        {
            outPattern.steps[static_cast<size_t>(i)] = outPattern.phraseSteps[static_cast<size_t>(i)];
        }

        // Safety guarantee: at least 1 active step so lane is never completely dead even at complexity 0
        bool anyActive = false;
        for (int i = 0; i < outPattern.numSteps; ++i)
        {
            if (outPattern.steps[static_cast<size_t>(i)].active)
            {
                anyActive = true;
                break;
            }
        }
        if (!anyActive)
        {
            const int anchorStep = (params.role == DrumRole::SnareRim) ? (4 % outPattern.numSteps)
                                 : ((params.role == DrumRole::HatsCymbal) ? (2 % outPattern.numSteps) : 0);
            outPattern.steps[static_cast<size_t>(anchorStep)].active = true;
            outPattern.steps[static_cast<size_t>(anchorStep)].velocity = 110;
            outPattern.phraseSteps[static_cast<size_t>(anchorStep)] = outPattern.steps[static_cast<size_t>(anchorStep)];
        }
    }

    //==========================================================================
    // Inject Expressive Artist Turnaround / Fill into Active Visible Bar
    //==========================================================================
    static void injectArtistFillIntoActiveSteps (DrumPatternBank& pat,
                                                 ArtistStyle artist,
                                                 DrumRole role,
                                                 float complexity,
                                                 uint32_t fillSeed)
    {
        std::vector<CandidateDrumEvent> events;
        const uint32_t barHash = hashSeed (fillSeed, 777);
        const int archIdx = static_cast<int> (barHash % 4);

        switch (artist)
        {
            case ArtistStyle::Masego:     buildMasegoBar     (events, role, 7, archIdx, true, true, true, barHash); break;
            case ArtistStyle::FKJ:        buildFKJBar        (events, role, 7, archIdx, true, true, true, barHash); break;
            case ArtistStyle::Bonobo:     buildBonoboBar     (events, role, 7, archIdx, true, true, true, barHash); break;
            case ArtistStyle::Kiasmos:    buildKiasmosBar    (events, role, 7, archIdx, true, true, true, barHash); break;
            case ArtistStyle::Fisher:     buildFisherBar     (events, role, 7, archIdx, true, true, true, barHash); break;
            case ArtistStyle::Burial:     buildBurialBar     (events, role, 7, archIdx, true, true, true, barHash); break;
            case ArtistStyle::Classic909: buildClassic909Bar (events, role, 7, archIdx, true, true, true, barHash); break;
            case ArtistStyle::UKGarage:
            default:                      buildUKGarageBar   (events, role, 7, archIdx, true, true, true, barHash); break;
        }

        const float effComp = juce::jmax (75.0f, complexity);
        for (int s = 0; s < 16; ++s)
        {
            pat.steps[static_cast<size_t>(s)] = DrumStepData{};
            pat.steps[static_cast<size_t>(16 + s)] = DrumStepData{};
        }

        for (const auto& ev : events)
        {
            if (effComp >= ev.activationThreshold)
            {
                const int s = juce::jlimit (0, 15, ev.stepInBar);
                DrumStepData st;
                st.active       = true;
                st.articulation = juce::jlimit (0, 3, ev.articulation);
                st.velocity     = juce::jlimit (1, 127, ev.velocity);
                st.accent       = ev.accent;
                st.flam         = ev.flam;
                st.ratchet      = juce::jlimit (1, 4, ev.ratchet);
                st.microNudgeMs = ev.microNudgeMs;
                st.gate         = ev.gate;

                pat.steps[static_cast<size_t>(s)] = st;
                pat.steps[static_cast<size_t>(16 + s)] = st;
                pat.phraseSteps[static_cast<size_t>(7 * 16 + s)] = st;
            }
        }
    }

private:
    static void addHit (std::vector<CandidateDrumEvent>& events, int bar, int step, float thresh,
                        int artic, int vel, bool acc = false, bool flam = false, int ratch = 1,
                        float nudgeMs = 0.0f, float gate = 0.45f)
    {
        CandidateDrumEvent e;
        e.bar = bar;
        e.stepInBar = juce::jlimit (0, 15, step);
        e.activationThreshold = thresh;
        e.articulation = artic;
        e.velocity = juce::jlimit (1, 127, vel);
        e.accent = acc;
        e.flam = flam;
        e.ratchet = ratch;
        e.microNudgeMs = nudgeMs;
        e.gate = gate;
        events.push_back (e);
    }

    //==========================================================================
    // 1. MASEGO (TrapHouseJazz: Neo-Soul Dilla Pocket + Trap Hi-Hat Rolls)
    //    Analyzed tracks: "Tadow", "Navajo", "Yamz", "Mystery Lady"
    //==========================================================================
    static void buildMasegoBar (std::vector<CandidateDrumEvent>& ev, DrumRole role, int bar, int arch,
                                bool isEven, bool isTurn4, bool isFill8, uint32_t h)
    {
        if (role == DrumRole::KickSub)
        {
            // Deep Neo-Soul/Trap Kick: Heavy Beat 1 + laid-back ghost pickups + syncopated step 7/10 bounce
            addHit (ev, bar, 0,  0.0f,  1, 124, true,  false, 1, 0.0f);  // Downbeat punch kick
            if (arch == 0 || arch == 2) // "Navajo / Tadow" pocket
            {
                addHit (ev, bar, 7,  15.0f, 0, 108, false, false, 1, +6.5f); // Syncopated pre-beat-3 push
                addHit (ev, bar, 10, 0.0f,  0, 116, true,  false, 1, +3.0f); // Core Neo-Soul 2-and bounce
            }
            else // "Yamz / Mystery Lady" bounce
            {
                addHit (ev, bar, 6,  10.0f, 0, 112, false, false, 1, +4.0f);
                addHit (ev, bar, 9,  20.0f, 0, 106, false, false, 1, +7.0f);
                addHit (ev, bar, 11, 35.0f, 0, 114, true,  false, 1, +4.0f);
            }
            // Dilla-style late ghost pickup kicks
            addHit (ev, bar, 3,  42.0f, 2, 68,  false, false, 1, +10.0f);
            if (isEven || isTurn4)
                addHit (ev, bar, 14, 30.0f, 0, 102, false, false, 1, +5.0f);
            if (isTurn4 || isFill8 || (h % 3 == 0))
                addHit (ev, bar, 15, 52.0f, 2, 78,  false, true,  1, +11.0f); // Late pickup into bar 1
        }
        else if (role == DrumRole::SnareRim)
        {
            // Laid-back Rimshot / Snare on 2 & 4 (+8.5ms behind the grid!) + lush ghost notes
            const int mainArt = (arch % 2 == 0) ? 1 : 0; // Rimshot (Navajo) or Crisp Neo-Soul Snare
            addHit (ev, bar, 4,  0.0f,  mainArt, 116, true,  false,   1, +8.5f);
            addHit (ev, bar, 12, 0.0f,  0,       122, true,  isEven,  1, +9.5f); // Flam on beat 4 in even bars!

            // Neo-Soul Ghost Snare / Rim conversation
            addHit (ev, bar, 7,  28.0f, 3, 44, false, false, 1, +11.0f);
            addHit (ev, bar, 9,  22.0f, 3, 48, false, false, 1, +9.0f);
            addHit (ev, bar, 15, 45.0f, 3, 54, false, false, 1, +12.0f);
            if (isEven)
                addHit (ev, bar, 2,  58.0f, 1, 52, false, false, 1, +7.0f);

            if (isFill8)
            {
                // Masego Live Jazz-Trap Snare/Rim Turnaround on Bar 8
                addHit (ev, bar, 11, 35.0f, 1, 92,  false, false, 1, +6.0f);
                addHit (ev, bar, 13, 30.0f, 3, 76,  false, false, 2, +4.0f);
                addHit (ev, bar, 14, 20.0f, 0, 108, true,  true,  1, +5.0f);
                addHit (ev, bar, 15, 25.0f, 1, 116, true,  false, 2, +7.0f);
            }
        }
        else if (role == DrumRole::HatsCymbal)
        {
            // Swung 8th/16th Hi-Hats + Signature Trap Triplet Rolls (ratchet 3x/4x) + Sassy Open Hat Bark
            for (int s = 0; s < 16; s += 2)
            {
                if (s == 2 && (isEven || arch == 1))
                {
                    // Sassy offbeat Open Hat bark on step 2
                    addHit (ev, bar, 2, 18.0f, 1, 106, true, false, 1, +4.0f, 0.65f);
                }
                else if (s == 14 && (isTurn4 || isFill8 || arch == 0))
                {
                    // Open Hat lift at end of bar
                    addHit (ev, bar, 14, 15.0f, 1, 108, true, false, 1, +5.0f, 0.70f);
                }
                else
                {
                    addHit (ev, bar, s, 0.0f, 0, (s % 4 == 0) ? 96 : 82, (s == 0), false, 1, +2.5f);
                }
            }
            // Trap Ratchet Rolls & Ghost 16th Hats
            addHit (ev, bar, 3,  38.0f, 0, 74, false, false, 3, +3.0f); // 3x Trap triplet roll before snare!
            addHit (ev, bar, 7,  50.0f, 0, 66, false, false, 2, +4.0f);
            addHit (ev, bar, 11, 32.0f, 0, 78, false, false, (isEven ? 3 : 2), +3.5f);
            addHit (ev, bar, 15, 25.0f, 0, 86, true,  false, (isFill8 ? 4 : 3), +2.0f); // 4x or 3x Trap turnaround roll
            addHit (ev, bar, 5,  64.0f, 2, 52, false, false, 1, +6.0f); // Pedal hat ghost
        }
        else // PercFoley
        {
            // Finger Snaps, Bossa Jazz Wood/Clave & Conga Bounce
            addHit (ev, bar, 4,  20.0f, 3, 104, false, true,  1, +11.0f); // Layered Finger Snap with late flam!
            addHit (ev, bar, 12, 15.0f, 3, 112, true,  false, 1, +12.0f);
            // Syncopated Jazz/Bossa Woodblock & Shaker
            addHit (ev, bar, 0,  35.0f, 0, 72,  false, false, 1, +3.0f);
            addHit (ev, bar, 3,  25.0f, 1, 88,  false, false, 1, +6.0f);
            addHit (ev, bar, 6,  18.0f, 1, 94,  true,  false, 1, +5.0f);
            addHit (ev, bar, 10, 30.0f, 2, 86,  false, false, 1, +7.0f); // Warm Conga/Tom bounce
            addHit (ev, bar, 13, 48.0f, 2, 92,  false, false, 1, +8.0f);
            if (isTurn4 || isFill8)
            {
                addHit (ev, bar, 14, 22.0f, 2, 106, true, false, 1, +5.0f);
                addHit (ev, bar, 15, 22.0f, 1, 114, true, false, 2, +6.0f);
            }
        }
    }

    //==========================================================================
    // 2. FKJ (French Kiwi Juice — Neo-Soul / Nu-Jazz / Live Loop Groove)
    //    Analyzed tracks: "Ylang Ylang", "Vibin' Out", "Skyline", "Lying Together"
    //==========================================================================
    static void buildFKJBar (std::vector<CandidateDrumEvent>& ev, DrumRole role, int bar, int arch,
                             bool isEven, bool isTurn4, bool isFill8, uint32_t h)
    {
        juce::ignoreUnused (h);
        if (role == DrumRole::KickSub)
        {
            // Warm, rounded French-Touch / Neo-Soul Kick with signature double-kick pickups
            addHit (ev, bar, 0,  0.0f,  0, 120, true,  false, 1, 0.0f);
            addHit (ev, bar, 3,  38.0f, 2, 66,  false, false, 1, +8.0f); // Velvet ghost pickup
            if (arch % 2 == 0)
            {
                addHit (ev, bar, 8,  10.0f, 0, 110, false, false, 1, +3.0f);
                addHit (ev, bar, 11, 22.0f, 0, 104, false, false, 1, +6.5f);
                addHit (ev, bar, 14, 30.0f, 0, 98,  false, false, 1, +5.0f);
            }
            else
            {
                addHit (ev, bar, 6,  14.0f, 0, 106, false, false, 1, +5.0f);
                addHit (ev, bar, 10, 0.0f,  0, 114, true,  false, 1, +4.0f);
            }
            // Signature FKJ double-kick turnaround (steps 13 & 15)
            if (isEven || isTurn4 || isFill8)
            {
                addHit (ev, bar, 13, 45.0f, 2, 74,  false, false, 1, +9.0f);
                addHit (ev, bar, 15, 28.0f, 0, 102, false, false, 1, +7.5f);
            }
        }
        else if (role == DrumRole::SnareRim)
        {
            // Silky layered Clap + Woody Rimshot on 2 & 4 with lazy flams & brush ghosts
            addHit (ev, bar, 4,  0.0f,  1, 112, true,  false, 1, +7.0f);  // Woody Rimshot on 2
            addHit (ev, bar, 12, 0.0f,  2, 118, true,  true,  1, +8.5f);  // Lush Flam Clap/Snare on 4!
            addHit (ev, bar, 2,  52.0f, 3, 40,  false, false, 1, +6.0f);
            addHit (ev, bar, 7,  24.0f, 3, 46,  false, false, 1, +9.5f);
            addHit (ev, bar, 9,  32.0f, 3, 42,  false, false, 1, +8.0f);
            addHit (ev, bar, 11, 58.0f, 1, 56,  false, false, 1, +7.0f);
            addHit (ev, bar, 15, 36.0f, 3, 52,  false, false, 1, +10.0f);

            if (isFill8)
            {
                addHit (ev, bar, 10, 30.0f, 1, 88,  false, false, 1, +5.0f);
                addHit (ev, bar, 13, 25.0f, 3, 72,  false, false, 1, +8.0f);
                addHit (ev, bar, 14, 18.0f, 1, 104, true,  true,  1, +6.0f);
                addHit (ev, bar, 15, 18.0f, 0, 114, true,  false, 1, +8.0f);
            }
        }
        else if (role == DrumRole::HatsCymbal)
        {
            // Humanized 16th Nu-Jazz Hat/Shaker Groove with strong velocity breathing
            static const int kFkjHatVel[16] = {
                94, 46, 82, 54, 90, 44, 86, 58,
                92, 48, 84, 52, 88, 50, 96, 62
            };
            for (int s = 0; s < 16; ++s)
            {
                const bool isEighth = (s % 2 == 0);
                const float thresh = isEighth ? 0.0f : ((s == 3 || s == 7 || s == 11 || s == 15) ? 26.0f : 48.0f);
                int art = 0;
                if (s == 14 && (isEven || isTurn4)) art = 1; // Half-open hat sigh
                else if (s == 6 && arch == 2)       art = 1;
                else if (s == 4 || s == 12)         art = 2; // Tight pedal chick under snare
                addHit (ev, bar, s, thresh, art, kFkjHatVel[s], (s == 0 || s == 14), false, 1, isEighth ? +2.0f : +5.5f);
            }
        }
        else // PercFoley
        {
            // Live-Looped Bongo/Conga Slaps, Shaker Offbeats & Clav Wood Taps
            addHit (ev, bar, 2,  12.0f, 0, 84,  false, false, 1, +4.0f); // Offbeat shaker
            addHit (ev, bar, 6,  12.0f, 0, 88,  false, false, 1, +4.0f);
            addHit (ev, bar, 10, 12.0f, 0, 84,  false, false, 1, +4.0f);
            addHit (ev, bar, 14, 12.0f, 0, 90,  true,  false, 1, +4.0f);

            addHit (ev, bar, 3,  28.0f, 2, 86,  false, false, 1, +6.0f); // Bongo/Conga slap
            addHit (ev, bar, 5,  44.0f, 1, 78,  false, false, 1, +5.0f); // Wood tap
            addHit (ev, bar, 7,  34.0f, 2, 94,  true,  false, 1, +7.0f);
            addHit (ev, bar, 11, 40.0f, 1, 82,  false, false, 1, +6.0f);
            addHit (ev, bar, 15, 25.0f, 3, 96,  false, true,  1, +8.0f); // Foley snap pickup
        }
    }

    //==========================================================================
    // 3. BONOBO (Organic Downtempo / Breakbeat / Foley Electronica)
    //    Analyzed tracks: "Cirrus", "Kerala", "Kiara", "Kong"
    //==========================================================================
    static void buildBonoboBar (std::vector<CandidateDrumEvent>& ev, DrumRole role, int bar, int arch,
                                bool isEven, bool isTurn4, bool isFill8, uint32_t h)
    {
        juce::ignoreUnused (h);
        if (role == DrumRole::KickSub)
        {
            // Organic Broken-Beat / Downtempo Kick (avoids rigid 4x4, flows like live drummer)
            addHit (ev, bar, 0,  0.0f,  1, 120, true,  false, 1, 0.0f);
            if (arch % 2 == 0) // "Cirrus / Kerala" broken beat
            {
                addHit (ev, bar, 6,  15.0f, 0, 104, false, false, 1, +2.5f);
                addHit (ev, bar, 10, 0.0f,  0, 114, true,  false, 1, +1.5f);
                addHit (ev, bar, 3,  42.0f, 2, 72,  false, false, 1, +4.0f);
            }
            else // "Kiara / Kong" breakbeat pulse
            {
                addHit (ev, bar, 3,  18.0f, 0, 102, false, false, 1, +3.0f);
                addHit (ev, bar, 8,  0.0f,  0, 116, true,  false, 1, 0.0f);
                addHit (ev, bar, 10, 24.0f, 0, 108, false, false, 1, +2.0f);
            }
            if (isEven || isTurn4)
                addHit (ev, bar, 14, 32.0f, 2, 82,  false, false, 1, +3.5f);
            if (isFill8)
                addHit (ev, bar, 15, 38.0f, 2, 88,  false, false, 1, +4.0f);
        }
        else if (role == DrumRole::SnareRim)
        {
            // Acoustic Snare & Rim on 2 & 4 + Funky Drummer / Amen Ghost-Note Lattice!
            addHit (ev, bar, 4,  0.0f,  0, 116, true,  false, 1, +2.0f);
            addHit (ev, bar, 12, 0.0f,  0, 120, true,  false, 1, +2.5f);

            // Signature Bonobo breakbeat ghost snares (steps 7, 9, 11, 14, 15)
            addHit (ev, bar, 7,  18.0f, 3, 46,  false, false, 1, +4.0f);
            addHit (ev, bar, 9,  18.0f, 3, 42,  false, false, 1, +3.5f);
            addHit (ev, bar, 11, 45.0f, 1, 64,  false, false, 1, +2.0f); // Woody rim accent
            addHit (ev, bar, 15, 28.0f, 3, 52,  false, false, 1, +4.5f);
            addHit (ev, bar, 1,  62.0f, 3, 38,  false, false, 1, +3.0f);

            if (isTurn4 || isFill8)
            {
                // Rolling acoustic breakbeat snare/rim turnaround
                addHit (ev, bar, 13, 25.0f, 3, 68,  false, false, 1, +2.0f);
                addHit (ev, bar, 14, 20.0f, 1, 98,  true,  true,  1, +1.5f);
                addHit (ev, bar, 15, 20.0f, 0, 110, true,  false, 2, +2.0f);
            }
        }
        else if (role == DrumRole::HatsCymbal)
        {
            // Continuous Organic 16th Shaker/Hat Weave with Undulating Velocity Wave & Ride Bells
            static const int kBonoboWave[16] = {
                92, 54, 78, 62, 88, 50, 98, 64,
                90, 56, 82, 60, 86, 52, 104, 68
            };
            for (int s = 0; s < 16; ++s)
            {
                const float thresh = (s % 2 == 0) ? 0.0f : 22.0f;
                int art = 0;
                if (s == 6 || s == 14) art = (s == 14) ? 1 : 3; // Open Hat on 14, Ride Bell on 6
                else if (s == 0 && isEven) art = 3;             // Ride Bell downbeat shimmer
                addHit (ev, bar, s, thresh, art, kBonoboWave[s], (s == 6 || s == 14), false, 1, (s % 2 == 1) ? +3.0f : 0.0f);
            }
        }
        else // PercFoley
        {
            // "Cirrus" Kalimba-Style Polyrhythmic Woodblocks (3-over-4 grouping: 0, 3, 6, 9, 12, 14) + Found Foley
            addHit (ev, bar, 0,  15.0f, 1, 92,  true,  false, 1, 0.0f);
            addHit (ev, bar, 3,  15.0f, 1, 84,  false, false, 1, +2.0f);
            addHit (ev, bar, 6,  10.0f, 1, 96,  true,  false, 1, +1.5f);
            addHit (ev, bar, 9,  20.0f, 1, 82,  false, false, 1, +2.5f);
            addHit (ev, bar, 12, 25.0f, 2, 90,  false, false, 1, +1.0f); // Low acoustic tom
            addHit (ev, bar, 14, 15.0f, 2, 102, true,  false, 1, +2.0f);
            // Found-sound foley offbeats
            addHit (ev, bar, 2,  40.0f, 3, 74,  false, false, 1, -2.0f);
            addHit (ev, bar, 7,  50.0f, 0, 68,  false, false, 1, +3.5f);
            addHit (ev, bar, 11, 35.0f, 3, 80,  false, true,  1, -1.5f);
            if (isFill8)
                addHit (ev, bar, 15, 20.0f, 2, 112, true, false, 2, +2.0f);
        }
    }

    //==========================================================================
    // 4. KIASMOS (Hypnotic Pulse / Minimalist Neo-Classical Electronica)
    //    Analyzed tracks: "Looped", "Blurred", "Thrown", "Swayed", "Burnt"
    //==========================================================================
    static void buildKiasmosBar (std::vector<CandidateDrumEvent>& ev, DrumRole role, int bar, int arch,
                                 bool isEven, bool isTurn4, bool isFill8, uint32_t h)
    {
        juce::ignoreUnused (h);
        if (role == DrumRole::KickSub)
        {
            // Deep Felt 4-on-the-Floor Minimal Techno Heartbeat + Subtle Chamber Pickup Kicks
            addHit (ev, bar, 0,  0.0f,  1, 118, true,  false, 1, 0.0f);
            addHit (ev, bar, 4,  0.0f,  0, 112, false, false, 1, 0.0f);
            addHit (ev, bar, 8,  0.0f,  0, 116, true,  false, 1, 0.0f);
            if (!isFill8) // On Bar 8 beat 4, subtle breath before the loop restarts
                addHit (ev, bar, 12, 0.0f, 0, 112, false, false, 1, 0.0f);

            // Hypnotic low-velocity ghost kicks ("Looped / Thrown")
            addHit (ev, bar, 7,  24.0f, 2, 68,  false, false, 1, +3.0f);
            addHit (ev, bar, 14, 36.0f, 2, 74,  false, false, 1, +2.0f);
            if (isEven || isTurn4 || arch == 1)
                addHit (ev, bar, 11, 44.0f, 2, 64, false, false, 1, +3.5f);
            if (isTurn4 || isFill8)
                addHit (ev, bar, 15, 30.0f, 2, 82, false, false, 1, +2.5f);
        }
        else if (role == DrumRole::SnareRim)
        {
            // Textural Brush / Paper-Crunch Snare & Rimshot + Delicate 16th Ghost Ticks
            addHit (ev, bar, 4,  0.0f,  1, 106, true,  false, 1, +1.5f); // Felt rim/snare
            addHit (ev, bar, 12, 0.0f,  2, 114, true,  isTurn4, 1, +2.0f); // Textural wide clap/snare
            // Syncopated minimal rim answer
            addHit (ev, bar, 9,  26.0f, 3, 48,  false, false, 1, +3.0f);
            addHit (ev, bar, 14, 20.0f, 1, 78,  false, false, 1, +1.5f);
            addHit (ev, bar, 3,  48.0f, 3, 44,  false, false, 1, +2.5f);
            addHit (ev, bar, 6,  55.0f, 3, 52,  false, false, 1, -1.5f);
            if (isFill8)
            {
                addHit (ev, bar, 11, 25.0f, 1, 88,  false, false, 2, +1.0f);
                addHit (ev, bar, 13, 25.0f, 3, 72,  false, false, 2, +1.5f);
                addHit (ev, bar, 15, 18.0f, 1, 104, true,  false, 3, +1.0f); // 3x minimal micro-click burst!
            }
        }
        else if (role == DrumRole::HatsCymbal)
        {
            // Relentless Hypnotic 16th Pulse with Neo-Classical Dynamic Wave & Micro-Ratchets
            static const int kKiasmosSwell[16] = {
                68, 54, 88, 62, 72, 58, 96, 66,
                74, 60, 92, 64, 76, 62, 106, 78
            };
            for (int s = 0; s < 16; ++s)
            {
                const float thresh = (s % 2 == 0) ? 0.0f : 16.0f;
                int ratch = 1;
                if (s == 3 && isEven)                  ratch = 2; // Micro-glitch double click
                else if (s == 11 && (isTurn4 || arch == 2)) ratch = 2;
                else if (s == 15 && (isTurn4 || isFill8))   ratch = 3;

                const int art = (s == 2 || s == 6 || s == 10 || s == 14) ? ((s == 14) ? 1 : 0) : 2;
                addHit (ev, bar, s, thresh, art, kKiasmosSwell[s], (s == 6 || s == 14), false, ratch, (s % 2 == 1) ? +1.8f : -0.4f);
            }
        }
        else // PercFoley
        {
            // Polymetric Chamber Wood Clicks, Felt Toms & Foley Crackle (Steps 0, 2, 5, 8, 11, 14)
            addHit (ev, bar, 2,  10.0f, 1, 88,  false, false, 1, +1.0f);
            addHit (ev, bar, 5,  18.0f, 2, 84,  false, false, 1, +2.0f); // Muted felt tom
            addHit (ev, bar, 8,  30.0f, 3, 76,  false, false, 1, -1.5f); // Foley vinyl/wood snap
            addHit (ev, bar, 11, 14.0f, 2, 94,  true,  false, 1, +1.5f);
            addHit (ev, bar, 14, 10.0f, 1, 98,  true,  false, (isEven ? 2 : 1), +1.0f);
            addHit (ev, bar, 7,  46.0f, 3, 68,  false, false, 2, +2.5f);
            if (isTurn4 || isFill8)
                addHit (ev, bar, 15, 22.0f, 3, 104, true, false, 3, +1.0f);
        }
    }

    //==========================================================================
    // 5. FISHER (Tech House / Rolling Club Weapon)
    //    Analyzed tracks: "Losing It", "Stop It", "Take It Off", "You Little Beauty"
    //==========================================================================
    static void buildFisherBar (std::vector<CandidateDrumEvent>& ev, DrumRole role, int bar, int arch,
                                bool isEven, bool isTurn4, bool isFill8, uint32_t h)
    {
        juce::ignoreUnused (h);
        if (role == DrumRole::KickSub)
        {
            // Dead-on-grid 909 Club 4x4 Kick (0.0ms nudge for total sub phase lock!)
            addHit (ev, bar, 0,  0.0f, 1, 127, true, false, 1, 0.0f, 0.55f);
            addHit (ev, bar, 4,  0.0f, 1, 126, true, false, 1, 0.0f, 0.55f);
            if (!isFill8) // Iconic Fisher Bar-8 Pre-Drop Kick Cut on beats 3 & 4!
            {
                addHit (ev, bar, 8,  0.0f, 1, 127, true, false, 1, 0.0f, 0.55f);
                addHit (ev, bar, 12, 0.0f, 1, 126, true, false, 1, 0.0f, 0.55f);
            }
            // Rolling 16th Tech-House Sub-Kick Rumble Pickup
            addHit (ev, bar, 15, 28.0f, 2, 88, false, false, 1, 0.0f, 0.35f);
            if (isEven || isTurn4 || arch == 1)
                addHit (ev, bar, 7, 45.0f, 2, 82, false, false, 1, 0.0f, 0.35f);
        }
        else if (role == DrumRole::SnareRim)
        {
            // Snappy 909 Club Clap on 4 & 12 + Syncopated Snare Drops & Bar 8 Riser Roll
            addHit (ev, bar, 4,  0.0f, 2, 125, true, false, 1, 0.0f);
            addHit (ev, bar, 12, 0.0f, 2, 127, true, false, 1, 0.0f);

            // Tech-house syncopated snare/rim hooks
            addHit (ev, bar, 7,  36.0f, 0, 74, false, false, 1, +1.0f);
            addHit (ev, bar, 15, 24.0f, 0, 86, false, false, 1, +1.0f);
            if (isEven)
                addHit (ev, bar, 1, 56.0f, 3, 58, false, false, 1, +1.0f);

            if (isTurn4)
            {
                addHit (ev, bar, 14, 22.0f, 0, 108, true, false, 2, 0.0f);
                addHit (ev, bar, 15, 22.0f, 2, 118, true, false, 2, 0.0f);
            }
            else if (isFill8)
            {
                // Classic Fisher Pre-Drop Snare/Clap Build Roll across Beats 3 & 4!
                addHit (ev, bar, 8,  15.0f, 0, 96,  false, false, 1, 0.0f);
                addHit (ev, bar, 9,  20.0f, 0, 100, false, false, 1, 0.0f);
                addHit (ev, bar, 10, 15.0f, 0, 106, true,  false, 1, 0.0f);
                addHit (ev, bar, 11, 20.0f, 0, 110, false, false, 1, 0.0f);
                addHit (ev, bar, 12, 0.0f,  2, 120, true,  false, 2, 0.0f);
                addHit (ev, bar, 13, 15.0f, 0, 122, true,  false, 2, 0.0f);
                addHit (ev, bar, 14, 10.0f, 2, 126, true,  true,  2, 0.0f); // Peak clap/snare hit; step 15 silent for massive Bar 1 drop!
            }
        }
        else if (role == DrumRole::HatsCymbal)
        {
            // Driving 909 Offbeat Open Hi-Hat (2, 6, 10, 14) + Tight Rolling 16th Closed Hats
            for (int s = 0; s < 16; ++s)
            {
                if (s % 4 == 2)
                {
                    // Iconic 909 Open Hat on every offbeat!
                    addHit (ev, bar, s, 0.0f, 1, 124, true, false, 1, 0.0f, 0.70f);
                }
                else if (s % 4 == 0)
                {
                    // Closed Hat or Ride Cymbal on downbeats
                    addHit (ev, bar, s, 20.0f, (isEven && s == 0) ? 3 : 0, 88, false, false, 1, 0.0f);
                }
                else
                {
                    // Rolling 16th closed/pedal hats
                    const float thresh = (s == 3 || s == 7 || s == 11 || s == 15) ? 18.0f : 38.0f;
                    addHit (ev, bar, s, thresh, (s % 4 == 1) ? 2 : 0, 76, false, false, 1, +1.5f);
                }
            }
        }
        else // PercFoley
        {
            // Signature Fisher Rolling Low-Tom / Conga / Latin Tech-House Percussion Hook
            addHit (ev, bar, 3,  10.0f, 2, 112, true,  false, 1, +1.0f); // Low Tom syncopated bounce
            addHit (ev, bar, 6,  15.0f, 2, 116, true,  false, 1, 0.0f);  // Offbeat Tom punch
            addHit (ev, bar, 11, 12.0f, 2, 114, true,  false, 1, +1.0f);
            addHit (ev, bar, 14, 20.0f, 1, 106, false, false, 1, 0.0f);  // Cowbell / Woodblock stab
            // Shaker 16th drive
            addHit (ev, bar, 1,  32.0f, 0, 82,  false, false, 1, +1.5f);
            addHit (ev, bar, 5,  32.0f, 0, 84,  false, false, 1, +1.5f);
            addHit (ev, bar, 9,  28.0f, 1, 96,  false, false, 1, +1.0f);
            addHit (ev, bar, 13, 32.0f, 0, 86,  false, false, 1, +1.5f);
            if (isTurn4 || isFill8)
                addHit (ev, bar, 15, 18.0f, 3, 118, true, true, 1, 0.0f);
        }
    }

    //==========================================================================
    // 6. BURIAL (Untrue 2-Step / Dark UK Garage / Foley Dubstep)
    //    Analyzed tracks: "Archangel", "Untrue", "Ghost Hardware", "Near Dark"
    //==========================================================================
    static void buildBurialBar (std::vector<CandidateDrumEvent>& ev, DrumRole role, int bar, int arch,
                                bool isEven, bool isTurn4, bool isFill8, uint32_t h)
    {
        juce::ignoreUnused (h);
        if (role == DrumRole::KickSub)
        {
            // Iconic Unquantized 2-Step UK Garage Kick (Beat 1 + Swung Step 3 + Heavy Syncopated Step 10!)
            addHit (ev, bar, 0,  0.0f,  1, 124, true,  false, 1, 0.0f);
            addHit (ev, bar, 3,  16.0f, 2, 92,  false, false, 1, +12.5f); // Heavily swung late 2-step pickup
            addHit (ev, bar, 10, 0.0f,  1, 122, true,  false, 1, -4.5f);  // Signature early-pushed 2-step kick on step 10!

            if (arch % 2 == 1 || isEven)
                addHit (ev, bar, 7,  32.0f, 2, 84,  false, false, 1, +11.0f);
            if (isTurn4 || isFill8 || arch == 2)
                addHit (ev, bar, 13, 28.0f, 0, 106, false, false, 1, +14.0f); // Lurching late garage kick
        }
        else if (role == DrumRole::SnareRim)
        {
            // Dark Woody Rimshot & Snare on 4 & 12 with Sound Forge Unquantized Micro-Timing & Extra Rim Stabs
            addHit (ev, bar, 4,  0.0f,  1, 118, true,  false, 1, -5.5f); // Slightly early snapping rimshot
            addHit (ev, bar, 12, 0.0f,  0, 122, true,  true,  1, +9.5f); // Late dragged snare/rim with flam!

            // Burial's signature nocturnal ghost rimshots (steps 7, 9, 15)
            addHit (ev, bar, 7,  14.0f, 1, 86,  false, false, 1, +13.5f);
            addHit (ev, bar, 9,  24.0f, 3, 56,  false, false, 1, -7.0f);
            addHit (ev, bar, 15, 20.0f, 1, 94,  true,  false, 1, +15.0f);
            addHit (ev, bar, 2,  52.0f, 3, 48,  false, false, 1, -4.0f);

            if (isFill8)
            {
                addHit (ev, bar, 11, 22.0f, 1, 98,  false, false, 1, +12.0f);
                addHit (ev, bar, 14, 18.0f, 1, 108, true,  true,  1, -6.0f);
                addHit (ev, bar, 15, 18.0f, 0, 116, true,  false, 2, +14.0f);
            }
        }
        else if (role == DrumRole::HatsCymbal)
        {
            // Broken 2-Step Skip-Hats with Heavy Shuffle & Metallic Open-Hat Sighs
            addHit (ev, bar, 2,  0.0f,  1, 108, true,  false, 1, -3.0f, 0.65f); // Offbeat Open Hat
            addHit (ev, bar, 3,  12.0f, 0, 84,  false, false, 1, +12.0f);       // Swung skip-hat
            addHit (ev, bar, 6,  0.0f,  0, 102, true,  false, 1, -2.0f);
            addHit (ev, bar, 7,  26.0f, 2, 72,  false, false, 1, +13.0f);
            addHit (ev, bar, 10, 0.0f,  1, 112, true,  false, 1, -4.0f, 0.65f);
            addHit (ev, bar, 11, 16.0f, 0, 88,  false, false, 1, +12.5f);
            addHit (ev, bar, 14, 0.0f,  0, 104, false, false, 1, -2.0f);
            addHit (ev, bar, 15, 18.0f, 2, 78,  false, false, (isTurn4 ? 2 : 1), +14.0f);
            addHit (ev, bar, 0,  45.0f, 3, 76,  false, false, 1, 0.0f);         // Dark ride bell
        }
        else // PercFoley
        {
            // Shell-Casing & Zippo-Lighter Foley Clicks, Rain Shakers & Sub-Tom Drops
            addHit (ev, bar, 1,  15.0f, 3, 92,  true,  false, 2, +11.0f); // 2x Zippo/shell-casing metallic rattle!
            addHit (ev, bar, 5,  22.0f, 0, 74,  false, false, 1, +10.0f); // Rain shaker
            addHit (ev, bar, 8,  18.0f, 2, 98,  true,  false, 1, -5.0f);  // Dark sub-tom drop
            addHit (ev, bar, 11, 14.0f, 3, 88,  false, true,  1, +13.0f); // Flam foley click
            addHit (ev, bar, 13, 34.0f, 0, 78,  false, false, 1, +12.0f);
            addHit (ev, bar, 14, 24.0f, 1, 94,  true,  false, (isFill8 ? 3 : 1), -4.0f);
        }
    }

    //==========================================================================
    // 7. CLASSIC 909 HOUSE (Chicago / Deep House Foundation)
    //==========================================================================
    static void buildClassic909Bar (std::vector<CandidateDrumEvent>& ev, DrumRole role, int bar, int arch,
                                    bool isEven, bool isTurn4, bool isFill8, uint32_t h)
    {
        juce::ignoreUnused (arch, h);
        if (role == DrumRole::KickSub)
        {
            addHit (ev, bar, 0,  0.0f,  1, 124, true);
            addHit (ev, bar, 4,  0.0f,  0, 120);
            addHit (ev, bar, 8,  0.0f,  1, 122, true);
            addHit (ev, bar, 12, 0.0f,  0, 120);
            addHit (ev, bar, 14, 30.0f, 2, 92);
            if (isTurn4 || isFill8)
                addHit (ev, bar, 15, 25.0f, 2, 98);
        }
        else if (role == DrumRole::SnareRim)
        {
            addHit (ev, bar, 4,  0.0f,  2, 120, true);
            addHit (ev, bar, 12, 0.0f,  2, 124, true);
            addHit (ev, bar, 7,  25.0f, 1, 78);
            addHit (ev, bar, 9,  35.0f, 3, 56);
            if (isEven || isTurn4 || isFill8)
                addHit (ev, bar, 15, 22.0f, 1, 92, false, isFill8, isFill8 ? 2 : 1);
        }
        else if (role == DrumRole::HatsCymbal)
        {
            for (int s = 0; s < 16; ++s)
            {
                if (s % 4 == 2)
                    addHit (ev, bar, s, 0.0f, 1, 118, true, false, 1, 0.0f, 0.65f);
                else
                    addHit (ev, bar, s, (s % 2 == 0) ? 15.0f : 32.0f, (s % 4 == 0 && isEven) ? 3 : 0, (s % 2 == 0) ? 86 : 68);
            }
        }
        else
        {
            addHit (ev, bar, 2,  18.0f, 0, 88);
            addHit (ev, bar, 3,  20.0f, 2, 96, true);
            addHit (ev, bar, 6,  18.0f, 0, 90);
            addHit (ev, bar, 10, 18.0f, 2, 102, true);
            addHit (ev, bar, 11, 30.0f, 1, 88);
            addHit (ev, bar, 14, 18.0f, 2, 106, true);
        }
    }

    //==========================================================================
    // 8. UK GARAGE CLUB (Disclosure / Fred again.. 2-Step Bounce)
    //==========================================================================
    static void buildUKGarageBar (std::vector<CandidateDrumEvent>& ev, DrumRole role, int bar, int arch,
                                  bool isEven, bool isTurn4, bool isFill8, uint32_t h)
    {
        juce::ignoreUnused (arch, h);
        if (role == DrumRole::KickSub)
        {
            addHit (ev, bar, 0,  0.0f,  1, 124, true);
            addHit (ev, bar, 3,  20.0f, 0, 104, false, false, 1, +4.0f);
            addHit (ev, bar, 10, 0.0f,  1, 122, true);
            if (isEven || isTurn4)
                addHit (ev, bar, 6,  35.0f, 2, 86);
            if (isTurn4 || isFill8)
                addHit (ev, bar, 13, 25.0f, 0, 110, false, false, 1, +5.0f);
        }
        else if (role == DrumRole::SnareRim)
        {
            addHit (ev, bar, 4,  0.0f,  0, 122, true);
            addHit (ev, bar, 12, 0.0f,  0, 124, true);
            addHit (ev, bar, 7,  15.0f, 1, 88,  false, false, 1, +5.0f);
            addHit (ev, bar, 9,  20.0f, 3, 64,  false, false, 1, +4.0f);
            addHit (ev, bar, 15, 25.0f, 1, 96,  true,  isFill8, isFill8 ? 2 : 1, +5.0f);
        }
        else if (role == DrumRole::HatsCymbal)
        {
            addHit (ev, bar, 2,  0.0f,  1, 114, true, false, 1, 0.0f, 0.65f);
            addHit (ev, bar, 3,  18.0f, 0, 86,  false, false, 1, +5.0f);
            addHit (ev, bar, 6,  0.0f,  1, 112, true, false, 1, 0.0f, 0.65f);
            addHit (ev, bar, 8,  25.0f, 0, 88);
            addHit (ev, bar, 10, 0.0f,  1, 116, true, false, 1, 0.0f, 0.65f);
            addHit (ev, bar, 11, 20.0f, 0, 84,  false, false, 1, +5.0f);
            addHit (ev, bar, 14, 0.0f,  1, 114, true, false, 1, 0.0f, 0.65f);
            addHit (ev, bar, 15, 28.0f, 2, 78,  false, false, isFill8 ? 3 : 1, +5.0f);
        }
        else
        {
            addHit (ev, bar, 1,  25.0f, 0, 82,  false, false, 1, +4.0f);
            addHit (ev, bar, 3,  18.0f, 1, 96,  true,  false, 1, +5.0f);
            addHit (ev, bar, 6,  22.0f, 2, 102, false, false, 1, 0.0f);
            addHit (ev, bar, 11, 20.0f, 1, 94,  false, false, 1, +5.0f);
            addHit (ev, bar, 14, 15.0f, 3, 106, true,  true,  1, 0.0f);
        }
    }
};

} // namespace DrumForge
