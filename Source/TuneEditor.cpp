#include "TuneEditor.h"
#include <BinaryData.h>

namespace
{
    const juce::Colour kBg1 (0xff0a0a0d), kBg2 (0xff17171d), kPanel (0xff121217), kEdge (0xff2a2a32), kText (0xffc9c9d3);
    juce::Font mkFont (float h, bool bold = false) { return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain)); }
    juce::String noteName (float midi)
    {
        static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const int n = juce::roundToInt (midi);
        return juce::String (names[((n % 12) + 12) % 12]) + juce::String (n / 12 - 1);
    }
}

//==============================================================================
TuneLookAndFeel::TuneLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, kText);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId, accent().withAlpha (0.4f));
    setColour (juce::Label::textColourId, kText);
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff1c1c23));
    setColour (juce::ComboBox::outlineColourId, kEdge);
    setColour (juce::ComboBox::textColourId, juce::Colours::white);
    setColour (juce::ComboBox::arrowColourId, accent());
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1c1c23));
    setColour (juce::PopupMenu::textColourId, juce::Colours::white);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent());
    setColour (juce::TextButton::buttonColourId, juce::Colour (0xff1c1c23));
    setColour (juce::TextButton::textColourOffId, juce::Colours::white);
}

juce::Font TuneLookAndFeel::getComboBoxFont (juce::ComboBox& b) { return mkFont ((float) b.getHeight() * 0.5f, true); }

void TuneLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&)
{
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float d = juce::jmin (r.getWidth(), r.getHeight());
    auto c = r.withSizeKeepingCentre (d, d);
    const float th = juce::jmax (2.5f, d * 0.07f);
    auto track = c.reduced (th * 0.5f);

    juce::Path bg, val;
    bg.addCentredArc (track.getCentreX(), track.getCentreY(), track.getWidth() * 0.5f, track.getHeight() * 0.5f, 0, a0, a1, true);
    const float ang = a0 + pos * (a1 - a0);
    val.addCentredArc (track.getCentreX(), track.getCentreY(), track.getWidth() * 0.5f, track.getHeight() * 0.5f, 0, a0, ang, true);
    g.setColour (juce::Colour (0xff2b2b33));
    g.strokePath (bg, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (accent());
    g.strokePath (val, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    auto body = c.reduced (th * 2.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3a44), body.getX(), body.getY(), juce::Colour (0xff0e0e12), body.getRight(), body.getBottom(), false));
    g.fillEllipse (body);
    g.setColour (juce::Colour (0xff4a4a55));
    g.drawEllipse (body, 1.0f);

    const auto cen = body.getCentre();
    const float rad = body.getWidth() * 0.5f;
    juce::Line<float> ln (cen.getPointOnCircumference (rad * 0.35f, ang), cen.getPointOnCircumference (rad * 0.88f, ang));
    g.setColour (juce::Colours::white);
    g.drawLine (ln, juce::jmax (2.0f, d * 0.045f));
}

void TuneLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool hl, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    g.setColour (on ? accent() : juce::Colour (0xff1c1c23));
    g.fillRoundedRectangle (r, r.getHeight() * 0.3f);
    g.setColour (on ? accent().brighter (0.3f) : (hl ? juce::Colour (0xff5a5a66) : kEdge));
    g.drawRoundedRectangle (r, r.getHeight() * 0.3f, 1.2f);
    g.setColour (juce::Colours::white);
    g.setFont (mkFont (r.getHeight() * 0.42f, true));
    g.drawText (on ? "BYPASSED" : "BYPASS", b.getLocalBounds(), juce::Justification::centred);
}

void TuneLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hl, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (down ? accent() : juce::Colour (0xff1c1c23));
    g.fillRoundedRectangle (r, r.getHeight() * 0.25f);
    g.setColour (hl ? juce::Colour (0xff5a5a66) : kEdge);
    g.drawRoundedRectangle (r, r.getHeight() * 0.25f, 1.2f);
}

