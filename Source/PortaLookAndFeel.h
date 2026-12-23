#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Two panel looks. Slate: sampled from a 424 MKIII (slate-blue body, colour-coded knob caps, cream fader
// caps with a red index line, warm light-grey keys, red display). Walnut: a late-80s 8-track console
// (dark brown-grey panel, orange / yellow / blue / cream caps, beige faders, red master, green display).
// Everything themeable reads Porta::ui at paint time; MainComponent swaps it and restyles.
namespace Porta
{
    struct Palette
    {
        juce::Colour body, bodyDark, bodyLight, text, textDim;
        juce::Colour knobGain, knobEq, knobComp, knobPan, knobClick, accent;   // accent: KEEP knob, loop handles, markers
        juce::Colour keyOn;                      // latched keys (STEREO)
        juce::Colour skirt, skirtRib;            // knob bodies
        juce::Colour capCream, capLine, capMaster;
        juce::Colour key, keyText, slot;
        juce::Colour displayBg, display, displayDim;   // counter, tempo, loop window
    };

    inline const Palette slate {
        juce::Colour (0xff5b6874u), juce::Colour (0xff444f59u), juce::Colour (0xff6e7b87u), juce::Colour (0xffeef1f3u), juce::Colour (0xffc0c8cfu),
        juce::Colour (0xffdc5d5bu), juce::Colour (0xff8ba7cdu), juce::Colour (0xff75afcbu), juce::Colour (0xff8a8e90u), juce::Colour (0xff79c4b1u), juce::Colour (0xfff49e58u),
        juce::Colour (0xff8ba7cdu),
        juce::Colour (0xff353b41u), juce::Colour (0xff262a2eu),
        juce::Colour (0xffe7e0d9u), juce::Colour (0xffd8402eu), juce::Colour (0xffe7e0d9u),
        juce::Colour (0xffd7cdc2u), juce::Colour (0xff2b2f33u), juce::Colour (0xff171717u),
        juce::Colour (0xff160505u), juce::Colour (0xffff3b2fu), juce::Colour (0xff3d0d0au) };

    inline const Palette walnut {
        juce::Colour (0xff4a4440u), juce::Colour (0xff36312du), juce::Colour (0xff615953u), juce::Colour (0xfff2ede2u), juce::Colour (0xffc9c0b1u),
        juce::Colour (0xffdd5a2eu), juce::Colour (0xffe2a62cu), juce::Colour (0xff3f8ed4u), juce::Colour (0xffd8cfb4u), juce::Colour (0xff42a862u), juce::Colour (0xffee8c2cu),
        juce::Colour (0xffd9a443u),
        juce::Colour (0xff201d1bu), juce::Colour (0xff100e0du),
        juce::Colour (0xffd9ceb0u), juce::Colour (0xff3a322bu), juce::Colour (0xffd8432fu),
        juce::Colour (0xffddd4bbu), juce::Colour (0xff2b2622u), juce::Colour (0xff121010u),
        juce::Colour (0xff03130au), juce::Colour (0xff3cf57cu), juce::Colour (0xff0a3218u) };

    enum class Look { slate, walnut };
    inline Palette ui = slate;
    inline Look look = Look::slate;
    inline void setLook (Look l) { look = l; ui = l == Look::walnut ? walnut : slate; }

    // not themed: meters and lamps
    const juce::Colour vfdRed { 0xffff3b2f };
    const juce::Colour vfdDim { 0xff3d0d0a };

    // channel meter states: playing back / input monitoring / recording
    const juce::Colour meterGreen    { 0xff4fe063 };
    const juce::Colour meterGreenDim { 0xff0f2c13 };
    const juce::Colour meterAmber    { 0xffffa53a };
    const juce::Colour meterAmberDim { 0xff3a2509 };

    const juce::Colour ledGreen { 0xff5ad66b };
    const juce::Colour ledRed   { 0xffff3b2f };
    const juce::Colour ledAmber { 0xffffa640 };
    const juce::Colour ledYellow { 0xffffe14d };

    // Buttons with this property get a hardware-style LED that lights when toggled on,
    // instead of changing colour.
    inline const juce::Identifier ledProperty { "ledColour" };

    inline void setLed (juce::Button& b, juce::Colour c)
    {
        b.getProperties().set (ledProperty, (juce::int64) c.getARGB());
    }
}

class PortaLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PortaLookAndFeel() { applyPalette(); }

    // Call after Porta::setLook, then restyle components that set their own colours.
    void applyPalette()
    {
        const auto& p = Porta::ui;
        setColourScheme ({ p.body,      // windowBackground
                           p.bodyDark,  // widgetBackground
                           p.bodyDark,  // menuBackground
                           p.bodyLight, // outline
                           p.text,      // defaultText
                           p.bodyLight, // defaultFill
                           p.keyText,   // highlightedText
                           p.keyOn,     // highlightedFill
                           p.text });   // menuText
        setColour (juce::Slider::thumbColourId, p.capCream);
        setColour (juce::TextButton::buttonColourId, Porta::ui.key);
        setColour (juce::TextButton::buttonOnColourId, Porta::ui.key);
        setColour (juce::TextButton::textColourOffId, Porta::ui.keyText);
        setColour (juce::TextButton::textColourOnId, Porta::ui.keyText);

        setColour (juce::ComboBox::backgroundColourId, Porta::ui.bodyDark);
        setColour (juce::ComboBox::outlineColourId, Porta::ui.bodyLight);
        setColour (juce::ComboBox::textColourId, Porta::ui.text);
        setColour (juce::ComboBox::arrowColourId, Porta::ui.textDim);

        setColour (juce::Slider::textBoxBackgroundColourId, Porta::ui.bodyDark);
        setColour (juce::Slider::textBoxOutlineColourId, Porta::ui.bodyLight);
        setColour (juce::Slider::textBoxTextColourId, Porta::ui.text);
        setColour (juce::Slider::rotarySliderFillColourId, Porta::ui.knobPan);

        setColour (juce::Label::textColourId, Porta::ui.text);
        setColour (juce::ToggleButton::textColourId, Porta::ui.text);
        setColour (juce::ToggleButton::tickColourId, Porta::ui.text);
        setColour (juce::ToggleButton::tickDisabledColourId, Porta::ui.textDim);

        setColour (juce::TooltipWindow::backgroundColourId, Porta::ui.key);
        setColour (juce::TooltipWindow::textColourId, Porta::ui.keyText);
        setColour (juce::TooltipWindow::outlineColourId, Porta::ui.bodyDark);

        setColour (juce::AlertWindow::backgroundColourId, Porta::ui.body);
        setColour (juce::AlertWindow::textColourId, Porta::ui.text);
        setColour (juce::AlertWindow::outlineColourId, Porta::ui.bodyDark);
    }

    //==============================================================================
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        const auto area = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const float radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 6.0f;
        const auto c = area.getCentre();
        const float angle = startAngle + pos * (endAngle - startAngle);

        // scale dots printed on the panel
        g.setColour (Porta::ui.textDim.withAlpha (0.8f));
        for (int i = 0; i <= 10; ++i)
        {
            const float a = startAngle + (float) i / 10.0f * (endAngle - startAngle);
            const auto p = c.getPointOnCircumference (radius + 4.0f, a);
            g.fillEllipse (p.x - 1.0f, p.y - 1.0f, 2.0f, 2.0f);
        }

        // ribbed dark skirt
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (c.translated (0.0f, 1.5f)));
        g.setColour (Porta::ui.skirt);
        g.fillEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (c));
        g.setColour (Porta::ui.skirtRib);
        for (int i = 0; i < 24; ++i)
        {
            const float a = (float) i / 24.0f * juce::MathConstants<float>::twoPi;
            g.drawLine (juce::Line<float> (c.getPointOnCircumference (radius * 0.78f, a),
                                           c.getPointOnCircumference (radius, a)), 1.0f);
        }

        // coloured cap
        const auto capColour = slider.findColour (juce::Slider::rotarySliderFillColourId);
        const float capR = radius * 0.62f;
        auto cap = juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (c);
        g.setGradientFill (juce::ColourGradient (capColour.brighter (0.35f), cap.getX(), cap.getY(),
                                                 capColour.darker (0.25f), cap.getRight(), cap.getBottom(), false));
        g.fillEllipse (cap);

        // white pointer across the skirt
        g.setColour (Porta::ui.text);
        g.drawLine (juce::Line<float> (c.getPointOnCircumference (capR * 0.9f, angle),
                                       c.getPointOnCircumference (radius - 1.0f, angle)), 2.0f);
    }

    //==============================================================================
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos,
                           float, float, juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        if (slider.isBar())
        {
            LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, 0, 0, style, slider);
            return;
        }

        const bool vertical = slider.isVertical();
        const auto area = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);

        // panel scale ticks (faders only; horizontal sliders get their own markers)
        if (vertical)
        {
            g.setColour (Porta::ui.textDim.withAlpha (0.7f));
            for (int i = 0; i <= 10; ++i)
            {
                const float ty = area.getY() + (float) i / 10.0f * area.getHeight();
                g.drawLine (area.getX() + 2.0f, ty, area.getCentreX() - 8.0f, ty, i % 5 == 0 ? 1.2f : 0.7f);
            }
        }

        // slot
        auto slotRect = vertical ? juce::Rectangle<float> (6.0f, area.getHeight()).withCentre (area.getCentre())
                                 : juce::Rectangle<float> (area.getWidth(), 6.0f).withCentre (area.getCentre());
        g.setColour (Porta::ui.slot);
        g.fillRoundedRectangle (slotRect, 2.0f);

        // cream cap with red index line
        auto capRect = vertical
            ? juce::Rectangle<float> (juce::jmin (area.getWidth() - 4.0f, 30.0f), 34.0f).withCentre ({ area.getCentreX(), sliderPos })
            : juce::Rectangle<float> (18.0f, juce::jmin (area.getHeight() - 2.0f, 26.0f)).withCentre ({ sliderPos, area.getCentreY() });

        const auto cream = slider.findColour (juce::Slider::thumbColourId);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (capRect.translated (0.0f, 2.0f), 3.0f);
        g.setGradientFill (juce::ColourGradient (cream.brighter (0.1f), capRect.getX(), capRect.getY(),
                                                 cream.darker (0.15f), capRect.getX(), capRect.getBottom(), false));
        g.fillRoundedRectangle (capRect, 3.0f);
        g.setColour (cream.darker (0.4f));
        g.drawRoundedRectangle (capRect, 3.0f, 0.8f);

        g.setColour (cream.darker (0.25f));
        for (int i = -2; i <= 2; ++i)   // grip ridges
        {
            if (i == 0) continue;
            if (vertical)
            {
                const float ry = capRect.getCentreY() + (float) i * 5.0f;
                g.drawLine (capRect.getX() + 3.0f, ry, capRect.getRight() - 3.0f, ry, 0.8f);
            }
            else
            {
                const float rx = capRect.getCentreX() + (float) i * 3.5f;
                g.drawLine (rx, capRect.getY() + 3.0f, rx, capRect.getBottom() - 3.0f, 0.8f);
            }
        }

        g.setColour (Porta::ui.capLine);
        if (vertical)
            g.fillRect (capRect.withSizeKeepingCentre (capRect.getWidth() - 2.0f, 2.0f));
        else
            g.fillRect (capRect.withSizeKeepingCentre (2.0f, capRect.getHeight() - 2.0f));
    }

    //==============================================================================
    void drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour& background,
                               bool highlighted, bool down) override
    {
        auto r = button.getLocalBounds().toFloat().reduced (1.0f, 1.0f);
        r.removeFromBottom (2.0f);
        const float corner = 3.0f;

        // drop shadow, then the key itself (pressed keys sink by 1.5px)
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.fillRoundedRectangle (r.translated (0.0f, 2.0f), corner);

        auto keyRect = down ? r.translated (0.0f, 1.5f) : r;
        auto base = background;
        if (highlighted && ! down)
            base = base.brighter (0.06f);

        g.setGradientFill (juce::ColourGradient (base.brighter (0.12f), keyRect.getX(), keyRect.getY(),
                                                 base.darker (0.12f), keyRect.getX(), keyRect.getBottom(), false));
        g.fillRoundedRectangle (keyRect, corner);
        g.setColour (base.darker (0.45f));
        g.drawRoundedRectangle (keyRect, corner, 0.8f);

        if (button.getProperties().contains (Porta::ledProperty))
        {
            const auto led = juce::Colour ((juce::uint32) (juce::int64) button.getProperties()[Porta::ledProperty]);
            const float d = juce::jmin (7.0f, keyRect.getHeight() * 0.3f);
            auto dot = juce::Rectangle<float> (d, d).withCentre ({ keyRect.getX() + 4.0f + d * 0.5f, keyRect.getY() + 4.0f + d * 0.5f });

            if (button.getToggleState())
            {
                g.setColour (led.withAlpha (0.35f));
                g.fillEllipse (dot.expanded (2.5f));
                g.setColour (led);
            }
            else
            {
                g.setColour (led.darker (0.8f).withSaturation (0.4f));
            }
            g.fillEllipse (dot);
        }
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool down) override
    {
        auto font = getTextButtonFont (button, button.getHeight()).boldened();
        g.setFont (font);
        g.setColour (button.findColour (button.getToggleState() ? juce::TextButton::textColourOnId
                                                                 : juce::TextButton::textColourOffId)
                         .withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));

        auto r = button.getLocalBounds().reduced (4, 1);
        r.removeFromBottom (2);
        if (down)
            r.translate (0, 1);
        g.drawFittedText (button.getButtonText(), r, juce::Justification::centred, 1);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
    {
        return juce::FontOptions (juce::jmin (14.0f, (float) buttonHeight * 0.5f));
    }
};
