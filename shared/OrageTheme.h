#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <unordered_map>
#include "OrageLogoFont.h"

//==============================================================================
// ORAGE AUDIO DESIGN SYSTEM — "INDUSTRIAL ANALOG RESTRAINT"
// 2-tone dark studio architecture (#000000 + #141417 matte cardstock),
// 1px hairlines (rgba(255,255,255,0.12)), warm Orage amber (#C88318 / #D99B32),
// rectangular 4px buttons, functional LEDs only (#22C55E, #D99B32, #EF4444, #3B82F6),
// Fugaz One exclusively for brand/product wordmark, Montserrat for UI & tabular numbers.
//==============================================================================
namespace OrageTheme
{
    // 1. Two-Tone Dark Architecture
    const juce::Colour BG_BLACK          { 0xFF000000 }; // Pure studio black
    const juce::Colour BG_CARDSTOCK      { 0xFF141417 }; // Matte cardstock surface
    const juce::Colour BG_CARDSTOCK_DEEP { 0xFF0D0D10 }; // Slightly recessed well
    const juce::Colour HAIRLINE          { 0x1FFFFFFF }; // rgba(255,255,255,0.12)
    const juce::Colour HAIRLINE_STRONG   { 0x4DFFFFFF }; // rgba(255,255,255,0.30)

    // 2. Orage Warm Brand Amber (Never neon #FF6A00)
    const juce::Colour AMBER_PRIMARY     { 0xFFC88318 }; // Primary CTA fill (with black text)
    const juce::Colour AMBER_ACCENT      { 0xFFD99B32 }; // Active text, arcs, hairline accents
    const juce::Colour AMBER_DIM         { 0x55D99B32 }; // Subtle active halo

    // 3. Typography Hierarchy
    const juce::Colour TEXT_PRIMARY      { 0xFFF5F5F7 };
    const juce::Colour TEXT_WHITE        { 0xFFFFFFFF };
    const juce::Colour TEXT_SECONDARY    { 0xFF9A9FA9 };
    const juce::Colour TEXT_MUTED        { 0xFF6B707B };
    const juce::Colour TEXT_ON_AMBER     { 0xFF000000 };

    // 4. Functional Hardware LEDs Only
    const juce::Colour LED_GREEN         { 0xFF22C55E }; // Signal / Phase Locked / Safe
    const juce::Colour LED_AMBER         { 0xFFD99B32 }; // Active / 0 dBVu
    const juce::Colour LED_RED           { 0xFFEF4444 }; // Peak / Bypass / Out of Phase
    const juce::Colour LED_BLUE          { 0xFF3B82F6 }; // Drive / Pitch / Sidechain
    const juce::Colour LED_OFF           { 0xFF2B2E36 };

    // Fugaz One — exclusively for Orage wordmark & main product name
    inline juce::Font getOrageLogoFont (float size)
    {
        static auto typeface = juce::Typeface::createSystemTypefaceFor (
            OrageAssets::fugazOneData, static_cast<size_t> (OrageAssets::fugazOneSize));
        if (typeface != nullptr)
            return juce::Font (juce::FontOptions (typeface).withHeight (size));
        return juce::Font (juce::FontOptions (size, juce::Font::bold));
    }

    // Montserrat SemiBold / Bold for UI, controls, headers & tabular values
    inline juce::Font montserratSemiBold (float size, float kerning = 0.03f)
    {
        static auto tf = []() -> juce::Typeface::Ptr {
            auto localAppData = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
            juce::File f = localAppData.getChildFile ("Microsoft/Windows/Fonts/Montserrat-VariableFont_wght.ttf");
            if (! f.existsAsFile())
                f = juce::File ("C:/Users/daniele/AppData/Local/Microsoft/Windows/Fonts/Montserrat-VariableFont_wght.ttf");
            if (f.existsAsFile())
            {
                juce::MemoryBlock mb;
                f.loadFileAsData (mb);
                if (mb.getSize() > 0)
                    return juce::Typeface::createSystemTypefaceFor (mb.getData(), mb.getSize());
            }
            return nullptr;
        }();

        juce::Font f = (tf != nullptr)
                     ? juce::Font (juce::FontOptions (tf).withHeight (size)).boldened()
                     : juce::Font (juce::FontOptions ("Montserrat", size, juce::Font::bold));
        return (kerning != 0.0f) ? f.withExtraKerningFactor (kerning) : f;
    }

