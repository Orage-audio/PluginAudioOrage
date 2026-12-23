#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "OrageTheme.h"
#include "DrumStripComponent.h"
#include "../../../shared/OrageUpdateChecker.h"

//==============================================================================
// DrumForge Main Editor Window (4-Lane Artist Drum Generator & Sequencer)
//==============================================================================
class DrumForgeAudioProcessorEditor : public juce::AudioProcessorEditor,
                                      public juce::DragAndDropContainer,
                                      private juce::Timer
{
public:
    explicit DrumForgeAudioProcessorEditor (DrumForgeAudioProcessor&);
    ~DrumForgeAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void renderCachedShadows (int width, int height);
    void recalculateWindowHeight();

    DrumForgeAudioProcessor& audioProcessor;
    OrageLookAndFeel customLookAndFeel;
    juce::Image cachedBackground;

    // 1. Global Header Controls
    juce::ComboBox masterArtistBox;
    juce::ComboBox drumMapBox;

    juce::TextButton fullKitGenBtn { "FULL KIT GROOVE" };
    juce::TextButton fillBtn       { "ARTIST FILL" };
    juce::TextButton evolve8BarBtn { "8-BAR EVOLVE" };
    juce::TextButton runBtn        { "FREE RUN" };
    juce::TextButton previewBtn    { "PREVIEW KIT" };
    juce::TextButton dragMidiBtn   { "DRAG MIDI KIT" };

    using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<ComboAttachment>  masterArtistAttach, drumMapAttach;
    std::unique_ptr<ButtonAttachment> evolve8BarAttach, runAttach, previewAttach;

    // 2. The 4 Horizontal Drum Sequence Lanes
    std::array<std::unique_ptr<DrumStripComponent>, DrumForge::kNumTracks> strips;
    int deviceCheckCounter = 0;
    OrageUpdate::OrageUpdateBadge updateBadge { "drumforge", "1.1.0", "DrumForge.vst3" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrumForgeAudioProcessorEditor)
};
