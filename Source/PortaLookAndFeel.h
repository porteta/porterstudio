#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Four panel looks, each modelled on a different cassette multitrack so you can tell them apart:
//   Slate:    a mid-90s 4-track: teal-blue plastic, pink / periwinkle / purple / teal caps, white
//             fader caps with a red line, light-grey keys, orange fluorescent display, bar meters.
//   Walnut:   a late-80s 8-track console: dark chocolate panel, rosewood cheek, red / orange /
//             blue / green / cream caps, cream faders, red master, green display, needle VUs.
//   Charcoal: a mid-80s 6-channel desk: near-black brushed panel, black skirts with red / orange /
//             blue / green caps, black fader caps, black keys, red LED counter, warm-lit needle VUs.
//   Stone:    an early-90s 4-track: warm grey matte plastic with black print, all-grey knobs,
//             dark grey fader caps, grey keys, blue-green fluorescent display, bar meters.
// Everything themeable reads Porta::ui at paint time; MainComponent swaps it and restyles.
namespace Porta
{
    enum class Finish { plastic, matte, console, brushed };   // the panel surface MainComponent draws

    struct Palette
    {
        juce::Colour body, bodyDark, bodyLight, text, textDim;
        juce::Colour knobGain, knobEq, knobComp, knobPan, knobClick, accent;   // accent: KEEP knob, loop handles, markers
        juce::Colour keyOn;                      // latched keys (STEREO)
        juce::Colour skirt, skirtRib, pointer;   // knob bodies and their index line
        juce::Colour capCream, capLine, capMaster;   // fader caps (capCream: the channel caps)
        juce::Colour key, keyText, slot;
        juce::Colour displayBg, display, displayDim;   // counter, tempo, loop window
        juce::Colour labelPaper, labelInk, playhead;   // cassette labels in the rack; the TAPE bar's head
        juce::Colour vuFace, vuFaceEdge;               // needle meter faces, lit from behind
        bool needles = false;                          // needle VUs rather than bar meters
        Finish finish = Finish::plastic;
    };

    inline const Palette slate {
        .body = juce::Colour (0xff4b6a7au), .bodyDark = juce::Colour (0xff38515eu), .bodyLight = juce::Colour (0xff62808fu),
        .text = juce::Colour (0xffeef3f5u), .textDim = juce::Colour (0xffbccbd3u),
        .knobGain = juce::Colour (0xffe2546au), .knobEq = juce::Colour (0xff7d9bd8u), .knobComp = juce::Colour (0xff9282cfu),
        .knobPan = juce::Colour (0xff93a3adu), .knobClick = juce::Colour (0xff3fb7b0u), .accent = juce::Colour (0xfff2a04au),
        .keyOn = juce::Colour (0xff7d9bd8u),
        .skirt = juce::Colour (0xff34474fu), .skirtRib = juce::Colour (0xff243238u), .pointer = juce::Colour (0xfff2f5f6u),
        .capCream = juce::Colour (0xffeceae6u), .capLine = juce::Colour (0xffd23f30u), .capMaster = juce::Colour (0xffeceae6u),
        .key = juce::Colour (0xffd9dddeu), .keyText = juce::Colour (0xff27333au), .slot = juce::Colour (0xff141b1fu),
        .displayBg = juce::Colour (0xff160b04u), .display = juce::Colour (0xffff9a30u), .displayDim = juce::Colour (0xff3d2008u),
        .labelPaper = juce::Colour (0xffeeebe4u), .labelInk = juce::Colour (0xff23303au), .playhead = juce::Colour (0xfff4ead8u),
        .vuFace = juce::Colour (0xfff6ead0u), .vuFaceEdge = juce::Colour (0xffd9c89cu),
        .needles = false, .finish = Finish::plastic };

    inline const Palette walnut {
        .body = juce::Colour (0xff3b312cu), .bodyDark = juce::Colour (0xff281f1bu), .bodyLight = juce::Colour (0xff554842u),
        .text = juce::Colour (0xfff1ebdfu), .textDim = juce::Colour (0xffc4b9a8u),
        .knobGain = juce::Colour (0xffd8452du), .knobEq = juce::Colour (0xffea8b2au), .knobComp = juce::Colour (0xff3d8fd6u),
        .knobPan = juce::Colour (0xffe6dfccu), .knobClick = juce::Colour (0xff3ba656u), .accent = juce::Colour (0xffee8c2cu),
        .keyOn = juce::Colour (0xffd9a443u),
        .skirt = juce::Colour (0xff1f1916u), .skirtRib = juce::Colour (0xff0e0b0au), .pointer = juce::Colour (0xfff1ebdfu),
        .capCream = juce::Colour (0xffe2d6b4u), .capLine = juce::Colour (0xff3a322bu), .capMaster = juce::Colour (0xffd3302au),
        .key = juce::Colour (0xffe3dac2u), .keyText = juce::Colour (0xff2b2622u), .slot = juce::Colour (0xff100c0au),
        .displayBg = juce::Colour (0xff03130au), .display = juce::Colour (0xff3cf57cu), .displayDim = juce::Colour (0xff0a3218u),
        .labelPaper = juce::Colour (0xffe9e1cbu), .labelInk = juce::Colour (0xff2b2622u), .playhead = juce::Colour (0xffe9e1cbu),
        .vuFace = juce::Colour (0xfff4f1e8u), .vuFaceEdge = juce::Colour (0xffd5d0c2u),
        .needles = true, .finish = Finish::console };

