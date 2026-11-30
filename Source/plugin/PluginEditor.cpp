#include "PluginEditor.h"

using namespace juce;

namespace
{
constexpr float kStart = MathConstants<float>::pi * -0.78f, kEnd = MathConstants<float>::pi * 0.78f;

Font titleFont (float size) { return Font (FontOptions (size, Font::bold)).withExtraKerningFactor (0.16f); }
Font bodyFont (float size, bool bold = false) { return Font (FontOptions (size, bold ? Font::bold : Font::plain)); }
bool lightPanel (const Theme& t) { return t.panel.getPerceivedBrightness() > 0.6f && t.panel.getFloatAlpha() > 0.8f; }

const char* const kPadLabels[8] = { "REVERSE", "HALF", "DOUBLE", "STRETCH", "ROLL", "ROLL", "ROLL", "ROLL" };
const char* const kPadSubs[8] = { "backwards", "half speed", "double speed", "time-stretch glitch", "1/4", "1/8", "1/16", "1/32" };
const char* const kRollNames[4] = { "1/4", "1/8", "1/16", "1/32" };
}

// ============================================================================ pad
void Pad::mouseDown (const MouseEvent&)
{
    if (latch)
    {
        held = ! held;
        if (onChange) onChange (held);
    }
    else
    {
        held = true;
        if (onChange) onChange (true);
    }
    repaint();
}

void Pad::mouseUp (const MouseEvent&)
{
    if (! latch) release();
}

