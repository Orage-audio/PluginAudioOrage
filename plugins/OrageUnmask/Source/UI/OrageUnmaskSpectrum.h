#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "../DSP/SpectralCarverEngine.h"
#include "../../../../shared/OrageTheme.h"
#include <cmath>

namespace orage_unmask
{

class OrageUnmaskSpectrum : public juce::Component
{
public:
    OrageUnmaskSpectrum()
    {
        setOpaque (false);
    }

    void updateTelemetry (const TelemetryData& data, bool isBypassed)
    {
        latestTelemetry = data;
        bypassed = isBypassed;

        for (int i = 0; i < 4; ++i)
            smoothedCuts[i] += 0.25f * (data.bandCutsDb[static_cast<size_t> (i)] - smoothedCuts[i]);

        smoothedScLvl += 0.20f * (data.sidechainRmsDb - smoothedScLvl);
        smoothedBgLvl += 0.20f * (data.backgroundRmsDb - smoothedBgLvl);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace OrageTheme;
        auto bounds = getLocalBounds().toFloat();

        // Recessed pure studio black OLED display
        g.setColour (BG_BLACK);
        g.fillRoundedRectangle (bounds, 6.0f);
        g.setColour (HAIRLINE_STRONG.withAlpha (0.35f));
        g.drawRoundedRectangle (bounds.reduced (0.5f), 6.0f, 1.0f);

        auto headerRow = bounds.reduced (14.0f, 8.0f).removeFromTop (18.0f);
        drawLegend (g, headerRow);

        auto plotArea = bounds.reduced (14.0f, 10.0f);
        plotArea.removeFromTop (24.0f);
        auto freqAxisArea = plotArea.removeFromBottom (16.0f);
        auto dbAxisArea   = plotArea.removeFromLeft (30.0f);

        const float width  = plotArea.getWidth();
        const float height = plotArea.getHeight();
        if (width <= 10.0f || height <= 10.0f)
            return;

        // Subtle vertical frequency grid
        const float freqGrid[] = { 100.0f, 250.0f, 500.0f, 1000.0f, 2500.0f, 5000.0f, 10000.0f };
        const char* freqLabels[] = { "100", "250", "500", "1k", "2.5k", "5k", "10k" };

        g.setFont (montserratRegular (9.5f, 0.02f));
        for (size_t i = 0; i < 7; ++i)
        {
            const float x = freqToX (freqGrid[i], plotArea.getX(), width);
            g.setColour (HAIRLINE.withAlpha (0.65f));
            g.drawVerticalLine (juce::roundToInt (x), plotArea.getY(), plotArea.getBottom());

            g.setColour (TEXT_MUTED);
            g.drawText (freqLabels[i],
                        juce::Rectangle<float> (x - 18.0f, freqAxisArea.getY() + 2.0f, 36.0f, 13.0f),
                        juce::Justification::centred, false);
        }

        // Subtle horizontal dB grid
        const float dbGrid[] = { 0.0f, -6.0f, -12.0f, -18.0f, -24.0f };
        for (float db : dbGrid)
        {
            const float y = dbToY (db, plotArea.getY(), height);
            g.setColour (db == 0.0f ? HAIRLINE_STRONG.withAlpha (0.45f) : HAIRLINE.withAlpha (0.55f));
            g.drawHorizontalLine (juce::roundToInt (y), plotArea.getX(), plotArea.getRight());

            g.setColour (TEXT_MUTED);
            g.drawText (juce::String (juce::roundToInt (db)),
                        juce::Rectangle<float> (dbAxisArea.getX(), y - 6.0f, dbAxisArea.getWidth() - 4.0f, 12.0f),
                        juce::Justification::centredRight, false);
        }

        // 1. Background Track Silhouette (Neutral studio silver)
        {
            juce::Path bgPath;
            juce::Path bgFill;
            const int numPoints = 72;

            for (int i = 0; i <= numPoints; ++i)
            {
                const float normX = static_cast<float> (i) / static_cast<float> (numPoints);
                const float px = plotArea.getX() + normX * width;
                const float f = xToFreq (px, plotArea.getX(), width);

                float baseDb = -22.0f - 12.0f * std::log10 (f / 100.0f + 0.1f);
                if (smoothedBgLvl > -70.0f)
                    baseDb += (smoothedBgLvl + 30.0f) * 0.42f;
                else
                    baseDb = -60.0f;

                if (! bypassed)
                {
                    for (int b = 0; b < 4; ++b)
                    {
                        const float dist = std::abs (std::log2 (f / latestTelemetry.bandFreqs[static_cast<size_t> (b)]));
                        if (dist < 0.6f)
                        {
                            const float w = std::cos (dist * 3.14159f * 0.8f);
                            if (w > 0.0f)
                                baseDb += smoothedCuts[b] * w;
                        }
                    }
                }

                const float y = dbToY (std::clamp (baseDb, -60.0f, 6.0f), plotArea.getY(), height);
                if (i == 0)
                {
                    bgPath.startNewSubPath (px, y);
                    bgFill.startNewSubPath (px, plotArea.getBottom());
                    bgFill.lineTo (px, y);
                }
                else
                {
                    bgPath.lineTo (px, y);
                    bgFill.lineTo (px, y);
                }
            }
            bgFill.lineTo (plotArea.getRight(), plotArea.getBottom());
            bgFill.closeSubPath();

            juce::ColourGradient bgGrad (TEXT_SECONDARY.withAlpha (0.16f), plotArea.getX(), plotArea.getY(),
                                         TEXT_SECONDARY.withAlpha (0.01f), plotArea.getX(), plotArea.getBottom(), false);
            g.setGradientFill (bgGrad);
            g.fillPath (bgFill);

            g.setColour (TEXT_SECONDARY.withAlpha (0.65f));
            g.strokePath (bgPath, juce::PathStrokeType (1.35f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 2. Protagonist Sidechain Silhouette (Functional LED_BLUE)
        if (latestTelemetry.isSidechainActive && ! bypassed)
        {
            juce::Path scPath;
            juce::Path scFill;
            const int numPoints = 72;

            for (int i = 0; i <= numPoints; ++i)
            {
                const float normX = static_cast<float> (i) / static_cast<float> (numPoints);
                const float px = plotArea.getX() + normX * width;
                const float f = xToFreq (px, plotArea.getX(), width);

                float leadDb = -20.0f;
                const float b1 = std::exp (-0.5f * std::pow (std::log2 (f / 280.0f) / 0.50f, 2.0f)) * 9.0f;
                const float b2 = std::exp (-0.5f * std::pow (std::log2 (f / 2200.0f) / 0.45f, 2.0f)) * 12.0f;
                leadDb += b1 + b2;

                if (smoothedScLvl > -70.0f)
                    leadDb += (smoothedScLvl + 24.0f) * 0.50f;
                else
                    leadDb = -60.0f;

                const float y = dbToY (std::clamp (leadDb, -60.0f, 6.0f), plotArea.getY(), height);
                if (i == 0)
                {
                    scPath.startNewSubPath (px, y);
                    scFill.startNewSubPath (px, plotArea.getBottom());
                    scFill.lineTo (px, y);
                }
                else
                {
                    scPath.lineTo (px, y);
                    scFill.lineTo (px, y);
                }
            }
            scFill.lineTo (plotArea.getRight(), plotArea.getBottom());
            scFill.closeSubPath();

            juce::ColourGradient scGrad (LED_BLUE.withAlpha (0.20f), plotArea.getX(), plotArea.getY(),
                                         LED_BLUE.withAlpha (0.01f), plotArea.getX(), plotArea.getBottom(), false);
            g.setGradientFill (scGrad);
            g.fillPath (scFill);

            g.setColour (LED_BLUE.withAlpha (0.90f));
            g.strokePath (scPath, juce::PathStrokeType (1.75f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 3. Composite Dynamic Carving EQ Curve (Warm Orage Amber #D99B32)
        if (! bypassed)
        {
            juce::Path carvePath;
            juce::Path carveFill;
            const float zeroY = dbToY (0.0f, plotArea.getY(), height);
            const int numPoints = 96;

            for (int i = 0; i <= numPoints; ++i)
            {
                const float normX = static_cast<float> (i) / static_cast<float> (numPoints);
                const float px = plotArea.getX() + normX * width;
                const float f = xToFreq (px, plotArea.getX(), width);

                float totalCut = 0.0f;
                for (int b = 0; b < 4; ++b)
                {
                    const float dist = std::abs (std::log2 (f / latestTelemetry.bandFreqs[static_cast<size_t> (b)]));
                    if (dist < 0.75f)
                    {
                        const float bell = std::exp (-0.5f * std::pow (dist / 0.28f, 2.0f));
                        totalCut += smoothedCuts[b] * bell;
                    }
                }

                const float y = dbToY (std::clamp (totalCut, -24.0f, 0.0f), plotArea.getY(), height);
                if (i == 0)
                {
                    carvePath.startNewSubPath (px, y);
                    carveFill.startNewSubPath (px, zeroY);
                    carveFill.lineTo (px, y);
                }
                else
                {
                    carvePath.lineTo (px, y);
                    carveFill.lineTo (px, y);
                }
            }
            carveFill.lineTo (plotArea.getRight(), zeroY);
            carveFill.closeSubPath();

            g.setColour (AMBER_ACCENT.withAlpha (0.14f));
            g.fillPath (carveFill);
            g.setColour (AMBER_ACCENT);
            g.strokePath (carvePath, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 4. Adaptive Band Nodes & Carving dB Tags
        for (int b = 0; b < 4; ++b)
        {
            const float f = latestTelemetry.bandFreqs[static_cast<size_t> (b)];
            const float cut = bypassed ? 0.0f : smoothedCuts[b];
            const float x = freqToX (f, plotArea.getX(), width);

            // Subtle amber anchor guide
            g.setColour (AMBER_ACCENT.withAlpha (0.18f));
            g.drawVerticalLine (juce::roundToInt (x), plotArea.getY() + 4.0f, plotArea.getBottom() - 2.0f);

            if (std::abs (cut) > 0.35f)
            {
                const float markerY = dbToY (cut, plotArea.getY(), height);

                g.setColour (AMBER_ACCENT.withAlpha (0.28f));
                g.fillEllipse (x - 8.0f, markerY - 8.0f, 16.0f, 16.0f);

                g.setColour (AMBER_ACCENT);
                g.fillEllipse (x - 4.0f, markerY - 4.0f, 8.0f, 8.0f);

                g.setColour (TEXT_WHITE);
                g.drawEllipse (x - 4.0f, markerY - 4.0f, 8.0f, 8.0f, 1.0f);

                const juce::String tag = juce::String (cut, 1) + " dB";
                const float tagY = juce::jlimit (plotArea.getY() + 2.0f, plotArea.getBottom() - 18.0f, markerY + 9.0f);
                g.setFont (montserratSemiBold (10.0f, 0.02f));
                g.setColour (AMBER_ACCENT);
                g.drawText (tag, juce::Rectangle<float> (x - 28.0f, tagY, 56.0f, 14.0f),
                            juce::Justification::centred, false);
            }
        }

        if (bypassed)
        {
            g.setColour (BG_BLACK.withAlpha (0.55f));
            g.fillRect (plotArea);
            g.setColour (TEXT_MUTED);
            g.setFont (montserratSemiBold (12.0f, 0.16f));
            g.drawText ("BYPASS ATTIVO  |  SEGNALE DIRETTO", plotArea, juce::Justification::centred, false);
        }
    }

private:
    void drawLegend (juce::Graphics& g, juce::Rectangle<float> area)
    {
        using namespace OrageTheme;
        g.setFont (montserratSemiBold (9.5f, 0.10f));

        auto drawItem = [&] (float& cursorX, juce::Colour col, const juce::String& label, float w)
        {
            g.setColour (col);
            g.fillRect (cursorX, area.getCentreY() - 1.5f, 10.0f, 3.0f);
            g.setColour (TEXT_SECONDARY);
            g.drawText (label, juce::Rectangle<float> (cursorX + 14.0f, area.getY(), w, area.getHeight()),
                        juce::Justification::centredLeft, false);
            cursorX += w + 24.0f;
        };

        float cx = area.getX();
        drawItem (cx, LED_BLUE,       "PROTAGONISTA (SIDECHAIN)", 168.0f);
        drawItem (cx, TEXT_SECONDARY, "SOTTOFONDO (SCOLPITO)",    158.0f);
        drawItem (cx, AMBER_ACCENT,   "TAGLIO DINAMICO",           124.0f);

        // Right-aligned live peak headroom indicator
        const juce::String hrText = (! bypassed && latestTelemetry.maxHeadroomGainedDb > 0.3f)
            ? ("SPAZIO LIBERATO  +" + juce::String (latestTelemetry.maxHeadroomGainedDb, 1) + " dB")
            : "IN ASCOLTO SPETTRALE";
        g.setColour ((! bypassed && latestTelemetry.maxHeadroomGainedDb > 0.3f) ? AMBER_ACCENT : TEXT_MUTED);
        g.drawText (hrText, area.withTrimmedLeft (cx), juce::Justification::centredRight, false);
    }

    static float freqToX (float freq, float startX, float width)
    {
        const float minLog = std::log10 (20.0f);
        const float maxLog = std::log10 (20000.0f);
        const float norm = (std::log10 (std::clamp (freq, 20.0f, 20000.0f)) - minLog) / (maxLog - minLog);
        return startX + norm * width;
    }

    static float xToFreq (float x, float startX, float width)
    {
        const float norm = std::clamp ((x - startX) / width, 0.0f, 1.0f);
        const float minLog = std::log10 (20.0f);
        const float maxLog = std::log10 (20000.0f);
        return std::pow (10.0f, minLog + norm * (maxLog - minLog));
    }

    static float dbToY (float db, float startY, float height)
    {
        const float norm = (db - 6.0f) / (-60.0f - 6.0f);
        return startY + std::clamp (norm, 0.0f, 1.0f) * height;
    }

    TelemetryData latestTelemetry;
    float smoothedCuts[4] { 0.0f, 0.0f, 0.0f, 0.0f };
    float smoothedScLvl { -100.0f };
    float smoothedBgLvl { -100.0f };
    bool bypassed { false };
};

} // namespace orage_unmask