    inline const Palette charcoal {
        .body = juce::Colour (0xff242527u), .bodyDark = juce::Colour (0xff141516u), .bodyLight = juce::Colour (0xff3c3d41u),
        .text = juce::Colour (0xffefefebu), .textDim = juce::Colour (0xffa9a9a4u),
        .knobGain = juce::Colour (0xffd93b2bu), .knobEq = juce::Colour (0xffec8a2bu), .knobComp = juce::Colour (0xff3a66c9u),
        .knobPan = juce::Colour (0xffdcd5c2u), .knobClick = juce::Colour (0xff3a9f4du), .accent = juce::Colour (0xffe8603au),
        .keyOn = juce::Colour (0xffe8603au),
        .skirt = juce::Colour (0xff111112u), .skirtRib = juce::Colour (0xff000000u), .pointer = juce::Colour (0xfff4f4f0u),
        .capCream = juce::Colour (0xff2c2c2fu), .capLine = juce::Colour (0xfff2f2eeu), .capMaster = juce::Colour (0xff9c3128u),
        .key = juce::Colour (0xff313134u), .keyText = juce::Colour (0xfff0f0ecu), .slot = juce::Colour (0xff050505u),
        .displayBg = juce::Colour (0xff140303u), .display = juce::Colour (0xffff3326u), .displayDim = juce::Colour (0xff3a0b08u),
        .labelPaper = juce::Colour (0xffeeebe2u), .labelInk = juce::Colour (0xff1d1d1fu), .playhead = juce::Colour (0xfff0efe9u),
        .vuFace = juce::Colour (0xfff5dfa2u), .vuFaceEdge = juce::Colour (0xffd7ad5eu),
        .needles = true, .finish = Finish::brushed };

    inline const Palette stone {
        .body = juce::Colour (0xff9d9993u), .bodyDark = juce::Colour (0xff86827cu), .bodyLight = juce::Colour (0xffb5b1abu),
        .text = juce::Colour (0xff22211fu), .textDim = juce::Colour (0xff45423eu),
        .knobGain = juce::Colour (0xff5a5753u), .knobEq = juce::Colour (0xff5a5753u), .knobComp = juce::Colour (0xff5a5753u),
        .knobPan = juce::Colour (0xff5a5753u), .knobClick = juce::Colour (0xff5a5753u), .accent = juce::Colour (0xffe2652bu),
        .keyOn = juce::Colour (0xffe2652bu),
        .skirt = juce::Colour (0xff7b7772u), .skirtRib = juce::Colour (0xff64605bu), .pointer = juce::Colour (0xfff2f0ecu),
        .capCream = juce::Colour (0xff4b4845u), .capLine = juce::Colour (0xffeeece8u), .capMaster = juce::Colour (0xff4b4845u),
        .key = juce::Colour (0xffbdb9b3u), .keyText = juce::Colour (0xff22211fu), .slot = juce::Colour (0xff2a2826u),
        .displayBg = juce::Colour (0xff031210u), .display = juce::Colour (0xff4ff2d0u), .displayDim = juce::Colour (0xff0b3029u),
        .labelPaper = juce::Colour (0xfff0eee8u), .labelInk = juce::Colour (0xff22211fu), .playhead = juce::Colour (0xfff0eee8u),
        .vuFace = juce::Colour (0xfff6ead0u), .vuFaceEdge = juce::Colour (0xffd9c89cu),
        .needles = false, .finish = Finish::matte };

    // ids are saved in the settings ("look"): keep them stable
    enum class Look { slate, walnut, charcoal, stone };
    inline Palette ui = slate;
    inline Look look = Look::slate;
    inline const Palette& paletteFor (Look l)
    {
        switch (l)
        {
            case Look::walnut:   return walnut;
            case Look::charcoal: return charcoal;
            case Look::stone:    return stone;
            case Look::slate:    break;
        }
        return slate;
    }
    inline void setLook (Look l) { look = l; ui = paletteFor (l); }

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

        // index line across the skirt
        g.setColour (Porta::ui.pointer);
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

        // fader cap with its index line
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