    // Montserrat Regular / Medium for readable body & secondary info
    inline juce::Font montserratRegular (float size, float kerning = 0.01f)
    {
        static auto tf = []() -> juce::Typeface::Ptr {
            auto localAppData = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
            juce::File f = localAppData.getChildFile ("Microsoft/Windows/Fonts/Montserrat-VariableFont_wght.ttf");
            if (! f.existsAsFile())
                f = juce::File ("C:/Users/daniele/AppData/Local/Microsoft/Windows/Fonts/Montserrat-VariableFont_wght.ttf");
            if (f.existsAsFile())
            {
                juce::MemoryBlock mb;
                f.loadFileAsData (mb);
                if (mb.getSize() > 0)
                    return juce::Typeface::createSystemTypefaceFor (mb.getData(), mb.getSize());
            }
            return nullptr;
        }();

        juce::Font f = (tf != nullptr)
                     ? juce::Font (juce::FontOptions (tf).withHeight (size))
                     : juce::Font (juce::FontOptions ("Montserrat", size, juce::Font::plain));
        return (kerning != 0.0f) ? f.withExtraKerningFactor (kerning) : f;
    }

    inline juce::Font montserratItalic (float size, float kerning = 0.0f)
    {
        static auto tf = []() -> juce::Typeface::Ptr {
            auto localAppData = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
            juce::File f = localAppData.getChildFile ("Microsoft/Windows/Fonts/Montserrat-Italic-VariableFont_wght.ttf");
            if (! f.existsAsFile())
                f = juce::File ("C:/Users/daniele/AppData/Local/Microsoft/Windows/Fonts/Montserrat-Italic-VariableFont_wght.ttf");
            if (f.existsAsFile())
            {
                juce::MemoryBlock mb;
                f.loadFileAsData (mb);
                if (mb.getSize() > 0)
                    return juce::Typeface::createSystemTypefaceFor (mb.getData(), mb.getSize());
            }
            return nullptr;
        }();

        juce::Font f = (tf != nullptr)
                     ? juce::Font (juce::FontOptions (tf).withHeight (size)).italicised()
                     : juce::Font (juce::FontOptions ("Montserrat", size, juce::Font::italic));
        return (kerning != 0.0f) ? f.withExtraKerningFactor (kerning) : f;
    }

    // Minimalist Functional Hardware LED
    inline void drawFunctionalLed (juce::Graphics& g, float cx, float cy, float radius,
                                   juce::Colour col, bool lit)
    {
        if (lit)
        {
            g.setColour (col.withAlpha (0.28f));
            g.fillEllipse (cx - radius - 3.0f, cy - radius - 3.0f, (radius + 3.0f) * 2.0f, (radius + 3.0f) * 2.0f);
            g.setColour (col);
            g.fillEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
            g.setColour (juce::Colours::white.withAlpha (0.65f));
            g.fillEllipse (cx - radius * 0.42f, cy - radius * 0.48f, radius * 0.55f, radius * 0.42f);
        }
        else
        {
            g.setColour (LED_OFF);
            g.fillEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
            g.setColour (juce::Colours::white.withAlpha (0.14f));
            g.drawEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, 0.8f);
        }
    }

    // Subtle procedural matte cardstock grain texture (~5% opacity)
    inline void drawCardstockGrain (juce::Graphics& g, juce::Rectangle<int> area)
    {
        juce::Random rng (0x4F524147); // deterministic seed
        for (int i = 0; i < (area.getWidth() * area.getHeight()) / 75; ++i)
        {
            const int px = area.getX() + rng.nextInt (juce::jmax (1, area.getWidth()));
            const int py = area.getY() + rng.nextInt (juce::jmax (1, area.getHeight()));
            const bool light = rng.nextBool();
            g.setColour (light ? juce::Colours::white.withAlpha (0.025f)
                               : juce::Colours::black.withAlpha (0.045f));
            g.fillRect (px, py, 1, 1);
        }
    }
}

