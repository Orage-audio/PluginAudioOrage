#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "UI/OrageUnmaskSpectrum.h"
#include "../../../shared/OrageTheme.h"
#include "../../../shared/OrageUpdateChecker.h"

class OrageUnmaskAudioProcessorEditor : public juce::AudioProcessorEditor,
                                        private juce::Timer
{
public:
    explicit OrageUnmaskAudioProcessorEditor (OrageUnmaskAudioProcessor&);
    ~OrageUnmaskAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void refreshDisplayNow();

private:
    struct LabeledKnob
    {
        juce::Slider slider;
        juce::Label  title;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void setupKnob (LabeledKnob& k, const char* paramId, const juce::String& title,
                    const juce::String& suffix, int decimals, int accentTag);
    void layoutKnob (LabeledKnob& k, juce::Rectangle<int> cell);
    void drawPanelFrame (juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& title, bool active);
    void paintDiagnostics (juce::Graphics& g, juce::Rectangle<int> bounds, const orage_unmask::TelemetryData& t, bool bypassed);
    void timerCallback() override;

    OrageUnmaskAudioProcessor& audioProcessor;
    OrageLookAndFeel orageLnf;

    // Header
    juce::TextButton bypassButton { "BYPASS" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;

    // Center OLED Spectrum
    orage_unmask::OrageUnmaskSpectrum spectrumVisualizer;

    // Main Rotary Knobs (Orage Fluted Matte Black)
    LabeledKnob focusKnob;
    LabeledKnob thresholdKnob;
    LabeledKnob releaseKnob;
    LabeledKnob scHpKnob;

    // Transient Safe Module Toggle
    juce::TextButton transientSafeButton { "SALVA ATTACCHI" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> transientSafeAttachment;

    // Layout rects
    juce::Rectangle<int> controlsPanelRect;
    juce::Rectangle<int> transientColRect;
    juce::Rectangle<int> diagnosticPanelRect;

    // Resizer & Auto-Update Badge
    juce::ComponentBoundsConstrainer resizeLimits;
    juce::TooltipWindow tooltipWindow { this, 500 };
    OrageUpdate::OrageUpdateBadge updateBadge { "unmask", "1.0.0", "Orage Unmask.vst3" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OrageUnmaskAudioProcessorEditor)
};
