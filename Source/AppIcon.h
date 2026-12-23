#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PortaLookAndFeel.h"

// The app icon: a cassette on a slate tile, in the app's own colours. Drawn on a square of
// `size` pixels following the macOS icon grid (an 824/1024 rounded tile with room for its shadow).
// Rendered to Resources/AppIcon.png with `PorterStudio --render-icon out.png`.
namespace AppIcon
{
    inline void draw (juce::Graphics& g, float size)
    {
        using juce::Colour;
        using juce::Rectangle;
        const float u = size / 1024.0f;   // design units: a 1024 canvas
        auto R = [u] (float x, float y, float w, float h) { return Rectangle<float> (x * u, y * u, w * u, h * u); };

        // ---- tile, with a soft drop shadow ----
        const auto tile = R (100, 100, 824, 824);
        const float corner = 185.0f * u;
        for (int i = 6; i > 0; --i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.035f));
            g.fillRoundedRectangle (tile.translated (0, 10.0f * u).expanded ((float) i * 3.0f * u), corner + (float) i * 3.0f * u);
        }
        g.setGradientFill (juce::ColourGradient (Porta::slate.bodyLight.brighter (0.08f), tile.getCentreX(), tile.getY(),
                                                 Porta::slate.bodyDark.darker (0.15f), tile.getCentreX(), tile.getBottom(), false));
        g.fillRoundedRectangle (tile, corner);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawRoundedRectangle (tile.reduced (1.5f * u), corner, 3.0f * u);

        // the cassette is centred on the tile
        juce::Graphics::ScopedSaveState saved (g);
        g.addTransform (juce::AffineTransform::translation (0.0f, 24.0f * u));

        // ---- cassette shell ----
        const auto shell = R (172, 262, 680, 452);
        const float shellCorner = 34.0f * u;
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (shell.translated (0, 14.0f * u), shellCorner);
        g.setGradientFill (juce::ColourGradient (Colour (0xff34393e), shell.getCentreX(), shell.getY(),
                                                 Colour (0xff1b1e21), shell.getCentreX(), shell.getBottom(), false));
        g.fillRoundedRectangle (shell, shellCorner);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawRoundedRectangle (shell.reduced (2.0f * u), shellCorner, 3.0f * u);

        // screws in the corners
        for (auto [x, y] : { std::pair { 204.0f, 294.0f }, std::pair { 820.0f, 294.0f },
                             std::pair { 204.0f, 682.0f }, std::pair { 820.0f, 682.0f } })
        {
            g.setColour (Colour (0xff0f1113));
            g.fillEllipse (R (x - 11, y - 11, 22, 22));
            g.setColour (Colour (0xff5a6066));
            g.drawLine ((x - 6) * u, y * u, (x + 6) * u, y * u, 3.0f * u);
        }

        // ---- label ----
        const auto label = R (226, 300, 572, 300);
        g.setColour (Porta::slate.capCream);
        g.fillRoundedRectangle (label, 18.0f * u);

        // writing lines across the top, and the red band near the bottom
        g.setColour (Porta::slate.keyText.withAlpha (0.18f));
        for (float y : { 336.0f, 362.0f })
            g.fillRoundedRectangle (R (262, y, 500, 6), 3.0f * u);
        g.setColour (Porta::slate.capLine);
        g.fillRect (R (226, 552, 572, 22));
        g.setColour (Porta::slate.accent);
        g.fillRect (R (226, 574, 572, 10));

        // ---- the window, with both reels and the tape between them ----
        const auto window = R (318, 392, 388, 132);
        g.setColour (Porta::slate.slot);
        g.fillRoundedRectangle (window, 66.0f * u);

        const juce::Point<float> leftHub (406.0f * u, 458.0f * u), rightHub (618.0f * u, 458.0f * u);
        // wound tape: more on the left reel
        g.setColour (Colour (0xff4a3428));
        g.fillEllipse (Rectangle<float> (118.0f * u, 118.0f * u).withCentre (leftHub));
        g.fillEllipse (Rectangle<float> (84.0f * u, 84.0f * u).withCentre (rightHub));
        g.setColour (Colour (0xff6b4a37).withAlpha (0.6f));
        g.drawEllipse (Rectangle<float> (104.0f * u, 104.0f * u).withCentre (leftHub), 2.0f * u);

        // hubs: cream rings with six teeth
        for (auto hub : { leftHub, rightHub })
        {
            g.setColour (Porta::slate.capCream);
            g.fillEllipse (Rectangle<float> (60.0f * u, 60.0f * u).withCentre (hub));
            g.setColour (Porta::slate.slot);
            g.fillEllipse (Rectangle<float> (34.0f * u, 34.0f * u).withCentre (hub));
            g.setColour (Porta::slate.capCream);
            for (int t = 0; t < 6; ++t)
            {
                const float a = juce::MathConstants<float>::twoPi * (float) t / 6.0f;
                const auto dir = juce::Point<float> (std::cos (a), std::sin (a));
                g.drawLine (juce::Line<float> (hub + dir * (11.0f * u), hub + dir * (18.0f * u)), 5.0f * u);
            }
        }

        // ---- the bottom of the shell, where the tape meets the heads ----
        juce::Path foot;
        foot.startNewSubPath (286.0f * u, 714.0f * u);
        foot.lineTo (318.0f * u, 632.0f * u);
        foot.lineTo (706.0f * u, 632.0f * u);
        foot.lineTo (738.0f * u, 714.0f * u);
        foot.closeSubPath();
        g.setColour (Colour (0xff2a2e32));
        g.fillPath (foot);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.strokePath (foot, juce::PathStrokeType (3.0f * u));
        g.setColour (Colour (0xff0f1113));
        for (float x : { 372.0f, 500.0f, 652.0f })
            g.fillRoundedRectangle (R (x - 14, 660, 28, 28), 5.0f * u);
        g.setColour (Colour (0xff4a3428));
        g.fillRect (R (330, 700, 364, 8));   // the tape running across the bottom
    }
}