void Pad::paint (Graphics& g)
{
    if (t == nullptr) return;
    auto r = getLocalBounds().toFloat().reduced (3.0f);
    const bool on = lit || held;
    const float corner = jmin (t->corner, 16.0f);
    const auto acc = isRoll ? t->accent2 : t->accent;
    Colour textCol = t->text;

    switch (t->padStyle)
    {
        case 1:   // rubber MPC pad, backlit
        {
            g.setColour (Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (r.translated (0, 2), corner);
            g.setGradientFill (ColourGradient (Colour (0xff3b3833), r.getX(), r.getY(), Colour (0xff22201c), r.getX(), r.getBottom(), false));
            g.fillRoundedRectangle (r, corner);
            if (on)
            {
                g.setGradientFill (ColourGradient (acc.withAlpha (0.85f), r.getCentreX(), r.getCentreY(), acc.withAlpha (0.15f), r.getX(), r.getY(), true));
                g.fillRoundedRectangle (r.reduced (2), corner);
                textCol = Colour (0xff101010);
            }
            g.setColour (Colours::white.withAlpha (0.08f)); g.drawRoundedRectangle (r.reduced (1), corner, 1.0f);
            break;
        }
        case 2:   // neon outline
        {
            if (on) { g.setColour (acc.withAlpha (0.25f)); g.fillRoundedRectangle (r, corner); }
            for (int i = 3; i >= 1; --i) { g.setColour (acc.withAlpha (on ? 0.16f : 0.05f)); g.drawRoundedRectangle (r, corner, 1.5f + i * 3.0f); }
            g.setColour (on ? acc : acc.withAlpha (0.55f)); g.drawRoundedRectangle (r, corner, 2.0f);
            break;
        }
        case 3:   // flat stencil
        {
            g.setColour (on ? acc : Colours::black.withAlpha (0.22f)); g.fillRoundedRectangle (r, corner);
            g.setColour (t->text.withAlpha (0.6f));
            g.drawRoundedRectangle (r.reduced (4), corner, 1.0f);
            if (on) textCol = Colour (0xff141414);
            break;
        }
        default:  // enamel push button
        {
            g.setColour (Colours::black.withAlpha (0.18f)); g.fillRoundedRectangle (r.translated (0, on ? 1.0f : 3.0f), corner);
            auto face = on ? r.translated (0, 1.5f) : r;
            g.setGradientFill (ColourGradient (on ? acc.brighter (0.3f) : Colour (0xfffffdf6), face.getX(), face.getY(),
                                               on ? acc.darker (0.15f) : Colour (0xffe4ddca), face.getX(), face.getBottom(), false));
            g.fillRoundedRectangle (face, corner);
            g.setColour (t->panelEdge); g.drawRoundedRectangle (face, corner, 1.0f);
            g.setColour (acc); g.fillRoundedRectangle (face.withHeight (6.0f).reduced (14.0f, 0).translated (0, 8), 3.0f);
            if (on) textCol = Colours::white;
            r = face;
            break;
        }
    }

    if (waiting && (Time::getMillisecondCounter() / 120) % 2 == 0)
    {
        g.setColour (t->accent2);
        g.drawRoundedRectangle (r.reduced (1.5f), corner, 3.0f);
    }

    g.setColour (textCol);
    g.setFont (titleFont (isRoll ? 15.0f : (label.length() > 6 ? 15.0f : 17.0f)).withExtraKerningFactor (label.length() > 6 ? 0.06f : 0.16f));
    auto text = r.reduced (6);
    if (isRoll)
    {
        g.drawText (label, text.removeFromTop (text.getHeight() * 0.45f), Justification::centredBottom);
        g.setFont (titleFont (26.0f));
        g.drawText (sub, text, Justification::centredTop);
    }
    else
    {
        g.drawText (label, text.removeFromTop (text.getHeight() * 0.58f), Justification::centredBottom);
        g.setColour (textCol.withAlpha (0.7f));
        g.setFont (bodyFont (11.5f));
        g.drawText (sub, text, Justification::centredTop);
    }
}

// ============================================================================ content
RinseCycleContent::RinseCycleContent (RinseCycleProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    using namespace rc;

    autoK = addKnob (Auto, "Auto");
    speedK = addKnob (StretchSpeed, "Speed");
    grainK = addKnob (StretchGrain, "Grain");
    decayK = addKnob (RollDecay, "Decay");
    gateK = addKnob (RollGate, "Gate");
    pitchK = addKnob (RollPitch, "Pitch");
    bitsK = addKnob (CrushBits, "Bits");
    rateK = addKnob (CrushRate, "Downsample");
    crushMixK = addKnob (CrushMix, "Mix");
    freqK = addKnob (FilterFreq, "Freq");
    qK = addKnob (FilterQ, "Q");
    mixK = addKnob (Mix, "Mix");
    outK = addKnob (OutGain, "Output");
    pitchK->slider.getProperties().set ("bipolar", true);
    outK->slider.getProperties().set ("bipolar", true);
    autoK->slider.setTooltip ("Chance on every 1/8 note that the auto mangler fires a random trigger");
    speedK->slider.setTooltip ("Stretch: how fast the source moves (pitch stays put)");
    grainK->slider.setTooltip ("Stretch grain size: short grains buzz and glitch");
    pitchK->slider.setTooltip ("Roll pitch: reached after one bar of rolling");
    gateK->slider.setTooltip ("Roll gate: how much of each repeat plays");
    decayK->slider.setTooltip ("Roll decay: each repeat is quieter");

    for (int i = 0; i < 8; ++i)
    {
        auto& pad = pads[(size_t) i];
        pad.label = kPadLabels[i];
        pad.sub = kPadSubs[i];
        pad.isRoll = i >= 4;
        pad.onChange = [this, i] (bool on)
        {
            if (on && latchButton.getToggleState())   // latched pads are exclusive
                for (int j = 0; j < 8; ++j)
                    if (j != i) pads[(size_t) j].release();
            if (i < 4) proc.setTrigger (rc::Reverse + i, on);
            else if (on) proc.setRollPad (i - 4, true);
            else
            {
                bool otherRoll = false;
                for (int j = 4; j < 8; ++j) otherRoll = otherRoll || (j != i && pads[(size_t) j].isHeld());
                if (! otherRoll) proc.setTrigger (rc::Roll, false);
            }
        };
        addAndMakeVisible (pad);
    }

    setupBox (segBox, SegLen, segAttach);
    setupBox (quantBox, Quantize, quantAttach);
    segBox.setTooltip ("Length of the audio that Reverse, Half, Double and Stretch loop");
    quantBox.setTooltip ("Triggers wait for the next grid line so the mangle lands in time");

    latchButton.setClickingTogglesState (true);
    latchButton.setTooltip ("Latch: a click holds a pad until you click it again");
    latchButton.onClick = [this] { for (auto& pd : pads) pd.setLatch (latchButton.getToggleState()); };
    addAndMakeVisible (latchButton);

    filterButton.setTooltip ("Band filter on the repeats");
    addAndMakeVisible (filterButton);
    filterAttach = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "filter_on", filterButton);
    bypassButton.setTooltip ("Bypass");
    addAndMakeVisible (bypassButton);
    bypassAttach = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "bypass", bypassButton);

    presetButton.onClick = [this] { showPresetMenu(); };
    prevButton.onClick = [this] { proc.stepPreset (-1); };
    nextButton.onClick = [this] { proc.stepPreset (1); };
    saveButton.onClick = [this] { savePresetDialog(); };
    presetButton.setTooltip ("Browse presets");
    saveButton.setTooltip ("Save the current settings as a user preset");
    for (auto* b : { &presetButton, &prevButton, &nextButton, &saveButton }) addAndMakeVisible (*b);

    for (int i = 0; i < (int) themes().size(); ++i) themeBox.addItem (themes()[(size_t) i].name, i + 1);
    themeBox.onChange = [this] { applyTheme (themeBox.getSelectedId() - 1); };
    addAndMakeVisible (themeBox);

    setSize (W, H);
    applyTheme (jlimit (0, (int) themes().size() - 1, proc.themeIndex));
    timerCallback();
    startTimerHz (30);
}

