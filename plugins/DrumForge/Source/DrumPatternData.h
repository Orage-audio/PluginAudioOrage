#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <vector>
#include <cmath>

namespace DrumForge
{

static constexpr int kMaxSteps = 32;
static constexpr int kFullPhraseSteps = 128; // 8 Bars * 16 Steps for 8-Bar Evolving Groove & Fills
static constexpr int kNumTracks = 4;

//==============================================================================
// 8 Curated Artist & Genre Styles (6 Core Analyzed Artists + 2 Club Foundations)
//==============================================================================
enum class ArtistStyle : int
{
    Masego = 0,       // Masego (TrapHouseJazz: Laid-back Neo-Soul pocket + Trap hat rolls & ghost rim)
    FKJ,              // FKJ (Neo-Soul Live Loop: Silky swing, double-kick pickups, clap+rim & shaker wave)
    Bonobo,           // Bonobo (Organic Downtempo: Broken-beat kick, Funky Drummer ghost snares, wood/foley)
    Kiasmos,          // Kiasmos (Hypnotic Minimal Pulse: Deep felt 4x4, brush/crunch snare, micro-ratchet clicks)
    Fisher,           // Fisher (Tech House: Tight 909 4x4 club kick, snappy clap, offbeat open hat & low-tom hook)
    Burial,           // Burial (Untrue 2-Step: Unquantized 62% shuffle, lurching rimshots, shell/lighter foley)
    Classic909,       // Classic 909 House (Chicago / Deep House TR-909 groove, conga & ride)
    UKGarage,         // UK Garage Club (Disclosure / Fred again.. 2-step skippy groove)
    Count
};

//==============================================================================
// 4 Dedicated Drum Lane Roles
//==============================================================================
enum class DrumRole : int
{
    KickSub = 0,      // Lane 1: Main Kick, Accented Sub Kick, Ghost Pickup Kick, Double/Alt Kick
    SnareRim,         // Lane 2: Main Snare, Woody Rimshot, Hand Clap, Whispered Ghost Snare
    HatsCymbal,       // Lane 3: Closed Hi-Hat, Open Hi-Hat, Pedal/Choke Hat, Ride/Bell
    PercFoley,        // Lane 4: Shaker/Maraca, Woodblock/Clave, Low-Mid Tom/Conga, Foley/Snap/Click
    Count
};

//==============================================================================
// MIDI Drum Mapping Mode
//==============================================================================
enum class DrumMapMode : int
{
    AbletonDrumRack    = 0, // Maps all articulations into Ableton's 16 visible pads C1 (36) .. D#2 (51)
    GeneralMidi        = 1, // Standard GM Drum Map (36..76)
    Focused4Pad        = 2, // Each lane triggers strictly its own Base MIDI Note knob (e.g. 36, 38, 42, 47)
    VolcaSample2Multi  = 3, // Korg Volca Sample 2 Multi-Ch (Factory Default: Ch 1..10 = Part 1..10 + CC7 Level Velocity)
    VolcaSample2Single = 4, // Korg Volca Sample 2 Single-Ch Mode (Notes 48..57 = Part 1..10 on selected MIDI Ch)
    Count
};

inline bool isVolcaMapMode (DrumMapMode mode) noexcept
{
    return mode == DrumMapMode::VolcaSample2Multi || mode == DrumMapMode::VolcaSample2Single;
}

inline bool isVolcaMultiChannelMode (DrumMapMode mode) noexcept
{
    return mode == DrumMapMode::VolcaSample2Multi;
}

//==============================================================================
// Articulation Index (0..3) per Role
//==============================================================================
// For KickSub:    0 = Main Kick,   1 = Accent/Hard Kick, 2 = Ghost Pickup Kick, 3 = Sub/Alt Kick
// For SnareRim:   0 = Main Snare,  1 = Rimshot/Stick,    2 = Hand Clap,         3 = Ghost Snare
// For HatsCymbal: 0 = Closed Hat,  1 = Open Hat,         2 = Pedal/Tight Hat,   3 = Ride / Bell
// For PercFoley:  0 = Shaker/Tamb, 1 = Woodblock/Rim,    2 = Low/Mid Tom/Conga, 3 = Foley/Click/Snap

inline juce::String getArticulationBadge (DrumRole role, int articulation)
{
    articulation = juce::jlimit (0, 3, articulation);
    switch (role)
    {
        case DrumRole::KickSub:
        {
            static const char* badges[4] = { "KICK", "K-ACC", "K-GHO", "K-SUB" };
            return badges[articulation];
        }
        case DrumRole::SnareRim:
        {
            static const char* badges[4] = { "SNARE", "RIM", "CLAP", "S-GHO" };
            return badges[articulation];
        }
        case DrumRole::HatsCymbal:
        {
            static const char* badges[4] = { "CL-H", "OP-H", "PED-H", "RIDE" };
            return badges[articulation];
        }
        case DrumRole::PercFoley:
        default:
        {
            static const char* badges[4] = { "SHKR", "WOOD", "TOM", "FOLEY" };
            return badges[articulation];
        }
    }
}

inline juce::String getArticulationFullName (DrumRole role, int articulation)
{
    articulation = juce::jlimit (0, 3, articulation);
    switch (role)
    {
        case DrumRole::KickSub:
        {
            static const char* names[4] = {
                "Main Kick (C1 / 36)",
                "Accent Punch Kick (C1 / 36)",
                "Ghost Pickup Kick (Soft)",
                "Sub / Alt Kick (G1 / 43)"
            };
            return names[articulation];
        }
        case DrumRole::SnareRim:
        {
            static const char* names[4] = {
                "Main Snare (D1 / 38)",
                "Rimshot / Cross-Stick (C#1 / 37)",
                "Hand Clap (D#1 / 39)",
                "Ghost Snare (Soft D1 / E1)"
            };
            return names[articulation];
        }
        case DrumRole::HatsCymbal:
        {
            static const char* names[4] = {
                "Closed Hi-Hat (F#1 / 42)",
                "Open Hi-Hat (A#1 / 46)",
                "Pedal / Foot Hat (G#1 / 44)",
                "Ride / Cymbal Bell (D#2 / 51)"
            };
            return names[articulation];
        }
        case DrumRole::PercFoley:
        default:
        {
            static const char* names[4] = {
                "Shaker / Tambourine (B1 / 47)",
                "Woodblock / Clave (C2 / 48)",
                "Low-Mid Tom / Conga (A1 / 45)",
                "Foley Click / Snap (C#2 / 49)"
            };
            return names[articulation];
        }
    }
}

inline int getDefaultBaseMidiNoteForRole (DrumRole role)
{
    switch (role)
    {
        case DrumRole::KickSub:    return 36; // C1  (Kick)
        case DrumRole::SnareRim:   return 38; // D1  (Snare)
        case DrumRole::HatsCymbal: return 42; // F#1 (Closed Hat)
        case DrumRole::PercFoley:  return 47; // B1  (Perc / Mid Tom / Shaker in 16-pad Drum Rack)
        default:                   return 36;
    }
}

//==============================================================================
// Korg Volca Sample 2 Part Mapping (1..10)
// Exploits Volca Sample 2's native Hardware Choke Group on Part 9 (Closed Hat) & Part 10 (Open Hat)
//==============================================================================
inline int computeVolcaPartNumber (DrumRole role, int articulation, int laneBaseNote)
{
    articulation = juce::jlimit (0, 3, articulation);
    laneBaseNote = juce::jlimit (12, 108, laneBaseNote);

    const int defaultRoot = getDefaultBaseMidiNoteForRole (role);
    const int userOffset  = laneBaseNote - defaultRoot;

    int basePart = 1;
    switch (role)
    {
        case DrumRole::KickSub:
            // All Kick articulations -> Part 1 (Velocity/Accent/Ghost controlled via CC 7 Level!)
            basePart = 1;
            break;

        case DrumRole::SnareRim:
            if (articulation == 0)      basePart = 2; // Main Snare  -> Part 2
            else if (articulation == 2) basePart = 3; // Hand Clap   -> Part 3
            else if (articulation == 1) basePart = 4; // Rimshot     -> Part 4
            else                        basePart = 2; // Ghost Snare -> Part 2 (soft via CC 7)
            break;

        case DrumRole::HatsCymbal:
            if (articulation == 0)      basePart = 9;  // Closed Hat -> Part 9 (Hardware Choke Group!)
            else if (articulation == 1) basePart = 10; // Open Hat   -> Part 10 (Hardware Choke Group!)
            else if (articulation == 2) basePart = 9;  // Pedal Hat  -> Part 9 (chokes Part 10!)
            else                        basePart = 8;  // Ride / Cymbal -> Part 8
            break;

        case DrumRole::PercFoley:
        default:
            if (articulation == 0)      basePart = 5; // Shaker / Tamb    -> Part 5
            else if (articulation == 1) basePart = 6; // Woodblock / Clave -> Part 6
            else if (articulation == 2) basePart = 7; // Low/Mid Tom/Conga -> Part 7
            else                        basePart = 8; // Foley / Click/FX  -> Part 8
            break;
    }

    return juce::jlimit (1, 10, basePart + userOffset);
}

inline int computeDrumMidiChannel (DrumRole role, int articulation, int laneBaseNote,
                                   int laneMidiChannel, DrumMapMode mapMode)
{
    if (mapMode == DrumMapMode::VolcaSample2Multi)
        return computeVolcaPartNumber (role, articulation, laneBaseNote); // Ch 1..10 = Part 1..10

    return juce::jlimit (1, 16, laneMidiChannel);
}

inline int computeDrumMidiNote (DrumRole role, int articulation, int laneBaseNote, DrumMapMode mapMode)
{
    articulation = juce::jlimit (0, 3, articulation);
    laneBaseNote = juce::jlimit (12, 108, laneBaseNote);

    if (mapMode == DrumMapMode::Focused4Pad)
        return laneBaseNote;

    if (isVolcaMapMode (mapMode))
    {
        // Official Korg Volca Sample 2 Single-Channel Note Map: Note 48 (C3) .. 57 (A3) = Part 1..10
        // In Multi-Channel Mode any note triggers the part on Ch 1..10, so 48..57 stays clean & consistent.
        const int part = computeVolcaPartNumber (role, articulation, laneBaseNote);
        return 48 + (part - 1);
    }

    // Offset relative to default role root so user's MIDI NOTE knob transposes the lane intelligently
    const int defaultRoot = getDefaultBaseMidiNoteForRole (role);
    const int userOffset = laneBaseNote - defaultRoot;

    int targetNote = laneBaseNote;

    if (mapMode == DrumMapMode::AbletonDrumRack)
    {
        // Strictly within Ableton's 16-pad visible bank C1 (36) .. D#2 (51) when userOffset == 0
        switch (role)
        {
            case DrumRole::KickSub:
                // 0: Kick1 (36), 1: Kick1 Accent (36), 2: Ghost Kick (36), 3: Sub/Alt Kick (36)
                // Keeps Kick solidly on Pad 1 (C1=36) unless user shifts MIDI NOTE knob!
                targetNote = 36;
                break;

            case DrumRole::SnareRim:
                if (articulation == 0)      targetNote = 38; // D1  Main Snare
                else if (articulation == 1) targetNote = 37; // C#1 Rimshot / Side-Stick
                else if (articulation == 2) targetNote = 39; // D#1 Hand Clap
                else                        targetNote = 38; // D1  Ghost Snare (low velocity)
                break;

            case DrumRole::HatsCymbal:
                if (articulation == 0)      targetNote = 42; // F#1 Closed Hat
                else if (articulation == 1) targetNote = 46; // A#1 Open Hat
                else if (articulation == 2) targetNote = 44; // G#1 Pedal Hat
                else                        targetNote = 51; // D#2 Ride Cymbal
                break;

            case DrumRole::PercFoley:
            default:
                if (articulation == 0)      targetNote = 47; // B1  Perc 1 / Shaker
                else if (articulation == 1) targetNote = 48; // C2  Perc 2 / Woodblock / Hi Tom
                else if (articulation == 2) targetNote = 45; // A1  Low-Mid Tom / Conga
                else                        targetNote = 50; // D2  Foley / Snap / Rim Perc
                break;
        }
    }
    else // GeneralMidi (Standard GM Drum Map)
    {
        switch (role)
        {
            case DrumRole::KickSub:
                targetNote = (articulation == 3) ? 35 : 36; // 36 = Bass Drum 1, 35 = Acoustic Bass Drum
                break;

            case DrumRole::SnareRim:
                if (articulation == 0)      targetNote = 38; // Acoustic Snare
                else if (articulation == 1) targetNote = 37; // Side Stick
                else if (articulation == 2) targetNote = 39; // Hand Clap
                else                        targetNote = 40; // Electric/Ghost Snare
                break;

            case DrumRole::HatsCymbal:
                if (articulation == 0)      targetNote = 42; // Closed Hi-Hat
                else if (articulation == 1) targetNote = 46; // Open Hi-Hat
                else if (articulation == 2) targetNote = 44; // Pedal Hi-Hat
                else                        targetNote = 51; // Ride Cymbal 1
                break;

            case DrumRole::PercFoley:
            default:
                if (articulation == 0)      targetNote = 70; // Maracas / Shaker (or 54 Tambourine)
                else if (articulation == 1) targetNote = 76; // Hi Wood Block / Clave
                else if (articulation == 2) targetNote = 45; // Low Tom / Conga
                else                        targetNote = 56; // Cowbell / Foley Click
                break;
        }
    }

    return juce::jlimit (12, 115, targetNote + userOffset);
}

inline juce::String getMidiNoteName (int midiNote)
{
    static const char* names[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    midiNote = juce::jlimit (0, 127, midiNote);
    int n = midiNote % 12;
    int oct = (midiNote / 12) - 2; // C1 = 36 in Ableton Live convention
    return juce::String (names[n]) + juce::String (oct);
}

inline double getTempoRatioMultiplier (int ratioIndex)
{
    static const double multipliers[] = {
        0.25,           // 0: 1/4x
        1.0 / 3.0,      // 1: 1/3x
        0.50,           // 2: 1/2x (Half Time)
        2.0 / 3.0,      // 3: 2/3x
        0.75,           // 4: 3/4x
        1.00,           // 5: 1/1x (Exact Project BPM - Default)
        4.0 / 3.0,      // 6: 4/3x
        1.50,           // 7: 3/2x
        2.00,           // 8: 2/1x (Double Time)
        3.00,           // 9: 3/1x
        4.00            // 10: 4/1x
    };
    ratioIndex = juce::jlimit (0, 10, ratioIndex);
    return multipliers[ratioIndex];
}

inline juce::String getTempoRatioName (int ratioIndex)
{
    static const char* names[] = {
        "1/4x", "1/3x", "1/2x", "2/3x", "3/4x",
        "1/1x",
        "4/3x", "3/2x", "2/1x", "3/1x", "4/1x"
    };
    ratioIndex = juce::jlimit (0, 10, ratioIndex);
    return names[ratioIndex];
}

inline float getArtistDefaultSwing (ArtistStyle style)
{
    switch (style)
    {
        case ArtistStyle::Masego:     return 54.0f; // Deep Neo-Soul/Trap pocket swing
        case ArtistStyle::FKJ:        return 48.0f; // Silky Nu-Jazz bounce
        case ArtistStyle::Bonobo:     return 30.0f; // Organic downtempo subtle shuffle
        case ArtistStyle::Kiasmos:    return 14.0f; // Minimalist micro-sway
        case ArtistStyle::Fisher:     return 18.0f; // Tight Tech-House 909 groove
        case ArtistStyle::Burial:     return 68.0f; // Heavy 2-step Untrue garage shuffle
        case ArtistStyle::Classic909: return 28.0f; // Classic Chicago 909 swing
        case ArtistStyle::UKGarage:   return 58.0f; // Club 2-Step swing
        default:                      return 25.0f;
    }
}

inline float getArtistDefaultHumanize (ArtistStyle style)
{
    switch (style)
    {
        case ArtistStyle::Masego:     return 68.0f; // Laid-back Dilla/TrapHouseJazz pocket
        case ArtistStyle::FKJ:        return 62.0f; // Elastic live-looping pocket
        case ArtistStyle::Bonobo:     return 52.0f; // Live acoustic drummer feel
        case ArtistStyle::Kiasmos:    return 38.0f; // Subtle organic chamber drift
        case ArtistStyle::Fisher:     return 15.0f; // Sample-locked club tightness
        case ArtistStyle::Burial:     return 85.0f; // Unquantized Sound Forge lurch
        case ArtistStyle::Classic909: return 20.0f; // Hardware drum machine tightness
        case ArtistStyle::UKGarage:   return 42.0f; // Crisp UKG bounce
        default:                      return 35.0f;
    }
}

inline juce::String getArtistName (ArtistStyle style)
{
    switch (style)
    {
        case ArtistStyle::Masego:     return "Masego (TrapHouseJazz)";
        case ArtistStyle::FKJ:        return "FKJ (Neo-Soul Live Loop)";
        case ArtistStyle::Bonobo:     return "Bonobo (Organic Downtempo)";
        case ArtistStyle::Kiasmos:    return "Kiasmos (Hypnotic Pulse)";
        case ArtistStyle::Fisher:     return "Fisher (Tech House)";
        case ArtistStyle::Burial:     return "Burial (Untrue 2-Step)";
        case ArtistStyle::Classic909: return "Classic 909 (Chicago House)";
        case ArtistStyle::UKGarage:   return "UK Garage (Club 2-Step)";
        default:                      return "Masego (TrapHouseJazz)";
    }
}

inline juce::String getArtistDescription (ArtistStyle style)
{
    switch (style)
    {
        case ArtistStyle::Masego:
            return "Masego (TrapHouseJazz): Laid-back Neo-Soul snare (+8ms), syncopated bounce kicks, ghost rimshots & Trap triplet hi-hat rolls.";
        case ArtistStyle::FKJ:
            return "FKJ (Neo-Soul Live Loop): Silky French Touch pocket, double-kick pickups, layered clap+rim flams, undulating 16th shaker & wood perc.";
        case ArtistStyle::Bonobo:
            return "Bonobo (Organic Downtempo): Broken-beat organic kick, Funky Drummer ghost snares, dynamic shaker weave & polyrhythmic kalimba/foley.";
        case ArtistStyle::Kiasmos:
            return "Kiasmos (Hypnotic Pulse): Deep felt 4-on-the-floor heartbeat, textural brush/crunch snare, micro-ratchet click hats & minimal wood pulses.";
        case ArtistStyle::Fisher:
            return "Fisher (Rolling Tech House): Punchy 909 4x4 club kick with bar-8 drop cut, snappy clap, driving offbeat Open Hat & rolling low-tom hook.";
        case ArtistStyle::Burial:
            return "Burial (Untrue 2-Step): Dark unquantized London 2-step shuffle, syncopated step-10 kick push, woody rimshots & lighter/shell foley clicks.";
        case ArtistStyle::Classic909:
            return "Classic 909 House: Soulful Chicago TR-909 four-on-the-floor, swung 16th hats, rim/clap interplay & classic conga/ride offbeats.";
        case ArtistStyle::UKGarage:
            return "UK Garage Club: Crisp 2-step skippy kick, shuffled open hats, double ghost snares & club percussion bounce.";
        default:
            return "";
    }
}

//==============================================================================
// Per-Step Data for a Drum Sequence Lane
//==============================================================================
struct DrumStepData
{
    bool active = false;
    int articulation = 0;      // 0..3 (Main, Alt/Rim/OpenHat/Wood, Clap/Pedal/Tom, Ghost/Ride/Foley)
    int velocity = 100;        // 1..127
    bool accent = false;       // Boosts velocity & punch (+20 vel, transient emphasis)
    bool flam = false;         // Adds realistic drummer grace-note flam before the main hit
    int ratchet = 1;           // 1, 2, 3, or 4 sub-step roll repeats (Trap hat rolls, snare rolls, micro-clicks)
    float microNudgeMs = 0.0f; // -25..+25 ms artist pocket micro-timing offset (scaled by HUMAN knob)
    int probability = 100;     // 1..100%
    float gate = 0.50f;        // 0.10..1.50 step gate
};

//==============================================================================
// Pattern Bank (Stores active 32-step loop + Full 128-step / 8-bar Evolving Phrase)
//==============================================================================
struct DrumPatternBank
{
    std::array<DrumStepData, kMaxSteps> steps {};
    std::array<DrumStepData, kFullPhraseSteps> phraseSteps {}; // 8-bar evolving groove (bars 0..7)
    int numSteps = 16;
    juce::String name = "Init Groove";
};

//==============================================================================
// Per-Lane Track Data
//==============================================================================
struct DrumTrackData
{
    DrumPatternBank pattern;
    int midiChannel = 1; // Default Ch 1 for Ableton Drum Rack
    bool muted = false;
    ArtistStyle artist = ArtistStyle::Masego;
    DrumRole role = DrumRole::KickSub;
    int baseMidiNote = 36;
    float complexity = 65.0f; // 0..100%
    float swing = 50.0f;      // 0..100%
    float humanize = 60.0f;   // 0..100% (scales microNudgeMs + velocity humanization)
    int tempoRatioIdx = 5;    // 1/1x (Sync)
    int numSteps = 16;
    uint32_t seed = 101;
    bool isExpanded = false;
    bool hasSavedPattern = false;
    DrumPatternBank savedPattern;
    juce::String targetHwDevice = "DAW Only";
    juce::String name = "LANE 1 : KICK";
};

} // namespace DrumForge
