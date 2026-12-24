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
//   Original: the first portable 4-track (1979): brushed aluminium, walnut cheek, black knobs,
//             silver faders, a white-on-black counter, warm needle VUs.
//   Graphite: a late-80s budget 4-track: dark grey, red and blue caps, grey faders with a blue
//             line, a blue-green fluorescent display.
//   Ember:    an early-80s compact multitracker: satin black, orange print and legends, square
//             black keys, white fader caps, a red LED counter.
//   Desk:     a 70s British console: blue-grey enamel, red / blue / yellow / grey caps, square
//             keys, amber lamps, amber-lit VUs.
//   Studio:   an 80s large-format console: light warm grey, caps coloured by function, white
//             fader caps, a green LED display.
//   Reel:     a 70s silver tape deck: cool brushed silver, silver knobs, piano keys, blue-lit
//             VUs and display.
//   Parlour:  80s cream studio gear: off-white enamel, brown print, orange accents, wood trim.
//   Gunmetal: a 90s digital multitrack: dark gunmetal, grey rubber keys, an amber LCD with dark
//             digits.
// Everything themeable reads Porta::ui at paint time; MainComponent swaps it and restyles.
namespace Porta
{
    enum class Finish { plastic, matte, brushed, aluminium, enamel };   // the panel surface MainComponent draws   // the panel surface MainComponent draws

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
        bool woodCheek = false;                        // a wooden end cheek down the right-hand side
        juce::Colour wood { 0xff4a1d16 };              // rosewood unless said otherwise
        float keyCorner = 3.0f;                        // key shape: 0-1 square, 7 soft rubber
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
        .needles = true, .finish = Finish::plastic, .woodCheek = true };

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
        .needles = true, .finish = Finish::brushed, .keyCorner = 2.5f };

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

    inline const Palette original {
        .body = juce::Colour (0xffb8b9b6u), .bodyDark = juce::Colour (0xff8f908cu), .bodyLight = juce::Colour (0xffd5d6d3u),
        .text = juce::Colour (0xff161616u), .textDim = juce::Colour (0xff3b3b39u), .knobGain = juce::Colour (0xff1d1d1du),
        .knobEq = juce::Colour (0xff1d1d1du), .knobComp = juce::Colour (0xff1d1d1du), .knobPan = juce::Colour (0xff1d1d1du),
        .knobClick = juce::Colour (0xff1d1d1du), .accent = juce::Colour (0xffc8402au), .keyOn = juce::Colour (0xffc8402au),
        .skirt = juce::Colour (0xff121212u), .skirtRib = juce::Colour (0xff000000u), .pointer = juce::Colour (0xfff4f4f2u),
        .capCream = juce::Colour (0xffd2d3d0u), .capLine = juce::Colour (0xff111111u), .capMaster = juce::Colour (0xffd2d3d0u),
        .key = juce::Colour (0xffd0d1ceu), .keyText = juce::Colour (0xff151515u), .slot = juce::Colour (0xff1a1a1au),
        .displayBg = juce::Colour (0xff0c0c0cu), .display = juce::Colour (0xfff1efe6u), .displayDim = juce::Colour (0xff2a2a28u),
        .labelPaper = juce::Colour (0xfff0ede5u), .labelInk = juce::Colour (0xff1d1d1du), .playhead = juce::Colour (0xfff1efe6u),
        .vuFace = juce::Colour (0xfff3e8ccu), .vuFaceEdge = juce::Colour (0xffd4bf8cu),
        .needles = true, .finish = Finish::aluminium, .woodCheek = true, .wood = juce::Colour (0xff5e3a22u), .keyCorner = 1.5f };

    inline const Palette graphite {
        .body = juce::Colour (0xff3c3f44u), .bodyDark = juce::Colour (0xff2a2c30u), .bodyLight = juce::Colour (0xff54585eu),
        .text = juce::Colour (0xffe9ecefu), .textDim = juce::Colour (0xffa9b0b7u), .knobGain = juce::Colour (0xffd6443au),
        .knobEq = juce::Colour (0xff3c7cd0u), .knobComp = juce::Colour (0xff8b9199u), .knobPan = juce::Colour (0xff8b9199u),
        .knobClick = juce::Colour (0xff3c7cd0u), .accent = juce::Colour (0xff3c7cd0u), .keyOn = juce::Colour (0xff3c7cd0u),
        .skirt = juce::Colour (0xff1c1d20u), .skirtRib = juce::Colour (0xff0c0d0eu), .pointer = juce::Colour (0xfff0f2f4u),
        .capCream = juce::Colour (0xff9ba1a7u), .capLine = juce::Colour (0xff2f6fc8u), .capMaster = juce::Colour (0xffd6443au),
        .key = juce::Colour (0xff4b4f55u), .keyText = juce::Colour (0xffeef1f3u), .slot = juce::Colour (0xff0e0f10u),
        .displayBg = juce::Colour (0xff03120cu), .display = juce::Colour (0xff66f0b4u), .displayDim = juce::Colour (0xff0b3022u),
        .labelPaper = juce::Colour (0xfff0ede5u), .labelInk = juce::Colour (0xff1d1d1du), .playhead = juce::Colour (0xffeef1f3u),
        .vuFace = juce::Colour (0xfff6ead0u), .vuFaceEdge = juce::Colour (0xffd9c89cu),
        .needles = false, .finish = Finish::plastic, .keyCorner = 4.0f };

    inline const Palette ember {
        .body = juce::Colour (0xff1d1d1eu), .bodyDark = juce::Colour (0xff121213u), .bodyLight = juce::Colour (0xff303032u),
        .text = juce::Colour (0xffff9238u), .textDim = juce::Colour (0xffd9772bu), .knobGain = juce::Colour (0xfff07a22u),
        .knobEq = juce::Colour (0xffd9d4c7u), .knobComp = juce::Colour (0xffd9d4c7u), .knobPan = juce::Colour (0xffd9d4c7u),
        .knobClick = juce::Colour (0xfff07a22u), .accent = juce::Colour (0xffff7a1fu), .keyOn = juce::Colour (0xffff7a1fu),
        .skirt = juce::Colour (0xff0d0d0du), .skirtRib = juce::Colour (0xff000000u), .pointer = juce::Colour (0xffff9238u),
        .capCream = juce::Colour (0xffe8e4d9u), .capLine = juce::Colour (0xffff6a1au), .capMaster = juce::Colour (0xffff6a1au),
        .key = juce::Colour (0xff27272au), .keyText = juce::Colour (0xffff9a40u), .slot = juce::Colour (0xff000000u),
        .displayBg = juce::Colour (0xff120202u), .display = juce::Colour (0xffff2b1fu), .displayDim = juce::Colour (0xff380806u),
        .labelPaper = juce::Colour (0xfff0ede5u), .labelInk = juce::Colour (0xff1d1d1du), .playhead = juce::Colour (0xfff0ede5u),
        .vuFace = juce::Colour (0xfff6ead0u), .vuFaceEdge = juce::Colour (0xffd9c89cu),
        .needles = false, .finish = Finish::matte, .keyCorner = 1.0f };

    inline const Palette desk {
        .body = juce::Colour (0xff5d7282u), .bodyDark = juce::Colour (0xff4a5c6au), .bodyLight = juce::Colour (0xff7a8d9bu),
        .text = juce::Colour (0xfff4f2ebu), .textDim = juce::Colour (0xffd0d7ddu), .knobGain = juce::Colour (0xffc8372du),
        .knobEq = juce::Colour (0xff2f5fa8u), .knobComp = juce::Colour (0xffe2b934u), .knobPan = juce::Colour (0xff8c949au),
        .knobClick = juce::Colour (0xffe2b934u), .accent = juce::Colour (0xfff0a830u), .keyOn = juce::Colour (0xfff0a830u),
        .skirt = juce::Colour (0xff2a2f33u), .skirtRib = juce::Colour (0xff15181au), .pointer = juce::Colour (0xffffffffu),
        .capCream = juce::Colour (0xffb9bcbeu), .capLine = juce::Colour (0xff1a1a1au), .capMaster = juce::Colour (0xffc8372du),
        .key = juce::Colour (0xffd6d3cau), .keyText = juce::Colour (0xff1d1d1du), .slot = juce::Colour (0xff15181au),
        .displayBg = juce::Colour (0xff1a0e02u), .display = juce::Colour (0xffffb43au), .displayDim = juce::Colour (0xff3d2606u),
        .labelPaper = juce::Colour (0xfff0ede5u), .labelInk = juce::Colour (0xff1d1d1du), .playhead = juce::Colour (0xfff4f2ebu),
        .vuFace = juce::Colour (0xfff2e1b2u), .vuFaceEdge = juce::Colour (0xffcfa95eu),
        .needles = true, .finish = Finish::enamel, .keyCorner = 1.0f };

    inline const Palette studio {
        .body = juce::Colour (0xffcdc9c0u), .bodyDark = juce::Colour (0xffb3aea4u), .bodyLight = juce::Colour (0xffe1ded7u),
        .text = juce::Colour (0xff1f1f1fu), .textDim = juce::Colour (0xff4a4742u), .knobGain = juce::Colour (0xffc43a31u),
        .knobEq = juce::Colour (0xff2f8a4au), .knobComp = juce::Colour (0xff2f5ea8u), .knobPan = juce::Colour (0xff6b4a32u),
        .knobClick = juce::Colour (0xffd7a92eu), .accent = juce::Colour (0xffc43a31u), .keyOn = juce::Colour (0xff2f8a4au),
        .skirt = juce::Colour (0xff3a3a3au), .skirtRib = juce::Colour (0xff262626u), .pointer = juce::Colour (0xffffffffu),
        .capCream = juce::Colour (0xfff3f1ebu), .capLine = juce::Colour (0xff1a1a1au), .capMaster = juce::Colour (0xffc43a31u),
        .key = juce::Colour (0xffe9e6dfu), .keyText = juce::Colour (0xff1d1d1du), .slot = juce::Colour (0xff2a2a2au),
        .displayBg = juce::Colour (0xff041206u), .display = juce::Colour (0xff4dff73u), .displayDim = juce::Colour (0xff0c3416u),
        .labelPaper = juce::Colour (0xfff0ede5u), .labelInk = juce::Colour (0xff1d1d1du), .playhead = juce::Colour (0xfff0ede5u),
        .vuFace = juce::Colour (0xfff6ead0u), .vuFaceEdge = juce::Colour (0xffd9c89cu),
        .needles = false, .finish = Finish::plastic, .keyCorner = 2.0f };

    inline const Palette reel {
        .body = juce::Colour (0xffc3c6c9u), .bodyDark = juce::Colour (0xff9b9ea2u), .bodyLight = juce::Colour (0xffe0e2e5u),
        .text = juce::Colour (0xff121314u), .textDim = juce::Colour (0xff3a3c3fu), .knobGain = juce::Colour (0xffdadcdeu),
        .knobEq = juce::Colour (0xffdadcdeu), .knobComp = juce::Colour (0xffdadcdeu), .knobPan = juce::Colour (0xffdadcdeu),
        .knobClick = juce::Colour (0xffdadcdeu), .accent = juce::Colour (0xff2a6fd0u), .keyOn = juce::Colour (0xff2a6fd0u),
        .skirt = juce::Colour (0xff161718u), .skirtRib = juce::Colour (0xff000000u), .pointer = juce::Colour (0xff111111u),
        .capCream = juce::Colour (0xff2b2c2eu), .capLine = juce::Colour (0xfff2f2f2u), .capMaster = juce::Colour (0xff2b2c2eu),
        .key = juce::Colour (0xffe7e9ebu), .keyText = juce::Colour (0xff111111u), .slot = juce::Colour (0xff121314u),
        .displayBg = juce::Colour (0xff020a14u), .display = juce::Colour (0xff9fd4ffu), .displayDim = juce::Colour (0xff0f2a40u),
        .labelPaper = juce::Colour (0xfff0ede5u), .labelInk = juce::Colour (0xff1d1d1du), .playhead = juce::Colour (0xfff0f4f8u),
        .vuFace = juce::Colour (0xffe6eff9u), .vuFaceEdge = juce::Colour (0xffa9c3e2u),
        .needles = true, .finish = Finish::aluminium, .keyCorner = 0.5f };

    inline const Palette parlour {
        .body = juce::Colour (0xffe2d8c5u), .bodyDark = juce::Colour (0xffcabea8u), .bodyLight = juce::Colour (0xffefe8dbu),
        .text = juce::Colour (0xff4a3220u), .textDim = juce::Colour (0xff6e5540u), .knobGain = juce::Colour (0xffe07a2au),
        .knobEq = juce::Colour (0xff6b4a32u), .knobComp = juce::Colour (0xff6b4a32u), .knobPan = juce::Colour (0xfff2ead8u),
        .knobClick = juce::Colour (0xffe07a2au), .accent = juce::Colour (0xffe07a2au), .keyOn = juce::Colour (0xffe07a2au),
        .skirt = juce::Colour (0xff5a4030u), .skirtRib = juce::Colour (0xff3e2a1fu), .pointer = juce::Colour (0xfffdf8eeu),
        .capCream = juce::Colour (0xff6b4a32u), .capLine = juce::Colour (0xfff2e6cfu), .capMaster = juce::Colour (0xffe07a2au),
        .key = juce::Colour (0xfff3ecdfu), .keyText = juce::Colour (0xff4a3220u), .slot = juce::Colour (0xff3e2a1fu),
        .displayBg = juce::Colour (0xff160502u), .display = juce::Colour (0xffff5a2au), .displayDim = juce::Colour (0xff3a1306u),
        .labelPaper = juce::Colour (0xfff0ede5u), .labelInk = juce::Colour (0xff1d1d1du), .playhead = juce::Colour (0xfff3ecdfu),
        .vuFace = juce::Colour (0xfff6ead0u), .vuFaceEdge = juce::Colour (0xffd9c89cu),
        .needles = true, .finish = Finish::enamel, .woodCheek = true, .wood = juce::Colour (0xff8a5630u), .keyCorner = 3.0f };

    inline const Palette gunmetal {
        .body = juce::Colour (0xff3a3f45u), .bodyDark = juce::Colour (0xff2a2e33u), .bodyLight = juce::Colour (0xff525860u),
        .text = juce::Colour (0xffe6e9ecu), .textDim = juce::Colour (0xffa5adb5u), .knobGain = juce::Colour (0xff5a6068u),
        .knobEq = juce::Colour (0xff5a6068u), .knobComp = juce::Colour (0xff5a6068u), .knobPan = juce::Colour (0xff5a6068u),
        .knobClick = juce::Colour (0xff5a6068u), .accent = juce::Colour (0xffffb02eu), .keyOn = juce::Colour (0xffffb02eu),
        .skirt = juce::Colour (0xff24282cu), .skirtRib = juce::Colour (0xff15181bu), .pointer = juce::Colour (0xffffb02eu),
        .capCream = juce::Colour (0xff6a7078u), .capLine = juce::Colour (0xffffb02eu), .capMaster = juce::Colour (0xff6a7078u),
        .key = juce::Colour (0xff7e848bu), .keyText = juce::Colour (0xff15181bu), .slot = juce::Colour (0xff111315u),
        .displayBg = juce::Colour (0xfff0a634u), .display = juce::Colour (0xff1d1406u), .displayDim = juce::Colour (0xffc98a28u),
        .labelPaper = juce::Colour (0xfff0ede5u), .labelInk = juce::Colour (0xff1d1d1du), .playhead = juce::Colour (0xff1d1406u),
        .vuFace = juce::Colour (0xfff6ead0u), .vuFaceEdge = juce::Colour (0xffd9c89cu),
        .needles = false, .finish = Finish::brushed, .keyCorner = 7.0f };

    // ids are saved in the settings ("look"): keep them stable
    enum class Look { slate, walnut, charcoal, stone, original, graphite, ember, desk, studio, reel, parlour, gunmetal };
    inline Palette ui = slate;
    inline Look look = Look::slate;
    inline const Palette& paletteFor (Look l)
    {
        switch (l)
        {
            case Look::walnut:   return walnut;
            case Look::charcoal: return charcoal;
            case Look::stone:    return stone;
            case Look::original: return original;
            case Look::graphite: return graphite;
            case Look::ember:    return ember;
            case Look::desk:     return desk;
            case Look::studio:   return studio;
            case Look::reel:     return reel;
            case Look::parlour:  return parlour;
            case Look::gunmetal: return gunmetal;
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

    // Type. Panel legends (section names, knob and row captions) are small bold capitals with a
    // little tracking, like silk-screened print; everything reads from these few sizes.
    inline juce::Font legend (float size = 11.5f)
    {
        return juce::FontOptions (size, juce::Font::bold).withKerningFactor (0.07f);
    }
    inline constexpr float sectionSize = 11.5f;   // TAPES, TRANSPORT, LOOP
    inline constexpr float rowSize     = 12.0f;   // PITCH, TAPE
    inline constexpr float captionSize = 10.0f;   // under knobs
    inline constexpr float menuSize    = 13.0f;   // drop-down menus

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
        const float corner = Porta::ui.keyCorner;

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
        // key captions in capitals get the same tracking as the panel print
        auto font = getTextButtonFont (button, button.getHeight()).boldened();
        const auto text = button.getButtonText();
        if (text == text.toUpperCase())
            font = font.withExtraKerningFactor (0.05f);
        g.setFont (font);
        g.setColour (button.findColour (button.getToggleState() ? juce::TextButton::textColourOnId
                                                                 : juce::TextButton::textColourOffId)
                         .withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));

        auto r = button.getLocalBounds().reduced (4, 1);
        r.removeFromBottom (2);
        if (down)
            r.translate (0, 1);
        g.drawFittedText (text, r, juce::Justification::centred, 1, 0.9f);
    }

    // one size for every full-height key, stepping down only for the small ones in the strips
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
    {
        return juce::FontOptions (buttonHeight >= 28 ? 13.0f : buttonHeight >= 22 ? 11.5f : 10.5f);
    }

    //==============================================================================
    // Drop-down menus: smaller text than the default and a narrow arrow, so names have room
    juce::Font getComboBoxFont (juce::ComboBox&) override   { return juce::FontOptions (Porta::menuSize); }
    juce::Font getPopupMenuFont() override                   { return juce::FontOptions (14.0f); }

    void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override
    {
        const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (box.findColour (juce::ComboBox::outlineColourId));
        g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);

        const auto arrow = juce::Rectangle<float> ((float) width - 18.0f, 0.0f, 10.0f, (float) height).withSizeKeepingCentre (8.0f, 4.5f);
        juce::Path p;
        p.startNewSubPath (arrow.getX(), arrow.getY());
        p.lineTo (arrow.getCentreX(), arrow.getBottom());
        p.lineTo (arrow.getRight(), arrow.getY());
        g.setColour (box.findColour (juce::ComboBox::arrowColourId).withAlpha (box.isEnabled() ? 0.9f : 0.3f));
        g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (2, 1, box.getWidth() - 22, box.getHeight() - 2);
        label.setBorderSize ({ 0, 6, 0, 2 });
        label.setFont (getComboBoxFont (box));
        label.setMinimumHorizontalScale (0.85f);
    }
};
