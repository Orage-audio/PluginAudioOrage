#pragma once
#include "PatternData.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>

namespace PulseForge
{

//==============================================================================
// GENRE CONFIGURATION PROFILE (Dizionario unico di costanti e idiomi)
//==============================================================================
struct GenreProfile
{
    const char* name;
    float defaultSwing;

    // Pesi metrici base sui 16 step (per generare cellule ritmiche autentiche)
    // 0..15 corrispondono alle semicrome della battuta
    std::array<float, 16> rhythmWeights;

    // Articolazioni (moltiplicatori scalati da COMPLEXITY)
    float accentWeight;          // Target accenti
    float slideWeight;           // Target slide (es. 0 fuori da Garage/Acid)
    float octaveJumpWeight;      // Moltiplicatore salti d'ottava
    float ghostNoteWeight;       // Moltiplicatore ghost notes

    // Palette & Melodia
    int minPaletteNotes;         // Note minime a comp=0
    int maxPaletteNotes;         // Note massime a comp=100
    float rootAnchorWeight;      // Tendenza alla tonica su tempi forti
    float stepwiseTendency;      // Tendenza a gradi congiunti vs salti (0..1)
    
    // Struttura
    float variationRate;         // Tasso di mutazione tra A, A', B (controlla repetition)
    float sustainRatio;
};

inline const GenreProfile& getGenreProfile (GenreStyle genre)
{
    static const GenreProfile profiles[] = {
        // 0. Classic House: Off-beat puro sui levare (step 2, 6, 10, 14) + pickup su 7/15, tempo forte 0 scarico/sincopato
        {
            "Classic House",
            0.24f,
            // Semicrome:  0     1     2     3     4     5     6     7     8     9    10    11    12    13    14    15
            // Pesi:     [Down, 16th, Off8, Pick, Down, 16th, Off8, Pick, Down, 16th, Off8, Pick, Down, 16th, Off8, Pick]
            {             0.35f, 0.10f, 0.95f, 0.40f, 0.20f, 0.10f, 0.90f, 0.65f, 0.35f, 0.10f, 0.95f, 0.40f, 0.20f, 0.15f, 0.90f, 0.70f },
            0.60f, // Accent moderato (target 15-25%)
            0.00f, // Slide zero (target 0-5%)
            0.50f, // Salti ottava moderati
            0.45f,
            3, 4,  // Palette 3-4 note
            0.70f,
            0.75f, // Gradi congiunti / arpeggi
            0.38f, // Variazione A-A'-A-B per repetition 0.45-0.60
            0.78f
        },
        // 1. Acid 303 (Invariato - Riferimento)
        {
            "Acid 303",
            0.06f,
            { 0.95f, 0.85f, 0.80f, 0.85f, 0.50f, 0.85f, 0.85f, 0.85f, 0.90f, 0.85f, 0.85f, 0.85f, 0.50f, 0.85f, 0.85f, 0.85f },
            1.00f, 1.00f, 1.00f, 0.50f,
            3, 7,
            0.85f, 0.40f, 0.65f, 0.65f
        },
        // 2. Italo / EDM: Dritto sui quarti (0, 4, 8, 12) + ottavi dritti, build progressivo, melodia congiunta
        {
            "Italo / EDM",
            0.00f,
            {             0.95f, 0.15f, 0.85f, 0.20f, 0.95f, 0.15f, 0.85f, 0.35f, 0.95f, 0.15f, 0.85f, 0.20f, 0.95f, 0.25f, 0.85f, 0.65f },
            0.65f, // Target accent 15-25%
            0.00f, // Slide 0-5%
            0.75f,
            0.20f,
            3, 5,  // Palette 3-5 note
            0.85f,
            0.88f, // Melodia strettamente per gradi congiunti!
            0.30f, // Repetition 0.55-0.70
            0.70f
        },
        // 3. Tech House (Fisher): Rolling groove 16esimi compatto con accenti marcati (step 0, 6, 12) e pause nette a fine gruppo
        {
            "Tech House",
            0.08f,
            // Rolling con stacchi ritmici netti
            {             0.95f, 0.70f, 0.90f, 0.10f, 0.40f, 0.85f, 0.95f, 0.10f, 0.95f, 0.70f, 0.90f, 0.10f, 0.40f, 0.85f, 0.95f, 0.20f },
            0.85f, // Target accent 20-30%
            0.00f, // Slide 0%
            1.10f, // Ottave perno frequenti
            0.35f,
            2, 4,  // Palette 2-4 note (stretta e ipnotica)
            0.88f,
            0.65f, // Più salti triadici / d'ottava
            0.26f, // Ripetizione ipnotica 0.60-0.75
            0.72f
        },
        // 4. Melodic Techno (Paul Kalkbrenner): Arp continuo a semicrome fluide (.XXX.XXX.XXX.XXX)
        {
            "Melodic Techno",
            0.02f,
            // Arp ad onda fluida
            {             0.30f, 0.95f, 0.95f, 0.90f, 0.30f, 0.95f, 0.95f, 0.90f, 0.30f, 0.95f, 0.95f, 0.90f, 0.30f, 0.95f, 0.95f, 0.95f },
            0.65f, // Target accent 15-25%
            0.08f, // Slide raro 0-8%
            0.40f,
            0.25f,
            3, 5,  // Palette 3-5 note
            0.70f,
            0.92f, // Flusso melodico molto fluido per gradi congiunti
            0.34f, // Repetition 0.50-0.65
            0.80f
        },
        // 5. UK Garage (Disclosure): 2-step shuffle, sincopi marcate (colpi su 0, 3, 6, 10, 13), tempi forti vuoti
        {
            "UK Garage",
            0.28f,
            {             0.85f, 0.15f, 0.40f, 0.90f, 0.20f, 0.25f, 0.88f, 0.45f, 0.30f, 0.15f, 0.92f, 0.35f, 0.25f, 0.88f, 0.20f, 0.75f },
            0.75f, // Target accent 20-30%
            0.60f, // Target slide 10-20%
            0.60f,
            0.50f,
            3, 5,  // Palette 3-5 note
            0.65f,
            0.75f,
            0.45f, // Repetition 0.40-0.55
            0.82f
        },
        // 6. Emotional / Funk (Fred again..): Motivo intimo di 3-4 note ripetuto con respiro
        {
            "Emotional / Funk",
            0.20f,
            {             0.85f, 0.20f, 0.75f, 0.30f, 0.50f, 0.15f, 0.80f, 0.40f, 0.85f, 0.20f, 0.75f, 0.30f, 0.60f, 0.25f, 0.70f, 0.55f },
            0.70f, 0.10f, 0.50f, 0.35f,
            3, 4,
            0.75f, 0.85f, 0.35f, 0.84f
        },
        // 7. Downtempo / Organic (Bonobo): Pause ampie, respiro, accordi estesi
        {
            "Downtempo / Organic",
            0.14f,
            {             0.75f, 0.10f, 0.60f, 0.20f, 0.30f, 0.15f, 0.65f, 0.35f, 0.70f, 0.10f, 0.60f, 0.20f, 0.40f, 0.20f, 0.60f, 0.45f },
            0.60f, 0.15f, 0.40f, 0.30f,
            3, 5,
            0.65f, 0.80f, 0.45f, 0.88f
        },
        // 8. Hypnotic Pulse (Kiasmos): Minimalist neo-classical, 16esimi continui ed eleganti
        {
            "Hypnotic Pulse (Kiasmos)",
            0.04f,
            {             0.90f, 0.75f, 0.85f, 0.80f, 0.90f, 0.75f, 0.85f, 0.80f, 0.90f, 0.75f, 0.85f, 0.80f, 0.90f, 0.75f, 0.85f, 0.85f },
            0.65f, 0.15f, 0.45f, 0.35f,
            3, 6,
            0.75f, 0.85f, 0.30f, 0.75f
        },
        // 9. Melodic Drive (Stephan Bodzin): Moog techno pulsante, salti d'ottava, accenti punchy
        {
            "Melodic Drive (Bodzin)",
            0.02f,
            {             0.95f, 0.85f, 0.90f, 0.85f, 0.95f, 0.85f, 0.90f, 0.85f, 0.95f, 0.85f, 0.90f, 0.85f, 0.95f, 0.85f, 0.90f, 0.90f },
            0.90f, 0.35f, 1.10f, 0.25f,
            3, 6,
            0.80f, 0.75f, 0.28f, 0.82f
        },
        // 10. Shuffled Garage (Burial): 2-step swung, ghost notes scure, accordi minori
        {
            "Burial Garage (Untrue)",
            0.32f,
            {             0.92f, 0.15f, 0.75f, 0.35f, 0.25f, 0.20f, 0.85f, 0.45f, 0.30f, 0.15f, 0.88f, 0.35f, 0.25f, 0.85f, 0.20f, 0.70f },
            0.80f, 0.25f, 0.50f, 0.65f,
            3, 5,
            0.70f, 0.78f, 0.42f, 0.80f
        },
        // 11. Emotive Modular (Laoum): Sequenze modulari cinematiche, arpeggi evolutivi
        {
            "Emotive Modular (Laoum)",
            0.08f,
            {             0.90f, 0.65f, 0.85f, 0.70f, 0.85f, 0.70f, 0.90f, 0.60f, 0.90f, 0.65f, 0.85f, 0.70f, 0.85f, 0.75f, 0.90f, 0.80f },
            0.75f, 0.25f, 0.70f, 0.40f,
            3, 6,
            0.72f, 0.82f, 0.36f, 0.80f
        }
    };

    int idx = static_cast<int> (genre);
    if (idx < 0 || idx >= static_cast<int> (GenreStyle::Count))
        idx = 0;
    return profiles[idx];
}

//==============================================================================
// Dizionario Master delle 8 Progressioni Armoniche (8 Battute) per Compositore/Genere
// Gradi diatonici con segno per voice-leading fluido:
//   0 = i/I, +1 = ii/bII, +2 = III/iii, +3 = iv/IV, -3 = v/V (basso), -2 = VI/vi, -1 = VII/bVII
//==============================================================================
struct GenreProgressionDef
{
    const char* label;
    int degrees[8];
};

struct GenreHarmonicStyle
{
    const char* shortArtistName;
    int preferredChordType;   // 1=5th, 2=Add9, 3=7th, 4=Open9th, 5=11th, 6=6/9, 7=Quartal
    bool pedalAnchoredArp;    // true = arp/ostinato resta più ancorato alla tonica/pedale del profilo
    bool smoothVoiceLeading;  // true = voice-leading stretto per gli accordi
};

inline const GenreHarmonicStyle& getGenreHarmonicStyle (GenreStyle genre)
{
    static const GenreHarmonicStyle styles[static_cast<int> (GenreStyle::Count)] = {
        { "Classic House", 3, false, true }, // 0: Deep/Chicago 7th & 9th stabs
        { "Acid 303",      1, true,  true }, // 1: Dark Power 5th / Phrygian pedal
        { "Italo / EDM",   2, false, true }, // 2: Add9 / crisp synth anthem
        { "Fisher",        1, true,  true }, // 3: Club Tech House minimal pedal
        { "Kalkbrenner",   2, false, true }, // 4: Berlin Melodic Techno open add9
        { "Disclosure",    3, false, true }, // 5: UK Garage soulful m7/m9
        { "Fred again..",  4, false, true }, // 6: Emotional UK lush open 9th/maj7
        { "Bonobo",        6, false, true }, // 7: Organic Downtempo warm 6/9 & 9th
        { "Kiasmos",       2, true,  true }, // 8: Minimalist neo-classical felt add9
        { "Bodzin",        2, true,  true }, // 9: Moog Melodic Drive open add9/5th
        { "Burial",        5, false, true }, // 10: Untrue dark ambient m11/m9
        { "Laoum",         5, false, true }  // 11: Emotive Modular cinematic 11th
    };

    int idx = static_cast<int> (genre);
    if (idx < 0 || idx >= static_cast<int> (GenreStyle::Count))
        idx = 0;
    return styles[idx];
}

inline const GenreProgressionDef& getGenreProgressionDef (GenreStyle genre, int progIdx)
{
    progIdx = ((progIdx % 8) + 8) % 8;

    // 0: Classic House (Chicago / Deep 90s — Dorian & soulful minor vamps)
    static const GenreProgressionDef kHouseProg[8] = {
        { "i-III-iv-i",   {  0,  0,  2,  2,  3,  3,  0,  0 } },
        { "i-VII-i-VII",  {  0,  0, -1, -1,  0,  0, -1, -1 } },
        { "i-iv-v-i",     {  0,  0,  3,  3,  4,  4,  0,  0 } },
        { "i-VI-VII-i",   {  0,  0, -2, -2, -1, -1,  0,  0 } },
        { "i-ii-iv-i",    {  0,  0,  1,  1,  3,  3,  0,  0 } },
        { "i-i-iv-VII",   {  0,  0,  0,  0,  3,  3, -1, -1 } },
        { "i-VII-VI-VII", {  0,  0, -1, -1, -2, -2, -1, -1 } },
        { "i-v-iv-i",     {  0,  0,  4,  4,  3,  3,  0,  0 } }
    };

    // 1: Acid 303 (TB-303 — hypnotic pedal & Phrygian bII tension)
    static const GenreProgressionDef kAcidProg[8] = {
        { "i-i-bII-i",    {  0,  0,  0,  0,  1,  1,  0,  0 } },
        { "i-i-VII-i",    {  0,  0,  0,  0, -1, -1,  0,  0 } },
        { "i-i-i-bII",    {  0,  0,  0,  0,  0,  0,  1,  1 } },
        { "i-III-i-bII",  {  0,  0,  2,  2,  0,  0,  1,  1 } },
        { "i-i-i-v",      {  0,  0,  0,  0,  0,  0, -3, -3 } },
        { "i-i-VI-VII",   {  0,  0,  0,  0, -2, -2, -1, -1 } },
        { "i-VII-VI-VII", {  0,  0, -1, -1, -2, -2, -1, -1 } },
        { "i Pedal 303",  {  0,  0,  0,  0,  0,  0,  0,  0 } }
    };

    // 2: Italo Disco / Festival EDM (Moroder & soaring synthwave anthems)
    static const GenreProgressionDef kEdmProg[8] = {
        { "i-VI-III-VII", {  0,  0, -2, -2,  2,  2, -1, -1 } },
        { "i-VI-VII-i",   {  0,  0, -2, -2, -1, -1,  0,  0 } },
        { "VI-VII-i-i",   { -2, -2, -1, -1,  0,  0,  0,  0 } },
        { "i-iv-VI-v",    {  0,  0, -4, -4, -2, -2, -3, -3 } },
        { "i-VII-VI-VII", {  0,  0, -1, -1, -2, -2, -1, -1 } },
        { "i-III-iv-VII", {  0,  0,  2,  2,  3,  3, -1, -1 } },
        { "iv-v-i-i",     {  3,  3,  4,  4,  0,  0,  0,  0 } },
        { "i-i-VI-VII",   {  0,  0,  0,  0, -2, -2, -1, -1 } }
    };

    // 3: Fisher (Tech House — club-locked minimal 1-chord & 2-chord grooves)
    static const GenreProgressionDef kFisherProg[8] = {
        { "i-i-i-VII",    {  0,  0,  0,  0,  0,  0, -1, -1 } },
        { "i-VII-i-VII",  {  0,  0, -1, -1,  0,  0, -1, -1 } },
        { "i-i-III-i",    {  0,  0,  0,  0,  2,  2,  0,  0 } },
        { "i-i-iv-i",     {  0,  0,  0,  0,  3,  3,  0,  0 } },
        { "i-III-i-VII",  {  0,  0,  2,  2,  0,  0, -1, -1 } },
        { "i-i-VI-VII",   {  0,  0,  0,  0, -2, -2, -1, -1 } },
        { "i-i-v-iv",     {  0,  0,  0,  0,  4,  4,  3,  3 } },
        { "i Club Pedal", {  0,  0,  0,  0,  0,  0,  0,  0 } }
    };

    // 4: Paul Kalkbrenner (Berlin Melodic Techno — slow hypnotic emotional arcs)
    static const GenreProgressionDef kKalkProg[8] = {
        { "i-i-VI-VII",   {  0,  0,  0,  0, -2, -2, -1, -1 } },
        { "i-iv-VI-v",    {  0,  0, -4, -4, -2, -2, -3, -3 } },
        { "i-VII-VI-VII", {  0,  0, -1, -1, -2, -2, -1, -1 } },
        { "i-VI-iv-v",    {  0,  0, -2, -2, -4, -4, -3, -3 } },
        { "i-i-III-ii",   {  0,  0,  0,  0,  2,  2,  1,  1 } },
        { "i-v-VI-v",     {  0,  0, -3, -3, -2, -2, -3, -3 } },
        { "i-III-iv-VII", {  0,  0,  2,  2,  3,  3, -1, -1 } },
        { "i-i-i-VII",    {  0,  0,  0,  0,  0,  0, -1, -1 } }
    };

    // 5: Disclosure (UK Garage / 2-Step — soulful minor7 / Dorian bounce)
    static const GenreProgressionDef kDisclosureProg[8] = {
        { "i-iv-v-i",     {  0,  0,  3,  3,  4,  4,  0,  0 } },
        { "i-VI-VII-i",   {  0,  0, -2, -2, -1, -1,  0,  0 } },
        { "i-III-iv-v",   {  0,  0,  2,  2,  3,  3,  4,  4 } },
        { "i-ii-iv-i",    {  0,  0,  1,  1,  3,  3,  0,  0 } },
        { "i-VII-iv-v",   {  0,  0, -1, -1, -4, -4, -3, -3 } },
        { "i-VI-v-iv",    {  0,  0, -2, -2, -3, -3, -4, -4 } },
        { "i-III-VI-v",   {  0,  0,  2,  2, -2, -2, -3, -3 } },
        { "i-i-iv-v",     {  0,  0,  0,  0,  3,  3,  4,  4 } }
    };

    // 6: Fred again.. (Emotional UK — intimate euphoric/bittersweet piano-house)
    static const GenreProgressionDef kFredProg[8] = {
        { "i-VI-III-VII", {  0,  0, -2, -2,  2,  2, -1, -1 } },
        { "VI-VII-i-i",   { -2, -2, -1, -1,  0,  0,  0,  0 } },
        { "i-v-VI-iv",    {  0,  0, -3, -3, -2, -2, -4, -4 } },
        { "iv-v-i-i",     {  3,  3,  4,  4,  0,  0,  0,  0 } },
        { "i-III-VI-v",   {  0,  0,  2,  2, -2, -2, -3, -3 } },
        { "VI-III-VII-i", { -2, -2,  2,  2, -1, -1,  0,  0 } },
        { "i-VII-VI-VII", {  0,  0, -1, -1, -2, -2, -1, -1 } },
        { "i-i-VI-VII",   {  0,  0,  0,  0, -2, -2, -1, -1 } }
    };

    // 7: Bonobo (Organic Downtempo — warm modal/jazz-tinged acoustic flow)
    static const GenreProgressionDef kBonoboProg[8] = {
        { "i-III-iv-v",   {  0,  0,  2,  2,  3,  3,  4,  4 } },
        { "i-VI-VII-v",   {  0,  0, -2, -2, -1, -1, -3, -3 } },
        { "i-ii-iv-i",    {  0,  0,  1,  1,  3,  3,  0,  0 } },
        { "i-iv-III-i",   {  0,  0,  3,  3,  2,  2,  0,  0 } },
        { "i-VI-iv-v",    {  0,  0, -2, -2, -4, -4, -3, -3 } },
        { "i-i-III-ii",   {  0,  0,  0,  0,  2,  2,  1,  1 } },
        { "i-VII-VI-VII", {  0,  0, -1, -1, -2, -2, -1, -1 } },
        { "i-i-iv-i",     {  0,  0,  0,  0,  3,  3,  0,  0 } }
    };

    // 8: Kiasmos (Hypnotic Pulse — minimalist neo-classical felt-piano cycles)
    static const GenreProgressionDef kKiasmosProg[8] = {
        { "i-VI-III-VII", {  0,  0, -2, -2,  2,  2, -1, -1 } },
        { "i-iv-v-i",     {  0,  0,  3,  3,  4,  4,  0,  0 } },
        { "i-III-VI-VII", {  0,  0,  2,  2, -2, -2, -1, -1 } },
        { "i-VI-iv-v",    {  0,  0, -2, -2, -4, -4, -3, -3 } },
        { "i-VII-VI-VII", {  0,  0, -1, -1, -2, -2, -1, -1 } },
        { "i-ii-iv-i",    {  0,  0,  1,  1,  3,  3,  0,  0 } },
        { "i-III-iv-v",   {  0,  0,  2,  2,  3,  3,  4,  4 } },
        { "i-i-VI-VII",   {  0,  0,  0,  0, -2, -2, -1, -1 } }
    };

    // 9: Stephan Bodzin (Melodic Drive — dramatic Moog-techno harmonic builds)
    static const GenreProgressionDef kBodzinProg[8] = {
        { "i-VI-VII-i",   {  0,  0, -2, -2, -1, -1,  0,  0 } },
        { "i-iv-VI-v",    {  0,  0, -4, -4, -2, -2, -3, -3 } },
        { "i-i-VI-VII",   {  0,  0,  0,  0, -2, -2, -1, -1 } },
        { "i-VII-VI-VII", {  0,  0, -1, -1, -2, -2, -1, -1 } },
        { "i-III-iv-v",   {  0,  0,  2,  2,  3,  3,  4,  4 } },
        { "i-iv-v-i",     {  0,  0,  3,  3,  4,  4,  0,  0 } },
        { "i-III-iv-VII", {  0,  0,  2,  2,  3,  3, -1, -1 } },
        { "i-i-i-VII",    {  0,  0,  0,  0,  0,  0, -1, -1 } }
    };

    // 10: Burial (Untrue Garage — dark nocturnal 2-step & moody dub chords)
    static const GenreProgressionDef kBurialProg[8] = {
        { "i-III-iv-i",   {  0,  0,  2,  2,  3,  3,  0,  0 } },
        { "i-VII-VI-VII", {  0,  0, -1, -1, -2, -2, -1, -1 } },
        { "i-VI-VII-i",   {  0,  0, -2, -2, -1, -1,  0,  0 } },
        { "i-iv-i-VI",    {  0,  0,  3,  3,  0,  0, -2, -2 } },
        { "i-III-VI-v",   {  0,  0,  2,  2, -2, -2, -3, -3 } },
        { "i-VII-i-VII",  {  0,  0, -1, -1,  0,  0, -1, -1 } },
        { "i-i-iv-VII",   {  0,  0,  0,  0,  3,  3, -1, -1 } },
        { "i-v-iv-i",     {  0,  0,  4,  4,  3,  3,  0,  0 } }
    };

    // 11: Laoum (Emotive Modular — cinematic evolving ambient-techno progressions)
    static const GenreProgressionDef kLaoumProg[8] = {
        { "i-VI-iv-v",    {  0,  0, -2, -2, -4, -4, -3, -3 } },
        { "i-iv-III-i",   {  0,  0,  3,  3,  2,  2,  0,  0 } },
        { "i-VII-VI-v",   {  0,  0, -1, -1, -2, -2, -3, -3 } },
        { "i-III-iv-v",   {  0,  0,  2,  2,  3,  3,  4,  4 } },
        { "i-ii-iv-i",    {  0,  0,  1,  1,  3,  3,  0,  0 } },
        { "i-VI-VII-i",   {  0,  0, -2, -2, -1, -1,  0,  0 } },
        { "i-III-ii-i",   {  0,  0,  2,  2,  1,  1,  0,  0 } },
        { "i-i-iv-v",     {  0,  0,  0,  0,  3,  3,  4,  4 } }
    };

    switch (genre)
    {
        case GenreStyle::ClassicHouse:   return kHouseProg[progIdx];
        case GenreStyle::AcidTechno:     return kAcidProg[progIdx];
        case GenreStyle::ItaloSynthwave: return kEdmProg[progIdx];
        case GenreStyle::BerlinSchool:   return kFisherProg[progIdx];
        case GenreStyle::MelodicTechno:  return kKalkProg[progIdx];
        case GenreStyle::DetroitElectro: return kDisclosureProg[progIdx];
        case GenreStyle::FunkBoogie:     return kFredProg[progIdx];
        case GenreStyle::EuclideanIDM:   return kBonoboProg[progIdx];
        case GenreStyle::KiasmosPulse:   return kKiasmosProg[progIdx];
        case GenreStyle::BodzinDrive:    return kBodzinProg[progIdx];
        case GenreStyle::BurialGarage:   return kBurialProg[progIdx];
        case GenreStyle::LaoumEmotive:   return kLaoumProg[progIdx];
        default:                         return kHouseProg[progIdx];
    }
}

inline int getGenreProgressionDegree (GenreStyle genre, int progIdx, int bar)
{
    bar = ((bar % 8) + 8) % 8;
    return getGenreProgressionDef (genre, progIdx).degrees[bar];
}

inline int getGenreProgressionSemitone (GenreStyle genre, int progIdx, int bar, ScaleType scale = ScaleType::MinorNatural)
{
    const int deg = getGenreProgressionDegree (genre, progIdx, bar);
    if (scale == ScaleType::Chromatic)
        return scaleDegreeToSemitone (deg, ScaleType::MinorNatural);
    return scaleDegreeToSemitone (deg, scale);
}

inline const char* getDegreeRomanLabel (int deg, ScaleType scale)
{
    int norm = ((deg % 7) + 7) % 7;
    if (scale == ScaleType::MajorNatural || scale == ScaleType::Lydian || scale == ScaleType::Mixolydian)
    {
        static const char* kMaj[7] = { "I", "ii", "iii", "IV", "V", "vi", "vii" };
        return kMaj[norm];
    }
    if (scale == ScaleType::Phrygian || scale == ScaleType::PhrygianDominant)
    {
        static const char* kPhr[7] = { "i", "bII", "III", "iv", "v", "VI", "VII" };
        return kPhr[norm];
    }
    static const char* kMin[7] = { "i", "ii", "III", "iv", "v", "VI", "VII" };
    return kMin[norm];
}

} // namespace PulseForge