RinseCycleContent::~RinseCycleContent()
{
    stopTimer();
    for (auto& pd : pads) pd.release();
    setLookAndFeel (nullptr);
}

RinseCycleContent::Knob* RinseCycleContent::addKnob (int param, const char* label)
{
    auto k = std::make_unique<Knob>();
    k->param = param;
    k->label = label;
    k->slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    k->slider.setRotaryParameters (kStart + MathConstants<float>::twoPi, kEnd + MathConstants<float>::twoPi, true);
    k->slider.setPopupDisplayEnabled (true, true, this);
    k->slider.setDoubleClickReturnValue (true, rc::paramDefs()[param].def);
    addAndMakeVisible (k->slider);
    k->attach = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, rc::paramDefs()[param].id, k->slider);
    knobs.push_back (std::move (k));
    return knobs.back().get();
}

void RinseCycleContent::setupBox (ComboBox& box, int param, std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment>& att)
{
    box.addItemList (StringArray::fromTokens (rc::paramDefs()[param].choices, "|", ""), 1);
    addAndMakeVisible (box);
    att = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, rc::paramDefs()[param].id, box);
}

void RinseCycleContent::placeKnobs (std::initializer_list<Knob*> list, Rectangle<int> area, int size)
{
    const int n = (int) list.size();
    const int colW = area.getWidth() / jmax (1, n);
    int i = 0;
    for (auto* k : list)
    {
        const auto col = Rectangle<int> (area.getX() + i * colW, area.getY(), colW, size);
        k->slider.setBounds (col.withSizeKeepingCentre (size, size));
        ++i;
    }
}