//==============================================================================
TuneEditor::TuneEditor (TuneProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);
    logo = juce::ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);

    const char* names[tune::kNumFloatParams] = { "SPEED", "AMOUNT", "VIBRATO", "TOLERANCE", "TUNING A4", "MIX", "GAIN" };
    for (int i = 0; i < tune::kNumFloatParams; ++i)
    {
        auto& k = knobs[(size_t) i];
        k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 16);
        k.slider.setTextBoxIsEditable (true);
        k.slider.setDoubleClickReturnValue (true, tune::kFloatDefs[i].def);
        k.att = std::make_unique<SliderAtt> (proc.apvts, tune::kFloatDefs[i].id, k.slider);
        k.label.setText (names[i], juce::dontSendNotification);
        k.label.setJustificationType (juce::Justification::centred);
        k.label.setColour (juce::Label::textColourId, juce::Colour (0xff8d8d99));
        addAndMakeVisible (k.slider);
        addAndMakeVisible (k.label);
    }

    keyBox.addItemList (juce::StringArray (tune::kKeyNames, 12), 1);
    scaleBox.addItemList (juce::StringArray (tune::kScaleNames, 7), 1);
    keyAtt = std::make_unique<ComboAtt> (proc.apvts, "key", keyBox);
    scaleAtt = std::make_unique<ComboAtt> (proc.apvts, "scale", scaleBox);
    for (auto* l : { &keyLabel, &scaleLabel })
    {
        l->setJustificationType (juce::Justification::centred);
        l->setColour (juce::Label::textColourId, juce::Colour (0xff8d8d99));
        addAndMakeVisible (*l);
    }
    keyLabel.setText ("KEY", juce::dontSendNotification);
    scaleLabel.setText ("SCALE", juce::dontSendNotification);
    addAndMakeVisible (keyBox);
    addAndMakeVisible (scaleBox);

    const auto& presets = tune::factoryPresets();
    for (int i = 0; i < (int) presets.size(); ++i) presetBox.addItem (presets[(size_t) i].name, i + 1);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { proc.applyPreset (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);
    addAndMakeVisible (prevBtn); addAndMakeVisible (nextBtn);
    prevBtn.onClick = [this] { stepPreset (-1); };
    nextBtn.onClick = [this] { stepPreset (+1); };
    addAndMakeVisible (bypassBtn);
    bypassAtt = std::make_unique<ButtonAtt> (proc.apvts, "bypass", bypassBtn);

    setResizable (true, true);
    setResizeLimits (675, 390, 1800, 1040);
    getConstrainer()->setFixedAspectRatio (900.0 / 520.0);
    setSize (900, 520);
    startTimerHz (30);
}

TuneEditor::~TuneEditor() { stopTimer(); setLookAndFeel (nullptr); }

void TuneEditor::stepPreset (int delta)
{
    const int count = presetBox.getNumItems();
    int id = presetBox.getSelectedId() - 1;
    id = ((id + delta) % count + count) % count;
    presetBox.setSelectedId (id + 1, juce::sendNotificationSync);
}

void TuneEditor::timerCallback()
{
    history.emplace_back (proc.uiDetected.load(), proc.uiCorrected.load());
    while (history.size() > 240) history.pop_front();

    // il centro della vista segue lentamente la voce
    float sum = 0; int cnt = 0;
    for (auto& h : history) if (h.first > 0) { sum += h.first; ++cnt; }
    if (cnt > 5) viewCentre += (sum / (float) cnt - viewCentre) * 0.08f;
    repaint (graphRect.toNearestInt().expanded (4));
}

