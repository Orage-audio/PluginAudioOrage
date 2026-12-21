#pragma once

#include "PluginProcessor.h"
#include "../../../shared/OrageTheme.h"
#include "../../../shared/OrageUpdateChecker.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <memory>

namespace plf
{

class OrageBalancerAudioProcessorEditor : public juce::AudioProcessorEditor,
                                          private juce::Timer
{
public:
    explicit OrageBalancerAudioProcessorEditor(OrageBalancerAudioProcessor&);
    ~OrageBalancerAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDoubleClick(const juce::MouseEvent& event) override;

    void refreshDisplayNow();

private:
    class SettingsOverlay;
    class TooltipZone;

    void timerCallback() override;

    void applyReferenceCurve(ReferenceCurve newCurve);
    void applyTonalView(TonalViewMode newView);
    void toggleSpectrumPre();
    void toggleSpectrumPost();
    void toggleSpectrumRef();
    void applyMode(Mode newMode);
    void applyWindow(IntegrationWindow newWindow);
    void toggleFreeze();
    void toggleEqEnabled();
    void toggleEqSpectral();
    void toggleEqDynamics();
    void toggleEqLocked();
    void cycleEqMaxRange();
    void copyReportToClipboard();
    void openSettings();
    void closeSettings();

    static void drawTrafficBadge(juce::Graphics& g,
                                 juce::Rectangle<float> bounds,
                                 const LightEvaluation& eval,
                                 const juce::String& overrideText = {});

    static void drawBandRow(juce::Graphics& g,
                            juce::Rectangle<float> rowArea,
                            const juce::String& name,
                            double pct,
                            double barScaleMaxPct,
                            const LightEvaluation* evalOrNull,
                            bool hasTargetBracket,
                            double targetMinPct,
                            double targetMaxPct,
                            bool dropNoAirBadge);

    static void drawCardFrame(juce::Graphics& g,
                              juce::Rectangle<int> bounds,
                              const juce::String& title,
                              bool accentDash = true);

    void paintTopBar(juce::Graphics& g, juce::Rectangle<int> area);
    void paintTonalBalancePanel(juce::Graphics& g, juce::Rectangle<int> area, const AnalysisSnapshot& snap, const TargetSettings& cfg);
    void paintTonalFineView(juce::Graphics& g, juce::Rectangle<float> plot, juce::Rectangle<float> dbAxis, juce::Rectangle<float> freqAxis,
                            const AnalysisSnapshot& snap, const TargetSettings& cfg);
    void paintTonalBroadView(juce::Graphics& g, juce::Rectangle<float> plot, const AnalysisSnapshot& snap, const TargetSettings& cfg);
    void paintLeftColumn(juce::Graphics& g, juce::Rectangle<int> area, const AnalysisSnapshot& snap, const TargetSettings& cfg);
    void paintRightColumn(juce::Graphics& g, juce::Rectangle<int> area, const AnalysisSnapshot& snap, const TargetSettings& cfg);
    void paintHistoryGraph(juce::Graphics& g, juce::Rectangle<float> area, const AnalysisSnapshot& snap, const TargetSettings& cfg);
    void paintEqPanel(juce::Graphics& g, juce::Rectangle<int> area, const AnalysisSnapshot& snap, const TargetSettings& cfg);
    void paintFooterBar(juce::Graphics& g, juce::Rectangle<int> area, const AnalysisSnapshot& snap, const TargetSettings& cfg);

    OrageBalancerAudioProcessor& processorRef;
    OrageLookAndFeel orageLnf;

    bool frozen = false;
    bool updatingCurveBox = false;
    AnalysisSnapshot displayedSnapshot{};
    TargetSettings   cachedSettings{};
    int copyFeedbackTicks = 0;

    juce::Rectangle<int> integratedDoubleClickArea;

    // Header Controls
    juce::ComboBox   comboReferenceCurve;
    juce::TextButton btnModeMix    { "MIX" };
    juce::TextButton btnModeMaster { "MASTER" };
    juce::TextButton btnWin3s      { "3 s" };
    juce::TextButton btnWin10s     { "10 s" };
    juce::TextButton btnWinReset   { "Tutto" };
    juce::TextButton btnFreeze     { "FREEZE" };
    juce::TextButton btnReset      { "RESET" };
    juce::TextButton btnCopyReport { "COPIA" };
    juce::TextButton btnSettings   { "SOGLIE" };

    // Tonal Balance Layer Toggles (PRE / POST / REF) & View Tabs
    juce::TextButton btnLayerPre   { "PRE" };
    juce::TextButton btnLayerPost  { "POST" };
    juce::TextButton btnLayerRef   { "REF" };
    juce::TextButton btnViewFine   { "FINE (CORRIDOIO)" };
    juce::TextButton btnViewBroad  { "BROAD (4 BANDE)" };

    // Adaptive Balancer Controls (EQ + Loudness / True-Peak)
    juce::TextButton btnEqToggle   { "BYPASS (OFF)" };
    juce::TextButton btnSubEq      { "EQ" };
    juce::TextButton btnSubDyn     { "LUFS/TP" };
    juce::TextButton btnEqLock     { "BLOCCA" };
    juce::TextButton btnEqReset    { "AZZERA" };
    juce::TextButton btnEqMaxRange { "Max +/-12 dB" };
    juce::Slider     sliderEqAmount;
    juce::Label      lblEqAmount   { {}, "INTENSITA" };

    // Tooltip zones
    std::vector<std::unique_ptr<TooltipZone>> tooltipZones;
    TooltipZone* tzTonal      = nullptr;
    TooltipZone* tzIntegrated = nullptr;
    TooltipZone* tzMomentary  = nullptr;
    TooltipZone* tzShortTerm  = nullptr;
    TooltipZone* tzLraPsr     = nullptr;
    TooltipZone* tzTruePeak   = nullptr;
    TooltipZone* tzSamplePeak = nullptr;
    TooltipZone* tzHistory    = nullptr;
    TooltipZone* tzBands      = nullptr;
    TooltipZone* tzCorr       = nullptr;
    TooltipZone* tzSide       = nullptr;
    TooltipZone* tzPlateau    = nullptr;
    TooltipZone* tzSilence    = nullptr;
    TooltipZone* tzEqCurve    = nullptr;

    std::unique_ptr<SettingsOverlay> settingsOverlay;
    juce::TooltipWindow tooltipWindow { this, 450 };
    OrageUpdate::OrageUpdateBadge updateBadge { "balancer", "1.1.0", "Orage Balancer.vst3" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OrageBalancerAudioProcessorEditor)
};

} // namespace plf