// ---------------------------------------------------------------- layout
void RinseCycleContent::resized()
{
    sections.clear();
    sections.push_back ({ "THE DRUM", { 24, 72, 440, 432 } });
    sections.push_back ({ "TRIGGERS", { 480, 72, 496, 288 } });
    sections.push_back ({ "TIMING & STRETCH", { 480, 372, 496, 132 } });
    sections.push_back ({ "ROLL", { 24, 516, 228, 112 } });
    sections.push_back ({ "CRUSH", { 265, 516, 228, 112 } });
    sections.push_back ({ "BAND FILTER", { 506, 516, 228, 112 } });
    sections.push_back ({ "OUTPUT", { 747, 516, 229, 112 } });

    drumArea = Rectangle<float> (244.0f - 178.0f, 290.0f - 178.0f, 356.0f, 356.0f);
    beatArea = Rectangle<float> (330.0f, 80.0f, 120.0f, 16.0f);

    // pads: two rows of four
    const auto padArea = Rectangle<int> (494, 104, 468, 244);
    const int pw = (padArea.getWidth() - 3 * 10) / 4, ph = (padArea.getHeight() - 10) / 2;
    for (int i = 0; i < 8; ++i)
        pads[(size_t) i].setBounds (padArea.getX() + (i % 4) * (pw + 10), padArea.getY() + (i / 4) * (ph + 10), pw, ph);

    segBox.setBounds (496, 414, 118, 26);
    quantBox.setBounds (496, 466, 118, 26);
    latchButton.setBounds (628, 414, 76, 26);
    placeKnobs ({ autoK, speedK, grainK }, { 716, 398, 252, 66 }, 66);

    placeKnobs ({ decayK, gateK, pitchK }, { 32, 540, 212, 58 }, 58);
    placeKnobs ({ bitsK, rateK, crushMixK }, { 273, 540, 212, 58 }, 58);
    filterButton.setBounds (516, 556, 46, 24);
    placeKnobs ({ freqK, qK }, { 568, 540, 160, 58 }, 58);
    placeKnobs ({ mixK, outK }, { 755, 540, 160, 58 }, 58);
    meterArea = Rectangle<float> (928.0f, 542.0f, 36.0f, 74.0f);

    prevButton.setBounds (372, 20, 28, 28);
    presetButton.setBounds (404, 20, 236, 28);
    nextButton.setBounds (644, 20, 28, 28);
    saveButton.setBounds (678, 20, 58, 28);
    themeBox.setBounds (746, 20, 124, 28);
    bypassButton.setBounds (930, 22, 46, 24);
}

// ---------------------------------------------------------------- theme + static background
void RinseCycleContent::applyTheme (int index)
{
    index = jlimit (0, (int) themes().size() - 1, index);
    proc.themeIndex = index;
    const auto& t = themes()[(size_t) index];
    lnf.setTheme (t);
    themeBox.setSelectedId (index + 1, dontSendNotification);
    for (auto& pd : pads) pd.setTheme (&lnf.theme());
    background = Image (Image::ARGB, W, H, true);
    Graphics g (background);
    drawBackground (g);
    for (auto* c : getChildren()) c->repaint();
    repaint();
}

void RinseCycleContent::drawSection (Graphics& g, const Section& s)
{
    const auto& t = lnf.theme();
    auto r = s.bounds.toFloat();
    g.setColour (Colours::black.withAlpha (lightPanel (t) ? 0.10f : 0.25f));
    g.fillRoundedRectangle (r.translated (0, 3), t.corner);
    g.setColour (t.panel);
    g.fillRoundedRectangle (r, t.corner);
    g.setColour (t.panelEdge);
    g.drawRoundedRectangle (r.reduced (0.5f), t.corner, 1.0f);
    g.setColour (t.textDim);
    g.setFont (titleFont (11.5f));
    g.drawText (s.title, r.reduced (14, 8).removeFromTop (14), Justification::topLeft);
}

void RinseCycleContent::drawBackground (Graphics& g)
{
    const auto& t = lnf.theme();
    g.setGradientFill (ColourGradient (t.bgTop, 0, 0, t.bgBottom, 0, (float) H, false));
    g.fillAll();

    Random rnd (7);
    if (t.stars)
        for (int i = 0; i < 160; ++i)
        {
            g.setColour ((i % 3 == 0 ? t.accent2 : t.text).withAlpha (rnd.nextFloat() * 0.5f));
            const float s = rnd.nextFloat() * 1.8f + 0.4f;
            g.fillEllipse (rnd.nextFloat() * W, rnd.nextFloat() * H, s, s);
        }
    if (t.grain)
        for (int i = 0; i < 26000; ++i)
        {
            g.setColour ((rnd.nextBool() ? Colours::white : Colours::black).withAlpha (rnd.nextFloat() * t.grainAmount * 2.0f));
            g.fillRect (rnd.nextInt (W), rnd.nextInt (H), 1, 1);
        }

    // header
    g.setColour (t.text);
    g.setFont (titleFont (30.0f));
    g.drawText ("RINSE CYCLE", 24, 12, 300, 36, Justification::centredLeft);
    g.setColour (t.accent);
    g.setFont (bodyFont (13.0f, true));
    g.drawText ("jungle break mangler", 26, 44, 300, 18, Justification::centredLeft);
    g.setColour (t.textDim);
    g.setFont (titleFont (11.0f));
    g.drawText ("BYPASS", 836, 22, 88, 24, Justification::centredRight);

    for (const auto& s : sections) drawSection (g, s);

    // static labels
    g.setColour (t.textDim);
    g.setFont (titleFont (10.5f));
    g.drawText ("SEGMENT", 496, 398, 118, 14, Justification::centredLeft);
    g.drawText ("QUANTIZE", 496, 450, 118, 14, Justification::centredLeft);
    g.drawText ("ON", 516, 584, 46, 14, Justification::centred);
    g.setFont (bodyFont (11.0f));
    g.drawFittedText ("Hold a pad to mangle.\nLatch makes a click stick.", 628, 446, 84, 46, Justification::topLeft, 3);
    g.drawText (CharPointer_UTF8 ("MIDI  C1 rev \xc2\xb7 D1 half \xc2\xb7 E1 double \xc2\xb7 F1 stretch \xc2\xb7 G1 to C2 roll 1/4 to 1/32"),
                34, 480, 420, 16, Justification::centred);

    g.setColour (t.text);
    g.setFont (titleFont (10.5f));
    for (const auto& k : knobs)
    {
        const auto b = k->slider.getBounds();
        g.drawText (k->label.toUpperCase(), b.getX() - 20, b.getBottom() + 2, b.getWidth() + 40, 14, Justification::centred);
    }

    if (t.scanlines)
        for (int y = 0; y < H; y += 3)
        {
            g.setColour (Colours::black.withAlpha (0.16f));
            g.fillRect (0, y, W, 1);
        }
}

