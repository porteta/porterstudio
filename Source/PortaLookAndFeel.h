#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Colours sampled from a photo of a 424 MKIII: slate-blue body, colour-coded knob caps,
// cream fader caps with a red index line, warm light-grey keys, red-on-black display.
namespace Porta
{
    const juce::Colour body      { 0xff5b6874 };
    const juce::Colour bodyDark  { 0xff444f59 };
    const juce::Colour bodyLight { 0xff6e7b87 };
    const juce::Colour text      { 0xffeef1f3 };
    const juce::Colour textDim   { 0xffc0c8cf };

    const juce::Colour knobRed    { 0xffdc5d5b };   // trim / channel gain
    const juce::Colour knobBlue   { 0xff8ba7cd };   // EQ high/low
    const juce::Colour knobPurple { 0xffa770c1 };   // EQ mid
    const juce::Colour knobTeal   { 0xff75afcb };   // effect send
    const juce::Colour knobGreen  { 0xff79c4b1 };   // effect send 2
    const juce::Colour knobGrey   { 0xff8a8e90 };   // pan
    const juce::Colour knobOrange { 0xfff49e58 };   // master / monitor

    const juce::Colour capCream { 0xffe7e0d9 };
    const juce::Colour capLine  { 0xffd8402e };
    const juce::Colour key      { 0xffd7cdc2 };
    const juce::Colour keyText  { 0xff2b2f33 };
    const juce::Colour slot     { 0xff171717 };

    const juce::Colour vfdBg  { 0xff160505 };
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
    PortaLookAndFeel()
        : LookAndFeel_V4 ({ Porta::body,      // windowBackground
                            Porta::bodyDark,  // widgetBackground
                            Porta::bodyDark,  // menuBackground
                            Porta::bodyLight, // outline
                            Porta::text,      // defaultText
                            Porta::bodyLight, // defaultFill
                            Porta::keyText,   // highlightedText
                            Porta::knobBlue,  // highlightedFill
                            Porta::text })    // menuText
    {
        setColour (juce::TextButton::buttonColourId, Porta::key);
        setColour (juce::TextButton::buttonOnColourId, Porta::key);
        setColour (juce::TextButton::textColourOffId, Porta::keyText);
        setColour (juce::TextButton::textColourOnId, Porta::keyText);

        setColour (juce::ComboBox::backgroundColourId, Porta::bodyDark);
        setColour (juce::ComboBox::outlineColourId, Porta::bodyLight);
        setColour (juce::ComboBox::textColourId, Porta::text);
        setColour (juce::ComboBox::arrowColourId, Porta::textDim);

        setColour (juce::Slider::textBoxBackgroundColourId, Porta::bodyDark);
        setColour (juce::Slider::textBoxOutlineColourId, Porta::bodyLight);
        setColour (juce::Slider::textBoxTextColourId, Porta::text);
        setColour (juce::Slider::rotarySliderFillColourId, Porta::knobGrey);

        setColour (juce::Label::textColourId, Porta::text);
        setColour (juce::ToggleButton::textColourId, Porta::text);
        setColour (juce::ToggleButton::tickColourId, Porta::text);
        setColour (juce::ToggleButton::tickDisabledColourId, Porta::textDim);

        setColour (juce::TooltipWindow::backgroundColourId, Porta::key);
        setColour (juce::TooltipWindow::textColourId, Porta::keyText);
        setColour (juce::TooltipWindow::outlineColourId, Porta::bodyDark);

        setColour (juce::AlertWindow::backgroundColourId, Porta::body);
        setColour (juce::AlertWindow::textColourId, Porta::text);
        setColour (juce::AlertWindow::outlineColourId, Porta::bodyDark);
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
        g.setColour (Porta::textDim.withAlpha (0.8f));
        for (int i = 0; i <= 10; ++i)
        {
            const float a = startAngle + (float) i / 10.0f * (endAngle - startAngle);
            const auto p = c.getPointOnCircumference (radius + 4.0f, a);
            g.fillEllipse (p.x - 1.0f, p.y - 1.0f, 2.0f, 2.0f);
        }

        // ribbed dark skirt
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (c.translated (0.0f, 1.5f)));
        g.setColour (juce::Colour (0xff353b41));
        g.fillEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (c));
        g.setColour (juce::Colour (0xff262a2e));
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
        g.setColour (Porta::text);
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
            g.setColour (Porta::textDim.withAlpha (0.7f));
            for (int i = 0; i <= 10; ++i)
            {
                const float ty = area.getY() + (float) i / 10.0f * area.getHeight();
                g.drawLine (area.getX() + 2.0f, ty, area.getCentreX() - 8.0f, ty, i % 5 == 0 ? 1.2f : 0.7f);
            }
        }

        // slot
        auto slotRect = vertical ? juce::Rectangle<float> (6.0f, area.getHeight()).withCentre (area.getCentre())
                                 : juce::Rectangle<float> (area.getWidth(), 6.0f).withCentre (area.getCentre());
        g.setColour (Porta::slot);
        g.fillRoundedRectangle (slotRect, 2.0f);

        // cream cap with red index line
        auto capRect = vertical
            ? juce::Rectangle<float> (juce::jmin (area.getWidth() - 4.0f, 30.0f), 34.0f).withCentre ({ area.getCentreX(), sliderPos })
            : juce::Rectangle<float> (18.0f, juce::jmin (area.getHeight() - 2.0f, 26.0f)).withCentre ({ sliderPos, area.getCentreY() });

        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (capRect.translated (0.0f, 2.0f), 3.0f);
        g.setGradientFill (juce::ColourGradient (Porta::capCream.brighter (0.1f), capRect.getX(), capRect.getY(),
                                                 Porta::capCream.darker (0.15f), capRect.getX(), capRect.getBottom(), false));
        g.fillRoundedRectangle (capRect, 3.0f);
        g.setColour (Porta::capCream.darker (0.4f));
        g.drawRoundedRectangle (capRect, 3.0f, 0.8f);

        g.setColour (Porta::capCream.darker (0.25f));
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

        g.setColour (Porta::capLine);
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