//==============================================================================
void TuneEditor::drawPitchView (juce::Graphics& g, juce::Rectangle<float> r, float s)
{
    g.setColour (juce::Colour (0xff0c0c10));
    g.fillRoundedRectangle (r, 6.0f * s);
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (r.toNearestInt());

    const float semis = 14.0f;                              // semitoni visibili
    auto yOf = [&] (float midi) { return r.getCentreY() - (midi - viewCentre) / semis * r.getHeight(); };

    const int key = (int) proc.apvts.getRawParameterValue ("key")->load();
    const int scale = (int) proc.apvts.getRawParameterValue ("scale")->load();
    const int lo = (int) std::floor (viewCentre - semis * 0.5f) - 1, hi = (int) std::ceil (viewCentre + semis * 0.5f) + 1;
    for (int nte = lo; nte <= hi; ++nte)
    {
        if (! tune::noteAllowed (nte, key, scale)) continue;
        const float y = yOf ((float) nte);
        if (y < r.getY() || y > r.getBottom()) continue;
        const bool isRoot = ((nte - key) % 12 + 12) % 12 == 0;
        g.setColour (isRoot ? TuneLookAndFeel::accent().withAlpha (0.35f) : juce::Colour (0xff2a2a33));
        g.drawHorizontalLine ((int) y, r.getX() + 34.0f * s, r.getRight());
        g.setColour (isRoot ? juce::Colour (0xffd8d8e0) : juce::Colour (0xff77778a));
        g.setFont (mkFont (10.5f * s, isRoot));
        g.drawText (noteName ((float) nte), (int) (r.getX() + 4 * s), (int) (y - 7 * s), (int) (30 * s), (int) (14 * s), juce::Justification::centredLeft);
    }

    const float x0 = r.getX() + 36.0f * s, w = r.getWidth() - 40.0f * s;
    const float step = w / 240.0f;
    auto drawLine = [&] (bool corrected, juce::Colour c, float thick)
    {
        juce::Path path; bool open = false; int i = 0;
        for (auto& h : history)
        {
            const float v = corrected ? h.second : h.first;
            const float x = x0 + (float) (240 - (int) history.size() + i) * step; ++i;
            if (v < 0) { open = false; continue; }
            const float y = yOf (v);
            if (! open) { path.startNewSubPath (x, y); open = true; } else path.lineTo (x, y);
        }
        g.setColour (c);
        g.strokePath (path, juce::PathStrokeType (thick * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    drawLine (false, juce::Colour (0xffb9b9c6), 1.6f);
    drawLine (true, TuneLookAndFeel::accent(), 2.4f);

    // lettura corrente
    const float det = proc.uiDetected.load(), cor = proc.uiCorrected.load(), tgt = proc.uiTarget.load();
    g.setColour (juce::Colours::white);
    g.setFont (mkFont (34.0f * s, true));
    g.drawText (cor > 0 ? noteName (cor) : "--", (int) (r.getRight() - 150 * s), (int) (r.getY() + 6 * s), (int) (140 * s), (int) (40 * s), juce::Justification::centredRight);
    g.setColour (juce::Colour (0xff8d8d99));
    g.setFont (mkFont (11.5f * s));
    juce::String info = "listening...";
    if (det > 0 && tgt >= 0)
    {
        const int cents = juce::roundToInt ((det - tgt) * 100.0f);
        info = "in " + juce::String (cents >= 0 ? "+" : "") + juce::String (cents) + " ct  >  " + noteName (tgt);
    }
    g.drawText (info, (int) (r.getRight() - 230 * s), (int) (r.getY() + 46 * s), (int) (220 * s), (int) (16 * s), juce::Justification::centredRight);
}

void TuneEditor::paint (juce::Graphics& g)
{
    const float s = (float) getWidth() / 900.0f;
    g.setGradientFill (juce::ColourGradient (kBg2, 0, 0, kBg1, 0, (float) getHeight(), false));
    g.fillAll();
    g.setColour (juce::Colour (0xff0d0d11));
    g.fillRect (0.0f, 0.0f, (float) getWidth(), 72.0f * s);
    g.setColour (TuneLookAndFeel::accent());
    g.fillRect (0.0f, 72.0f * s, (float) getWidth(), 2.0f * s);
    if (logo.isValid()) g.drawImage (logo, logoRect.toFloat(), juce::RectanglePlacement::centred);

    g.setColour (juce::Colours::white);
    g.setFont (mkFont (30.0f * s, true));
    g.drawText ("REBELS", (int) (82 * s), (int) (8 * s), (int) (160 * s), (int) (36 * s), juce::Justification::centredLeft);
    g.setColour (TuneLookAndFeel::accent());
    g.drawText ("TUNE", (int) (202 * s), (int) (8 * s), (int) (100 * s), (int) (36 * s), juce::Justification::centredLeft);
    g.setColour (juce::Colour (0xff8d8d99));
    g.setFont (mkFont (11.0f * s));
    g.drawText ("REAL-TIME PITCH CORRECTION  -  42 MS LATENCY", (int) (84 * s), (int) (44 * s), (int) (300 * s), (int) (16 * s), juce::Justification::centredLeft);

    struct P { juce::Rectangle<float> r; const char* t; };
    for (auto& p : { P { pitchPanel, "PITCH" }, P { keyPanel, "KEY" }, P { corrPanel, "CORRECTION" }, P { outPanel, "OUTPUT" } })
    {
        g.setColour (kPanel);
        g.fillRoundedRectangle (p.r, 8.0f * s);
        g.setColour (kEdge);
        g.drawRoundedRectangle (p.r, 8.0f * s, 1.0f);
        g.setColour (TuneLookAndFeel::accent());
        g.setFont (mkFont (12.0f * s, true));
        g.drawText (p.t, p.r.withHeight (24.0f * s).withTrimmedLeft (12.0f * s), juce::Justification::centredLeft);
    }
    drawPitchView (g, graphRect, s);
}

void TuneEditor::resized()
{
    const float s = (float) getWidth() / 900.0f;
    logoRect = { (int) (12 * s), (int) (6 * s), (int) (60 * s), (int) (60 * s) };
    const int hy = (int) (20 * s), hh = (int) (32 * s);
    presetBox.setBounds ((int) (380 * s), hy, (int) (230 * s), hh);
    prevBtn.setBounds ((int) (348 * s), hy, (int) (28 * s), hh);
    nextBtn.setBounds ((int) (614 * s), hy, (int) (28 * s), hh);
    bypassBtn.setBounds ((int) (790 * s), hy, (int) (98 * s), hh);

    const float margin = 12.0f * s, gap = 10.0f * s, top = 86.0f * s;
    const float rowH = ((float) getHeight() - top - margin - gap) * 0.5f;
    const float totalW = (float) getWidth() - 2.0f * margin;

    const float pitchW = (totalW - gap) * 0.68f;
    pitchPanel = { margin, top, pitchW, rowH };
    keyPanel = { margin + pitchW + gap, top, totalW - pitchW - gap, rowH };
    const float y2 = top + rowH + gap;
    const float corrW = (totalW - gap) * 0.62f;
    corrPanel = { margin, y2, corrW, rowH };
    outPanel = { margin + corrW + gap, y2, totalW - corrW - gap, rowH };
    graphRect = pitchPanel.withTrimmedTop (28.0f * s).reduced (8.0f * s, 8.0f * s);

    const float knobD = juce::jmin (62.0f * s, (rowH - 32.0f * s - 36.0f * s - 4.0f * s));
    auto placeKnob = [&] (int id, juce::Rectangle<float> cell)
    {
        auto& kn = knobs[(size_t) id];
        const float labelH = 16.0f * s, textH = 16.0f * s, blockH = labelH + knobD + textH;
        const float y0 = cell.getY() + (cell.getHeight() - blockH) * 0.5f;
        kn.label.setBounds (juce::Rectangle<float> (cell.getX(), y0, cell.getWidth(), labelH).toNearestInt());
        kn.label.setFont (mkFont (11.5f * s, true));
        kn.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, (int) cell.getWidth(), (int) textH);
        kn.slider.setBounds (juce::Rectangle<float> (cell.getX(), y0 + labelH, cell.getWidth(), knobD + textH).toNearestInt());
    };
    auto cells = [&] (juce::Rectangle<float> panel, int count)
    {
        auto inner = panel.reduced (8.0f * s, 0).withTrimmedTop (26.0f * s).withTrimmedBottom (6.0f * s);
        std::vector<juce::Rectangle<float>> out;
        const float cw = inner.getWidth() / (float) count;
        for (int i = 0; i < count; ++i) out.push_back ({ inner.getX() + cw * (float) i, inner.getY(), cw, inner.getHeight() });
        return out;
    };

    auto c1 = cells (corrPanel, 4);
    placeKnob (tune::pSpeed, c1[0]); placeKnob (tune::pAmount, c1[1]);
    placeKnob (tune::pVibrato, c1[2]); placeKnob (tune::pTolerance, c1[3]);
    auto c2 = cells (outPanel, 2);
    placeKnob (tune::pMix, c2[0]); placeKnob (tune::pOutGain, c2[1]);

    // pannello KEY: tonalita', scala e accordatura
    auto inner = keyPanel.reduced (12.0f * s, 0).withTrimmedTop (30.0f * s).withTrimmedBottom (8.0f * s);
    const float lh = 14.0f * s, ch = 28.0f * s;
    float y = inner.getY() + 2.0f * s;
    keyLabel.setBounds (juce::Rectangle<float> (inner.getX(), y, inner.getWidth() * 0.4f, lh).toNearestInt());
    scaleLabel.setBounds (juce::Rectangle<float> (inner.getX() + inner.getWidth() * 0.45f, y, inner.getWidth() * 0.55f, lh).toNearestInt());
    keyLabel.setFont (mkFont (11.5f * s, true)); scaleLabel.setFont (mkFont (11.5f * s, true));
    y += lh + 2.0f * s;
    keyBox.setBounds (juce::Rectangle<float> (inner.getX(), y, inner.getWidth() * 0.4f, ch).toNearestInt());
    scaleBox.setBounds (juce::Rectangle<float> (inner.getX() + inner.getWidth() * 0.45f, y, inner.getWidth() * 0.55f, ch).toNearestInt());
    y += ch + 6.0f * s;
    placeKnob (tune::pRef, { inner.getX() + inner.getWidth() * 0.25f, y, inner.getWidth() * 0.5f, inner.getBottom() - y });
}