// ---------------------------------------------------------------- the drum
void RinseCycleContent::drawPorthole (Graphics& g, Rectangle<float> area)
{
    const auto& t = lnf.theme();
    const auto& e = proc.getEngine();
    const auto c = area.getCentre();
    const float R = area.getWidth() * 0.5f;
    const auto action = (rc::Action) e.uiAction.load();
    const bool active = action != rc::Action::None;
    const auto hi = action == rc::Action::Roll ? t.accent2 : t.accent;

    // bezel + glass
    float inner = R * 0.86f;
    switch (t.drumStyle)
    {
        case 1:   // LCD scope
            g.setColour (Colour (0xff0b0f09)); g.fillEllipse (area);
            g.setColour (t.panelEdge); g.drawEllipse (area.reduced (2), 3.0f);
            g.setColour (t.accent.withAlpha (0.08f)); g.fillEllipse (area.reduced (R * 0.12f));
            inner = R * 0.92f;
            break;
        case 2:   // neon ring
            for (int i = 4; i >= 1; --i) { g.setColour (t.accent.withAlpha (0.08f)); g.drawEllipse (area.reduced (6), 2.0f + i * 5.0f); }
            g.setColour (t.accent); g.drawEllipse (area.reduced (6), 2.5f);
            g.setColour (Colours::black.withAlpha (0.45f)); g.fillEllipse (area.reduced (12));
            inner = R * 0.9f;
            break;
        case 3:   // flat print
            g.setColour (Colours::black.withAlpha (0.25f)); g.fillEllipse (area);
            g.setColour (t.text.withAlpha (0.8f)); g.drawEllipse (area.reduced (8), 2.0f);
            for (int i = 0; i < 24; ++i)
            {
                const float a = MathConstants<float>::twoPi * (float) i / 24.0f;
                g.drawLine (Line<float> (c.getPointOnCircumference (R - 2, a), c.getPointOnCircumference (R - 7, a)), 1.5f);
            }
            inner = R * 0.88f;
            break;
        default:  // chrome bezel and smoked glass
        {
            g.setColour (Colours::black.withAlpha (0.22f)); g.fillEllipse (area.translated (0, 4));
            g.setGradientFill (ColourGradient (Colour (0xfffbfbfb), area.getX(), area.getY(), Colour (0xff8e9196), area.getRight(), area.getBottom(), false));
            g.fillEllipse (area);
            g.setGradientFill (ColourGradient (Colour (0xff9da1a6), area.getX(), area.getY(), Colour (0xfff2f2f2), area.getRight(), area.getBottom(), false));
            g.fillEllipse (area.reduced (R * 0.07f));
            auto glass = area.reduced (R * 0.14f);
            g.setGradientFill (ColourGradient (Colour (0xff35525a), c.x, c.y - R * 0.3f, Colour (0xff0f1b1f), c.x, c.y + R, true));
            g.fillEllipse (glass);
            // hinge and handle
            g.setColour (Colour (0xffb5b8bc));
            g.fillRoundedRectangle (Rectangle<float> (12.0f, 46.0f).withCentre ({ area.getRight() - 2.0f, c.y }), 5.0f);
            inner = R * 0.82f;
            break;
        }
    }

    // the history, painted onto the drum, which spins with the playback head
    const int N = rc::Engine::kHistoryBins;
    const int head = e.historyHead.load();
    const float rIn = R * 0.40f, rOut = inner - 6.0f;
    const float loopStart = e.uiLoopStartAge.load(), loopLen = e.uiLoopLen.load();
    const Colour base = t.drumStyle == 0 ? Colour (0xffbfe3e0) : (t.drumStyle == 3 ? t.text : t.accent);
    for (int k = 0; k < N; ++k)
    {
        const int slot = (head + k) % N;   // k = 0 is the oldest bin, N - 1 the newest
        const float age = (float) (N - 1 - k) * 0.01f;
        const float level = jlimit (0.0f, 1.0f, std::sqrt (e.history[(size_t) slot].load()) * 1.1f);
        const float a = (float) drumAngle + MathConstants<float>::twoPi * (float) slot / (float) N;
        const bool inLoop = active && age <= loopStart + 0.005f && age >= loopStart - loopLen - 0.005f;
        const float len = 2.0f + level * (rOut - rIn);
        const float alpha = 0.25f + 0.75f * (float) k / (float) N;
        g.setColour (inLoop ? hi : base.withAlpha (alpha * (active ? 0.45f : 0.8f)));
        g.drawLine (Line<float> (c.getPointOnCircumference (rIn, a), c.getPointOnCircumference (rIn + len, a)), inLoop ? 2.2f : 1.6f);
    }
    // read head
    if (active)
    {
        const int back = jlimit (0, N - 1, (int) std::lround (e.uiReadAge.load() / 0.01f));
        const int slot = ((head - 1 - back) % N + N) % N;
        const float a = (float) drumAngle + MathConstants<float>::twoPi * (float) slot / (float) N;
        if (t.glow) { g.setColour (hi.withAlpha (0.3f)); g.drawLine (Line<float> (c.getPointOnCircumference (rIn - 8, a), c.getPointOnCircumference (rOut + 4, a)), 8.0f); }
        g.setColour (hi);
        g.drawLine (Line<float> (c.getPointOnCircumference (rIn - 8, a), c.getPointOnCircumference (rOut + 4, a)), 3.0f);
    }

    // glass reflection
    if (t.drumStyle == 0)
    {
        Path shine;
        shine.addCentredArc (c.x, c.y, inner - 10, inner - 10, 0, -2.4f, -0.9f, true);
        g.setColour (Colours::white.withAlpha (0.22f));
        g.strokePath (shine, PathStrokeType (10.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // hub: what is happening
    auto hub = Rectangle<float> (rIn * 2 - 16, rIn * 2 - 16).withCentre (c);
    g.setColour (t.drumStyle == 0 ? Colour (0xfff4f1e6) : Colours::black.withAlpha (0.55f));
    g.fillEllipse (hub);
    g.setColour (active ? hi : t.panelEdge);
    g.drawEllipse (hub, active ? 3.0f : 1.0f);
    const auto hubText = t.drumStyle == 0 ? Colour (0xff23302f) : t.text;
    g.setColour (active ? (t.drumStyle == 0 ? hi.darker (0.3f) : hi) : hubText.withAlpha (0.6f));
    g.setFont (titleFont (active ? 24.0f : 20.0f));
    g.drawText (rc::actionName (action), hub.withTrimmedBottom (hub.getHeight() * 0.3f), Justification::centred);
    g.setColour (hubText.withAlpha (0.75f));
    g.setFont (bodyFont (12.5f, true));
    String sub;
    switch (action)
    {
        case rc::Action::Roll:    sub = String (kRollNames[jlimit (0, 3, e.uiRollDiv.load())]) + String (CharPointer_UTF8 ("  \xc3\x97")) + String (e.uiPass.load() + 1); break;
        case rc::Action::Reverse: sub = "-1.0x"; break;
        case rc::Action::None:    sub = String (roundToInt (e.uiTempo.load())) + " BPM"; break;
        case rc::Action::Half:
        case rc::Action::Double:
        case rc::Action::Stretch:
        default:                  sub = String (e.uiRate.load(), 2) + "x"; break;
    }
    if (e.uiPending.load()) sub = "WAITING...";
    if (e.uiAuto.load()) sub << "  AUTO";
    g.drawText (sub, hub.withTrimmedTop (hub.getHeight() * 0.56f).withHeight (18), Justification::centredTop);
}

void RinseCycleContent::drawBeatLights (Graphics& g, Rectangle<float> area)
{
    const auto& t = lnf.theme();
    const int beat = jlimit (0, 3, (int) proc.getEngine().uiBeat.load());
    const float d = 10.0f;
    for (int i = 0; i < 4; ++i)
    {
        auto dot = Rectangle<float> (d, d).withCentre ({ area.getRight() - 8.0f - (float) (3 - i) * 22.0f, area.getCentreY() });
        const bool on = i == beat;
        if (on && t.glow) { g.setColour (t.accent.withAlpha (0.3f)); g.fillEllipse (dot.expanded (4)); }
        g.setColour (on ? (i == 0 ? t.accent2 : t.accent) : t.track);
        g.fillEllipse (dot);
    }
}

void RinseCycleContent::drawMeters (Graphics& g, Rectangle<float> area)
{
    const auto& t = lnf.theme();
    auto bar = [&] (Rectangle<float> r, float level)
    {
        g.setColour (t.track); g.fillRoundedRectangle (r, 3.0f);
        const float db = Decibels::gainToDecibels (level, -60.0f);
        const float frac = jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        g.setColour (level > 0.98f ? Colours::red : t.accent);
        g.fillRoundedRectangle (r.withTrimmedTop (r.getHeight() * (1.0f - frac)), 3.0f);
    };
    auto r = area;
    bar (r.removeFromLeft (14.0f), inMeter);
    r.removeFromLeft (8.0f);
    bar (r.removeFromLeft (14.0f), outMeter);
}

void RinseCycleContent::paint (Graphics& g)
{
    g.drawImageAt (background, 0, 0);
    drawPorthole (g, drumArea);
    drawBeatLights (g, beatArea);
    drawMeters (g, meterArea);
}

// ---------------------------------------------------------------- presets
void RinseCycleContent::showPresetMenu()
{
    PopupMenu menu;
    const auto& ps = rc::factoryPresets();
    for (const auto& bank : rc::presetBanks())
    {
        PopupMenu sub;
        for (size_t i = 0; i < ps.size(); ++i)
            if (ps[i].bank == bank) sub.addItem ((int) i + 1, ps[i].name, true, (int) i == proc.getCurrentProgram() && proc.getPresetName() == String (ps[i].name));
        menu.addSubMenu (bank, sub);
    }
    const auto users = proc.userPresets();
    PopupMenu userMenu;
    for (int i = 0; i < users.size(); ++i) userMenu.addItem (10000 + i, users[i].getFileNameWithoutExtension());
    if (users.isEmpty()) userMenu.addItem (-1, "(none saved yet)", false);
    menu.addSubMenu ("User", userMenu);
    menu.addSeparator();
    menu.addItem (20000, "Save current as...");
    menu.addItem (20001, "Show preset folder");
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (&presetButton).withMinimumWidth (presetButton.getWidth()),
                        [this, users] (int r)
                        {
                            if (r <= 0) return;
                            if (r < 10000) proc.loadFactoryPreset (r - 1);
                            else if (r < 20000) proc.loadUserPreset (users[r - 10000]);
                            else if (r == 20000) savePresetDialog();
                            else if (r == 20001)
                            {
                                RinseCycleProcessor::userPresetFolder().createDirectory();
                                RinseCycleProcessor::userPresetFolder().revealToUser();
                            }
                        });
}

void RinseCycleContent::savePresetDialog()
{
    saveWindow = std::make_unique<AlertWindow> ("Save preset", "Name for this preset:", MessageBoxIconType::NoIcon, this);
    saveWindow->setLookAndFeel (&lnf);
    saveWindow->addTextEditor ("name", proc.getPresetName());
    saveWindow->addButton ("Save", 1, KeyPress (KeyPress::returnKey));
    saveWindow->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    saveWindow->enterModalState (true, ModalCallbackFunction::create ([this] (int result)
    {
        if (result == 1 && saveWindow != nullptr) proc.saveUserPreset (saveWindow->getTextEditorContents ("name"));
        saveWindow.reset();
    }), false);
}

// ---------------------------------------------------------------- animation and live state
void RinseCycleContent::timerCallback()
{
    const auto& e = proc.getEngine();
    inMeter = e.uiInLevel.load();
    outMeter = e.uiOutLevel.load();
    const auto action = (rc::Action) e.uiAction.load();
    // the drum turns once every 2.5 s at normal speed, and follows the head's speed and direction
    drumAngle += MathConstants<double>::twoPi / 2.5 / 30.0 * (double) e.uiRate.load();
    drumAngle = std::fmod (drumAngle, MathConstants<double>::twoPi);

    const int div = e.uiRollDiv.load();
    const bool pending = e.uiPending.load();
    for (int i = 0; i < 8; ++i)
    {
        auto& pd = pads[(size_t) i];
        bool lit = false;
        switch (action)
        {
            case rc::Action::Reverse: lit = i == 0; break;
            case rc::Action::Half:    lit = i == 1; break;
            case rc::Action::Double:  lit = i == 2; break;
            case rc::Action::Stretch: lit = i == 3; break;
            case rc::Action::Roll:    lit = i == 4 + div; break;
            case rc::Action::None:
            default: break;
        }
        const bool waiting = pending && pd.isHeld() && ! lit;
        if (lit != pd.lit || waiting != pd.waiting || waiting) { pd.lit = lit; pd.waiting = waiting; pd.repaint(); }
    }

    if (shownPreset != proc.getPresetName())
    {
        shownPreset = proc.getPresetName();
        const int idx = proc.getCurrentProgram();
        const auto& ps = rc::factoryPresets();
        String bank = "User";
        if (isPositiveAndBelow (idx, (int) ps.size()) && String (ps[(size_t) idx].name) == shownPreset) bank = ps[(size_t) idx].bank;
        presetButton.setButtonText (shownPreset + String (CharPointer_UTF8 ("   \xc2\xb7   ")) + bank);
    }
    const bool filterOn = filterButton.getToggleState();
    freqK->slider.setAlpha (filterOn ? 1.0f : 0.45f);
    qK->slider.setAlpha (filterOn ? 1.0f : 0.45f);
    repaint (drumArea.toNearestInt().expanded (8));
    repaint (beatArea.toNearestInt().expanded (8));
    repaint (meterArea.toNearestInt().expanded (4));
}

// ============================================================================ editor
RinseCycleEditor::RinseCycleEditor (RinseCycleProcessor& p) : AudioProcessorEditor (p), proc (p), content (p)
{
    addAndMakeVisible (content);
    const double ratio = (double) RinseCycleContent::W / RinseCycleContent::H;
    setResizable (true, true);
    setResizeLimits ((int) (RinseCycleContent::W * 0.7), (int) (RinseCycleContent::H * 0.7), RinseCycleContent::W * 2, RinseCycleContent::H * 2);
    getConstrainer()->setFixedAspectRatio (ratio);
    const float s = jlimit (0.7f, 2.0f, proc.uiScale);
    setSize (roundToInt (RinseCycleContent::W * s), roundToInt (RinseCycleContent::H * s));
}

void RinseCycleEditor::resized()
{
    // fit inside the editor even when a host ignores the aspect ratio
    const float s = jmin ((float) getWidth() / (float) RinseCycleContent::W, (float) getHeight() / (float) RinseCycleContent::H);
    content.setTransform (AffineTransform::scale (s).translated ((getWidth() - RinseCycleContent::W * s) * 0.5f, 0.0f));
    content.setBounds (0, 0, RinseCycleContent::W, RinseCycleContent::H);
    proc.uiScale = s;
}