//==============================================================================
// Orage Industrial Analog Restraint LookAndFeel
//==============================================================================
class OrageLookAndFeel : public juce::LookAndFeel_V4
{
public:
    OrageLookAndFeel()
    {
        using namespace OrageTheme;
        setColour (juce::ComboBox::backgroundColourId, BG_BLACK);
        setColour (juce::ComboBox::textColourId,       TEXT_PRIMARY);
        setColour (juce::ComboBox::outlineColourId,    HAIRLINE_STRONG);
        setColour (juce::ComboBox::arrowColourId,      TEXT_SECONDARY);

        setColour (juce::PopupMenu::backgroundColourId,            BG_CARDSTOCK);
        setColour (juce::PopupMenu::textColourId,                  TEXT_PRIMARY);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xFF23242A));
        setColour (juce::PopupMenu::highlightedTextColourId,       AMBER_ACCENT);

        setColour (juce::TextButton::buttonColourId,   BG_CARDSTOCK);
        setColour (juce::TextButton::buttonOnColourId, AMBER_PRIMARY);
        setColour (juce::TextButton::textColourOffId,  TEXT_PRIMARY);
        setColour (juce::TextButton::textColourOnId,   TEXT_ON_AMBER);

        setColour (juce::Label::textColourId, TEXT_PRIMARY);

        setColour (juce::TooltipWindow::backgroundColourId, BG_BLACK);
        setColour (juce::TooltipWindow::textColourId,       TEXT_PRIMARY);
        setColour (juce::TooltipWindow::outlineColourId,    AMBER_ACCENT);
    }

    struct KnobCache
    {
        int width = 0;
        int height = 0;
        juce::Image image;
        float cx = 0.0f;
        float cy = 0.0f;
        float radius = 0.0f;
        float arcRadius = 0.0f;
    };

    std::unordered_map<const juce::Slider*, KnobCache> knobCaches;

    //--------------------------------------------------------------------------
    // Tactile Matte Black Fluted Rotary Knob (Industrial Analog Restraint)
    //--------------------------------------------------------------------------
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, const float startAngle, const float endAngle,
                           juce::Slider& slider) override
    {
        using namespace OrageTheme;
        auto& cache = knobCaches[&slider];

        if (cache.image.isNull() || cache.width != width || cache.height != height)
        {
            cache.width     = width;
            cache.height    = height;
            cache.cx        = static_cast<float> (width) * 0.5f;
            cache.cy        = static_cast<float> (height) * 0.39f;
            cache.radius    = juce::jmin (static_cast<float> (width) * 0.31f,
                                          static_cast<float> (height) * 0.30f);
            cache.arcRadius = cache.radius * 1.24f;

            cache.image = juce::Image (juce::Image::ARGB, juce::jmax (1, width), juce::jmax (1, height), true);
            juce::Graphics imgG (cache.image);

            const float cx = cache.cx;
            const float cy = cache.cy;
            const float r  = cache.radius;

            // Subtle machined shadow
            imgG.setColour (juce::Colours::black.withAlpha (0.55f));
            imgG.fillEllipse (cx - r * 1.08f, cy - r * 1.02f + 2.5f, r * 2.16f, r * 2.16f);

            // Outer track guide
            juce::Path track;
            track.addCentredArc (cx, cy, cache.arcRadius, cache.arcRadius, 0.0f, startAngle, endAngle, true);
            imgG.setColour (juce::Colours::white.withAlpha (0.14f));
            imgG.strokePath (track, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // Calibration ticks (0..10 style)
            const float tickR = cache.arcRadius + 3.2f;
            for (int t = 0; t < 9; ++t)
            {
                const float frac = static_cast<float> (t) / 8.0f;
                const float a = startAngle + frac * (endAngle - startAngle) - juce::MathConstants<float>::halfPi;
                const float len = (t == 0 || t == 4 || t == 8) ? 3.2f : 1.8f;
                imgG.setColour (juce::Colours::white.withAlpha ((t == 0 || t == 4 || t == 8) ? 0.36f : 0.18f));
                imgG.drawLine (cx + tickR * std::cos (a), cy + tickR * std::sin (a),
                               cx + (tickR + len) * std::cos (a), cy + (tickR + len) * std::sin (a), 1.0f);
            }

            // Matte black fluted body (6 scallops)
            juce::Path fluted;
            const int numFlutes = 6;
            for (int i = 0; i < numFlutes * 2; ++i)
            {
                const float a = static_cast<float> (i) * juce::MathConstants<float>::pi / static_cast<float> (numFlutes);
                const float fr = (i % 2 == 0) ? (r * 0.99f) : (r * 0.90f);
                const float px = cx + fr * std::cos (a);
                const float py = cy + fr * std::sin (a);
                if (i == 0) fluted.startNewSubPath (px, py);
                else        fluted.lineTo (px, py);
            }
            fluted.closeSubPath();

            juce::ColourGradient bodyGrad (juce::Colour (0xFF23252B), cx - r * 0.5f, cy - r * 0.5f,
                                           juce::Colour (0xFF0A0B0E), cx + r * 0.5f, cy + r * 0.5f, false);
            imgG.setGradientFill (bodyGrad);
            imgG.fillPath (fluted);

            // Inner satin cap
            const float capR = r * 0.76f;
            juce::ColourGradient capGrad (juce::Colour (0xFF1D1E23), cx - capR * 0.4f, cy - capR * 0.4f,
                                          juce::Colour (0xFF0E0F12), cx + capR * 0.4f, cy + capR * 0.4f, false);
            imgG.setGradientFill (capGrad);
            imgG.fillEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);

            imgG.setColour (juce::Colours::white.withAlpha (0.14f));
            imgG.drawEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 1.0f);
        }

        const bool isModActive = static_cast<bool> (slider.getProperties().getWithDefault ("moduleActive", true));
        const bool isBipolar   = static_cast<bool> (slider.getProperties().getWithDefault ("bipolar", false));
        const int  accentTag   = static_cast<int>  (slider.getProperties().getWithDefault ("accentTag", 0));

        juce::Colour arcCol = AMBER_ACCENT;
        if (accentTag == 1)      arcCol = LED_GREEN;
        else if (accentTag == 2) arcCol = LED_BLUE;
        if (! isModActive)       arcCol = TEXT_MUTED.withAlpha (0.45f);

        g.setOpacity (isModActive ? 1.0f : 0.48f);
        g.drawImageAt (cache.image, x, y);
        g.setOpacity (1.0f);

        const float angle = startAngle + sliderPos * (endAngle - startAngle);
        const float cx    = static_cast<float> (x) + cache.cx;
        const float cy    = static_cast<float> (y) + cache.cy;

        // Active Value Arc
        if (isBipolar)
        {
            const float midAngle = startAngle + 0.5f * (endAngle - startAngle);
            if (std::abs (angle - midAngle) > 0.01f)
            {
                juce::Path valArc;
                valArc.addCentredArc (cx, cy, cache.arcRadius, cache.arcRadius, 0.0f,
                                      juce::jmin (midAngle, angle), juce::jmax (midAngle, angle), true);
                g.setColour (arcCol);
                g.strokePath (valArc, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }
        else if (sliderPos > 0.003f)
        {
            juce::Path valArc;
            valArc.addCentredArc (cx, cy, cache.arcRadius, cache.arcRadius, 0.0f, startAngle, angle, true);
            g.setColour (arcCol);
            g.strokePath (valArc, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Crisp White Pointer Needle
        juce::Path needle;
        const float needleLen = cache.radius * 0.72f;
        needle.addRoundedRectangle (-1.15f, -cache.radius * 0.88f, 2.3f, needleLen, 1.0f);
        needle.applyTransform (juce::AffineTransform::rotation (angle).translated (cx, cy));
        g.setColour (isModActive ? TEXT_WHITE : TEXT_MUTED);
        g.fillPath (needle);

        // Clean Tabular Readout Pill below knob
        const float valW = juce::jmin (72.0f, static_cast<float> (width - 6));
        const float valH = 18.0f;
        const float valX = static_cast<float> (x) + (static_cast<float> (width) - valW) * 0.5f;
        const float valY = static_cast<float> (y + height) - valH - 1.0f;
        const juce::Rectangle<float> valRect (valX, valY, valW, valH);

        g.setColour (BG_BLACK);
        g.fillRoundedRectangle (valRect, 4.0f);
        g.setColour (isModActive ? HAIRLINE_STRONG.withAlpha (0.45f) : HAIRLINE);
        g.drawRoundedRectangle (valRect, 4.0f, 1.0f);

        g.setColour (isModActive ? TEXT_PRIMARY : TEXT_MUTED);
        g.setFont (montserratSemiBold (10.5f, 0.03f));
        g.drawText (slider.getTextFromValue (slider.getValue()), valRect.toNearestInt(), juce::Justification::centred, false);
    }

    //--------------------------------------------------------------------------
    // Horizontal Minimal Slider (for Humanize inside Pitch OLED panel)
    //--------------------------------------------------------------------------
    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float, float, const juce::Slider::SliderStyle,
                           juce::Slider& slider) override
    {
        using namespace OrageTheme;
        const bool active = static_cast<bool> (slider.getProperties().getWithDefault ("moduleActive", true));
        const float cy = static_cast<float> (y) + static_cast<float> (height) * 0.5f;
        const float trackH = 4.0f;

        g.setColour (juce::Colour (0xFF23252C));
        g.fillRoundedRectangle (static_cast<float> (x), cy - trackH * 0.5f, static_cast<float> (width), trackH, 2.0f);

        const float fillW = juce::jlimit (0.0f, static_cast<float> (width), sliderPos - static_cast<float> (x));
        g.setColour (active ? AMBER_ACCENT : TEXT_MUTED);
        g.fillRoundedRectangle (static_cast<float> (x), cy - trackH * 0.5f, fillW, trackH, 2.0f);

        const float thumbX = juce::jlimit (static_cast<float> (x + 5), static_cast<float> (x + width - 5), sliderPos);
        g.setColour (active ? TEXT_WHITE : TEXT_SECONDARY);
        g.fillRoundedRectangle (thumbX - 4.0f, cy - 6.0f, 8.0f, 12.0f, 2.0f);
    }

    //--------------------------------------------------------------------------
    // Orage Rectangular 4px Buttons (Primary Amber / Hairline / Module Power / Scale Tab)
    //--------------------------------------------------------------------------
    void drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&,
                               bool isHighlighted, bool isDown) override
    {
        using namespace OrageTheme;
        auto area = button.getLocalBounds().toFloat().reduced (0.5f);
        if (isDown)
            area = area.translated (0.0f, 0.5f);

        const bool isPrimary   = static_cast<bool> (button.getProperties().getWithDefault ("primary", false));
        const bool isScaleTab  = static_cast<bool> (button.getProperties().getWithDefault ("scaleTab", false));
        const bool isModPower  = static_cast<bool> (button.getProperties().getWithDefault ("modPower", false));
        const bool isDangerByp = static_cast<bool> (button.getProperties().getWithDefault ("bypassBtn", false));
        const bool isToggled   = button.getToggleState();

        // 1. Scale Tab Style (Minimal horizontal open tab with 2px bottom amber bar)
        if (isScaleTab)
        {
            g.setColour (isToggled ? juce::Colour (0xFF1A1B20) : juce::Colours::transparentBlack);
            g.fillRoundedRectangle (area, 3.0f);
            g.setColour (HAIRLINE);
            g.drawHorizontalLine (static_cast<int> (area.getBottom() - 1.0f), area.getX(), area.getRight());
            if (isToggled)
            {
                g.setColour (AMBER_ACCENT);
                g.fillRect (area.getX() + 2.0f, area.getBottom() - 2.0f, area.getWidth() - 4.0f, 2.0f);
            }
            else if (isHighlighted)
            {
                g.setColour (juce::Colours::white.withAlpha (0.25f));
                g.fillRect (area.getX() + 2.0f, area.getBottom() - 1.5f, area.getWidth() - 4.0f, 1.5f);
            }
            return;
        }

        // 2. Primary CTA Button (Amber fill #C88318 + Black text when active or non-toggle CTA)
        if (isPrimary)
        {
            if (button.getClickingTogglesState() && ! isToggled)
            {
                g.setColour (isHighlighted ? juce::Colour (0xFF202127) : BG_BLACK);
                g.fillRoundedRectangle (area, 4.0f);
                g.setColour (isHighlighted ? AMBER_ACCENT : HAIRLINE_STRONG);
                g.drawRoundedRectangle (area, 4.0f, 1.0f);
            }
            else
            {
                g.setColour (isHighlighted ? AMBER_ACCENT : AMBER_PRIMARY);
                g.fillRoundedRectangle (area, 4.0f);
            }
            return;
        }

        // 3. Module Power Toggle Button
        if (isModPower)
        {
            const int ledTag = static_cast<int> (button.getProperties().getWithDefault ("ledTag", 0));
            juce::Colour activeCol = LED_AMBER;
            if (ledTag == 1)      activeCol = LED_GREEN;
            else if (ledTag == 2) activeCol = LED_BLUE;

            g.setColour (isToggled ? juce::Colour (0xFF1C1D22) : BG_BLACK);
            g.fillRoundedRectangle (area, 4.0f);
            g.setColour (isToggled ? activeCol.withAlpha (0.70f)
                                   : (isHighlighted ? HAIRLINE_STRONG : HAIRLINE));
            g.drawRoundedRectangle (area, 4.0f, 1.0f);
            return;
        }

        // 4. Bypass Toggle (Red functional LED when bypassed)
        if (isDangerByp)
        {
            g.setColour (isToggled ? juce::Colour (0xFF291315) : (isHighlighted ? juce::Colour (0xFF1D1E23) : BG_BLACK));
            g.fillRoundedRectangle (area, 4.0f);
            g.setColour (isToggled ? LED_RED : (isHighlighted ? TEXT_WHITE : HAIRLINE_STRONG));
            g.drawRoundedRectangle (area, 4.0f, 1.0f);
            return;
        }

        // 5. Standard Secondary Hairline Button
        g.setColour (isToggled ? juce::Colour (0xFF221C12) : (isHighlighted ? juce::Colour (0xFF1D1E24) : BG_BLACK));
        g.fillRoundedRectangle (area, 4.0f);
        g.setColour (isToggled ? AMBER_ACCENT : (isHighlighted ? TEXT_WHITE : HAIRLINE_STRONG));
        g.drawRoundedRectangle (area, 4.0f, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
    {
        return OrageTheme::montserratSemiBold (juce::jmin (10.5f, static_cast<float> (buttonHeight) * 0.46f), 0.06f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& button,
                         bool isMouseOverButton, bool) override
    {
        using namespace OrageTheme;
        g.setFont (getTextButtonFont (button, button.getHeight()));

        const bool isPrimary   = static_cast<bool> (button.getProperties().getWithDefault ("primary", false));
        const bool isScaleTab  = static_cast<bool> (button.getProperties().getWithDefault ("scaleTab", false));
        const bool isModPower  = static_cast<bool> (button.getProperties().getWithDefault ("modPower", false));
        const bool isDangerByp = static_cast<bool> (button.getProperties().getWithDefault ("bypassBtn", false));
        const bool isToggled   = button.getToggleState();

        auto bounds = button.getLocalBounds().reduced (4, 1);

        if (isModPower)
        {
            const int ledTag = static_cast<int> (button.getProperties().getWithDefault ("ledTag", 0));
            juce::Colour ledCol = LED_AMBER;
            if (ledTag == 1)      ledCol = LED_GREEN;
            else if (ledTag == 2) ledCol = LED_BLUE;

            drawFunctionalLed (g, static_cast<float> (bounds.getX() + 7),
                               static_cast<float> (bounds.getCentreY()), 3.2f, ledCol, isToggled);
            bounds = bounds.withTrimmedLeft (14);
            g.setColour (isToggled ? TEXT_WHITE : TEXT_SECONDARY);
            g.drawFittedText (button.getButtonText(), bounds, juce::Justification::centred, 1);
            return;
        }

        if (isDangerByp)
        {
            drawFunctionalLed (g, static_cast<float> (bounds.getX() + 7),
                               static_cast<float> (bounds.getCentreY()), 3.0f, LED_RED, isToggled);
            bounds = bounds.withTrimmedLeft (13);
            g.setColour (isToggled ? LED_RED : (isMouseOverButton ? TEXT_WHITE : TEXT_PRIMARY));
            g.drawFittedText (button.getButtonText(), bounds, juce::Justification::centred, 1);
            return;
        }

        if (isPrimary)
        {
            const bool amberFill = (! button.getClickingTogglesState()) || isToggled;
            g.setColour (amberFill ? TEXT_ON_AMBER : (isMouseOverButton ? AMBER_ACCENT : TEXT_PRIMARY));
            g.drawFittedText (button.getButtonText(), bounds, juce::Justification::centred, 1);
            return;
        }

        if (isScaleTab)
        {
            g.setColour (isToggled ? AMBER_ACCENT : (isMouseOverButton ? TEXT_WHITE : TEXT_SECONDARY));
            g.drawFittedText (button.getButtonText(), bounds, juce::Justification::centred, 1);
            return;
        }

        g.setColour (isToggled ? AMBER_ACCENT : (isMouseOverButton ? TEXT_WHITE : TEXT_PRIMARY));
        g.drawFittedText (button.getButtonText(), bounds, juce::Justification::centred, 1);
    }

    //--------------------------------------------------------------------------
    // Clean Dark Studio ComboBox (4px corner, hairline border)
    //--------------------------------------------------------------------------
    void drawComboBox (juce::Graphics& g, int width, int height, bool isDown,
                       int, int, int, int, juce::ComboBox& box) override
    {
        using namespace OrageTheme;
        auto r = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (width), static_cast<float> (height)).reduced (0.5f);

        g.setColour (BG_BLACK);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour ((box.hasKeyboardFocus (true) || isDown) ? AMBER_ACCENT : HAIRLINE_STRONG);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);

        const float ax = r.getRight() - 12.0f;
        const float ay = r.getCentreY();
        juce::Path chev;
        chev.startNewSubPath (ax - 3.2f, ay - 1.8f);
        chev.lineTo (ax, ay + 1.8f);
        chev.lineTo (ax + 3.2f, ay - 1.8f);
        g.setColour (TEXT_SECONDARY);
        g.strokePath (chev, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override
    {
        return OrageTheme::montserratSemiBold (10.5f, 0.02f);
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (8, 1, box.getWidth() - 22, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
        label.setColour (juce::Label::textColourId, OrageTheme::TEXT_PRIMARY);
    }

    void drawPopupMenuBackground (juce::Graphics& g, int width, int height) override
    {
        using namespace OrageTheme;
        g.fillAll (BG_CARDSTOCK);
        g.setColour (HAIRLINE_STRONG);
        g.drawRect (0, 0, width, height, 1);
    }

    juce::Font getPopupMenuFont() override
    {
        return OrageTheme::montserratRegular (12.0f, 0.02f);
    }
};
