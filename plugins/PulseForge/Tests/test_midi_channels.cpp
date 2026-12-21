#include <iostream>
#include <map>
#include <set>
#include <cmath>
#include <juce_gui_basics/juce_gui_basics.h>
#include "../Source/PluginProcessor.h"

static void setIntParam (juce::AudioProcessorValueTreeState& apvts, const juce::String& id, int val)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (val)));
}

int main()
{
    juce::ScopedJuceInitialiser_GUI guiInit;

    PulseForgeAudioProcessor proc;
    const double sr = 44100.0;
    const int blockSize = 512;
    proc.prepareToPlay (sr, blockSize);

    // Enable Free Run audition so transport advances without a DAW host playhead
    if (auto* p = proc.apvts.getParameter ("autoPlay"))
        p->setValueNotifyingHost (1.0f);

    // 1. Set 3 completely separated MIDI channels (NONE of them Channel 1!)
    //    WITHOUT calling updatePlaybackSnapshot() manually — must work live!
    setIntParam (proc.apvts, "t0_midiChannel", 5);
    setIntParam (proc.apvts, "t1_midiChannel", 9);
    setIntParam (proc.apvts, "t2_midiChannel", 14);

    juce::AudioBuffer<float> audio (2, blockSize);
    juce::MidiBuffer midi;

    std::map<int, int> noteOnCountByCh;
    std::map<int, int> noteOffCountByCh;
    std::map<int, int> ccCountByCh;
    std::map<std::pair<int, int>, int> openNotes; // (ch, note) -> count

    // Run ~2 seconds of playback (~172 blocks)
    for (int b = 0; b < 172; ++b)
    {
        audio.clear();
        midi.clear();
        proc.processBlock (audio, midi);

        for (const auto meta : midi)
        {
            const auto msg = meta.getMessage();
            const int ch = msg.getChannel();
            if (msg.isNoteOn())
            {
                noteOnCountByCh[ch]++;
                openNotes[{ ch, msg.getNoteNumber() }]++;
            }
            else if (msg.isNoteOff())
            {
                noteOffCountByCh[ch]++;
                openNotes[{ ch, msg.getNoteNumber() }]--;
            }
            else if (msg.isController())
            {
                ccCountByCh[ch]++;
            }
        }
    }

    bool ok = true;
    std::cout << "=== PHASE 1: Channels 5, 9, 14 (no Ch 1) ===\n";
    for (const auto& kv : noteOnCountByCh)
        std::cout << "  NoteOn  Ch " << kv.first << ": " << kv.second << "\n";
    for (const auto& kv : noteOffCountByCh)
        std::cout << "  NoteOff Ch " << kv.first << ": " << kv.second << "\n";
    for (const auto& kv : ccCountByCh)
        std::cout << "  CC      Ch " << kv.first << ": " << kv.second << "\n";

    if (noteOnCountByCh.count (1) != 0 || noteOffCountByCh.count (1) != 0 || ccCountByCh.count (1) != 0)
    {
        std::cerr << "FAIL: Unexpected MIDI output leaked onto Channel 1!\n";
        ok = false;
    }

    for (int expectedCh : { 5, 9, 14 })
    {
        if (noteOnCountByCh.count (expectedCh) == 0 || noteOnCountByCh[expectedCh] <= 0)
        {
            std::cerr << "FAIL: Expected NoteOn events on Channel " << expectedCh << " but got 0!\n";
            ok = false;
        }
    }

    for (const auto& kv : noteOnCountByCh)
    {
        if (kv.second > 0 && kv.first != 5 && kv.first != 9 && kv.first != 14)
        {
            std::cerr << "FAIL: Unexpected NoteOn on Channel " << kv.first << "!\n";
            ok = false;
        }
    }

    // 2. Switch Track 0 from Ch 5 -> Ch 11 MID-PLAYBACK and verify zero stuck notes on Ch 5
    setIntParam (proc.apvts, "t0_midiChannel", 11);

    int noteOnCh11 = 0;
    for (int b = 0; b < 172; ++b)
    {
        audio.clear();
        midi.clear();
        proc.processBlock (audio, midi);

        for (const auto meta : midi)
        {
            const auto msg = meta.getMessage();
            const int ch = msg.getChannel();
            if (msg.isNoteOn())
            {
                if (ch == 11) noteOnCh11++;
                openNotes[{ ch, msg.getNoteNumber() }]++;
            }
            else if (msg.isNoteOff())
            {
                openNotes[{ ch, msg.getNoteNumber() }]--;
            }
        }
    }

    // Stop playback to flush all remaining note-offs
    if (auto* p = proc.apvts.getParameter ("autoPlay"))
        p->setValueNotifyingHost (0.0f);
    audio.clear();
    midi.clear();
    proc.processBlock (audio, midi);
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (msg.isNoteOff())
            openNotes[{ msg.getChannel(), msg.getNoteNumber() }]--;
    }

    std::cout << "=== PHASE 2: Live switch T0 Ch 5 -> Ch 11 ===\n";
    std::cout << "  NoteOn Ch 11: " << noteOnCh11 << "\n";
    if (noteOnCh11 <= 0)
    {
        std::cerr << "FAIL: Live switch to Channel 11 produced 0 notes!\n";
        ok = false;
    }

    int stuckCount = 0;
    for (const auto& kv : openNotes)
    {
        if (kv.second > 0)
        {
            std::cerr << "FAIL: Stuck note " << kv.first.second << " on Ch " << kv.first.first
                      << " (balance=" << kv.second << ")\n";
            stuckCount++;
        }
    }
    if (stuckCount > 0)
        ok = false;

    // 3. State Save & Reload persistence check
    juce::MemoryBlock stateBlock;
    proc.getStateInformation (stateBlock);

    PulseForgeAudioProcessor proc2;
    proc2.prepareToPlay (sr, blockSize);
    proc2.setStateInformation (stateBlock.getData(), static_cast<int> (stateBlock.getSize()));

    const int ch0 = static_cast<int> (std::round (proc2.apvts.getRawParameterValue ("t0_midiChannel")->load()));
    const int ch1 = static_cast<int> (std::round (proc2.apvts.getRawParameterValue ("t1_midiChannel")->load()));
    const int ch2 = static_cast<int> (std::round (proc2.apvts.getRawParameterValue ("t2_midiChannel")->load()));

    std::cout << "=== PHASE 3: State Save/Reload ===\n";
    std::cout << "  Restored channels: T0=" << ch0 << ", T1=" << ch1 << ", T2=" << ch2 << "\n";
    if (ch0 != 11 || ch1 != 9 || ch2 != 14)
    {
        std::cerr << "FAIL: State reload did not preserve MIDI channels (expected 11, 9, 14)!\n";
        ok = false;
    }

    if (ok)
    {
        std::cout << "PASS: All MIDI channel isolation, live switching, and persistence tests PASSED 100%!\n";
        return 0;
    }
    return 1;
}
