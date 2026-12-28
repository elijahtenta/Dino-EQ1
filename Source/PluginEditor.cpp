#include "PluginEditor.h"
#include "BinaryData.h"

using namespace juce;
using Proc = DynamicEqProcessor;

namespace
{
const Rectangle<int> scopeArea { 90, 100, 800, 316 };
const Rectangle<int> moveArea { 922, 102, 160, 136 }, outputArea { 922, 272, 160, 136 };
constexpr float displayDb = 15.0f;
constexpr int numKnobs = 8;
const Proc::BandParam knobOrder[] { Proc::freq, Proc::gain, Proc::width, Proc::threshold, Proc::range, Proc::attack, Proc::release };
const char* const knobNames[] { "Freq", "Gain", "Width", "Threshold", "Range", "Attack", "Release", "Output" };

void setParam (RangedAudioParameter& p, double value) { p.setValueNotifyingHost (p.convertTo0to1 ((float) value)); }
void setOnce (RangedAudioParameter& p, double value) { p.beginChangeGesture(); setParam (p, value); p.endChangeGesture(); }
}

Look::Look()
    : background (ImageFileFormat::loadFrom (BinaryData::background_jpg, (size_t) BinaryData::background_jpgSize)),
      oswald (Typeface::createSystemTypefaceFor (BinaryData::OswaldMedium_ttf, (size_t) BinaryData::OswaldMedium_ttfSize)),
      josefin (Typeface::createSystemTypefaceFor (BinaryData::JosefinSansBold_ttf, (size_t) BinaryData::JosefinSansBold_ttfSize))
{
}

//==============================================================================
void KeyButton::paintButton (Graphics& g, bool over, bool down)
{
    const bool lit = getToggleState();
    auto r = getLocalBounds().toFloat().reduced (3.0f, 3.0f);
    if (down) r.translate (0.0f, 1.0f);
    Path shape;
    shape.addRoundedRectangle (r, 4.0f);
    DropShadow (Colours::black.withAlpha (down ? 0.25f : 0.45f), down ? 2 : 4, { 0, down ? 1 : 2 }).drawForPath (g, shape);
    auto top = lit ? Colour (0xffc8472d) : Colour (0xfffbf3dc), bottom = lit ? Colour (0xff8c2412) : Colour (0xffcdbb91);
    if (over) { top = top.brighter (0.08f); bottom = bottom.brighter (0.08f); }
    g.setGradientFill ({ top, 0.0f, r.getY(), bottom, 0.0f, r.getBottom(), false });
    g.fillPath (shape);
    g.setColour (Colour (0x8c3c230f));
    g.strokePath (shape, PathStrokeType (1.0f));
    g.setColour (lit ? Colour (0xfffff2dc) : Colour (0xff3a2415));
    g.setFont (look.label (13.0f).withExtraKerningFactor (0.08f));
    g.drawText (getButtonText(), r, Justification::centred, false);
}

//==============================================================================
PointerKnob::PointerKnob (bool dynamicControl) : colour (dynamicControl ? 0xffffb27a : 0xfff6ebcf)
{
    setSliderStyle (RotaryHorizontalVerticalDrag);
    setTextBoxStyle (NoTextBox, true, 0, 0);
    setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    setMouseDragSensitivity (220);
    setMouseCursor (MouseCursor::UpDownResizeCursor);
}

void PointerKnob::paint (Graphics& g)
{
    const auto centre = getLocalBounds().toFloat().getCentre();
    const float r = 36.0f, a = jmap ((float) valueToProportionOfLength (getValue()), MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f);
    Path p;
    p.startNewSubPath (centre.getPointOnCircumference (r * 0.36f, a));
    p.lineTo (centre.getPointOnCircumference (r * 0.93f, a));
    g.setColour (isMouseOverOrDragging() ? colour.brighter (0.5f) : colour);
    g.strokePath (p, PathStrokeType (3.6f, PathStrokeType::curved, PathStrokeType::rounded));
}

//==============================================================================
void NeedleMeter::moveTo (float position)
{
    const float next = shown + 0.35f * (jlimit (-0.04f, 1.04f, position) - shown);
    if (std::abs (next - shown) < 0.0004f) return;
    shown = next;
    repaint();
}

void NeedleMeter::paint (Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight(), r = h * 0.86f;
    const Point<float> pivot { w * 0.5f, h * 1.18f };
    const float a = degreesToRadians ((shown - 0.5f) * 62.0f);
    const Line<float> needle { pivot.getPointOnCircumference (62.0f, a), pivot.getPointOnCircumference (r + 5.0f, a) };
    auto shadow = needle;
    shadow.applyTransform (AffineTransform::translation (3.0f, 2.0f));
    g.setColour (Colours::black.withAlpha (0.18f));
    g.drawLine (shadow, 2.6f);
    g.setColour (Colour (0xff1a0d06));
    g.drawLine (needle, 1.8f);
}

//==============================================================================
ScopeView::ScopeView (DynamicEqProcessor& p, const Look& l) : processor (p), look (l)
{
    setTitle ("EQ curve");
    refresh();
}

float ScopeView::xFor (double f) const { return (float) (getWidth() * std::log (f / 20.0) / std::log (1000.0)); }
double ScopeView::freqAt (float x) const { return 20.0 * std::pow (1000.0, x / jmax (1, getWidth())); }
float ScopeView::yFor (double db) const { return (float) (getHeight() * 0.5 * (1.0 - db / displayDb)); }
double ScopeView::dbAt (float y) const { return displayDb * (1.0 - 2.0 * y / jmax (1, getHeight())); }

double ScopeView::curveDb (double f, double rangeAmount, bool live) const
{
    double sum = 0.0;
    for (int i = 0; i < dyneq::numBands; ++i)
    {
        const auto& b = bands[(size_t) i];
        if (! b.on) continue;
        const double move = live ? moved[(size_t) i] : b.range * rangeAmount;
        sum += dyneq::responseDb (dyneq::shapeFor (i, b.shelf), b.freq, b.q, b.gain + move, f, processor.getRate());
    }
    return sum;
}

Point<float> ScopeView::node (int i, bool rangeEnd) const
{
    const auto& b = bands[(size_t) i];
    return { xFor (b.freq), jlimit (12.0f, (float) getHeight() - 24.0f, yFor (b.gain + (rangeEnd ? b.range : 0.0f))) };
}

ScopeView::Hit ScopeView::hitAt (Point<float> p) const
{
    Hit best;
    float bestDistance = 18.0f;
    for (int i = 0; i < dyneq::numBands; ++i)
    {
        const float d = p.getDistanceFrom (node (i, false)) - (i == selected ? 4.0f : 0.0f);
        if (d < bestDistance) { bestDistance = d; best = { i, false }; }
    }
    if (best.band >= 0) return best;
    for (int i = 0; i < dyneq::numBands; ++i)
        if (std::abs (bands[(size_t) i].range) > 0.05f && p.getDistanceFrom (node (i, true)) < 12.0f) return { i, true };
    return best;
}

void ScopeView::mouseMove (const MouseEvent& e)
{
    const auto h = hitAt (e.position);
    setMouseCursor (h.band < 0 ? MouseCursor::NormalCursor : h.range ? MouseCursor::UpDownResizeCursor : MouseCursor::DraggingHandCursor);
}

void ScopeView::mouseDown (const MouseEvent& e)
{
    drag = hitAt (e.position);
    if (drag.band < 0) return;
    if (e.mods.isAltDown()) drag.range = true;
    if (onSelect) onSelect (drag.band);
    const auto& b = bands[(size_t) drag.band];
    grab = Point<float> (xFor (b.freq), yFor (b.gain + (drag.range ? b.range : 0.0f))) - e.position;
    if (drag.range) processor.param (drag.band, Proc::range).beginChangeGesture();
    else { processor.param (drag.band, Proc::freq).beginChangeGesture(); processor.param (drag.band, Proc::gain).beginChangeGesture(); }
}

void ScopeView::mouseDrag (const MouseEvent& e)
{
    if (drag.band < 0) return;
    const auto at = e.position + grab;
    if (drag.range)
    {
        auto v = dbAt (at.y) - bands[(size_t) drag.band].gain;
        setParam (processor.param (drag.band, Proc::range), std::abs (v) < 0.2 ? 0.0 : v);
    }
    else
    {
        auto v = dbAt (at.y);
        setParam (processor.param (drag.band, Proc::freq), jlimit (20.0, 20000.0, freqAt (at.x)));
        setParam (processor.param (drag.band, Proc::gain), std::abs (v) < 0.2 ? 0.0 : v);
    }
}

void ScopeView::mouseUp (const MouseEvent&)
{
    if (drag.band < 0) return;
    if (drag.range) processor.param (drag.band, Proc::range).endChangeGesture();
    else { processor.param (drag.band, Proc::freq).endChangeGesture(); processor.param (drag.band, Proc::gain).endChangeGesture(); }
    drag = {};
}

void ScopeView::mouseDoubleClick (const MouseEvent& e)
{
    const auto h = hitAt (e.position);
    if (h.band >= 0) setOnce (processor.param (h.band, h.range ? Proc::range : Proc::gain), 0.0);
}

void ScopeView::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    const auto h = hitAt (e.position);
    const int band = h.band >= 0 ? h.band : selected;
    auto& p = processor.param (band, Proc::width);
    setOnce (p, jlimit (0.1f, 12.0f, p.convertFrom0to1 (p.getValue()) * std::pow (2.0f, w.deltaY * 1.5f)));
}

void ScopeView::updateSpectrum()
{
    float chunk[2048];
    for (int n; (n = processor.readScope (chunk, 2048)) > 0;)
        for (int i = 0; i < n; ++i) { ring[(size_t) ringPos] = chunk[i]; ringPos = (ringPos + 1) % fftSize; }

    for (int i = 0; i < fftSize; ++i) work[(size_t) i] = ring[(size_t) ((ringPos + i) % fftSize)];
    window.multiplyWithWindowingTable (work.data(), (size_t) fftSize);
    fft.performFrequencyOnlyForwardTransform (work.data(), true);

    const double hzPerBin = processor.getRate() / fftSize;
    const int points = (int) spectrum.size(), lastBin = fftSize / 2 - 1;
    for (int i = 0; i < points; ++i)
    {
        const double f = 20.0 * std::pow (1000.0, (double) i / (points - 1)), next = f * std::pow (1000.0, 1.0 / (points - 1));
        const double pos = jlimit (0.0, (double) lastBin - 1.0, f / hzPerBin);
        const int bin = (int) pos;
        float m = work[(size_t) bin] + (float) (pos - bin) * (work[(size_t) bin + 1] - work[(size_t) bin]);
        for (int k = bin + 1; k <= jmin (lastBin, (int) (next / hzPerBin)); ++k) m = jmax (m, work[(size_t) k]);
        const double db = 20.0 * std::log10 (m * 4.0 / fftSize + 1.0e-9) + 3.5 * std::log2 (f / 1000.0);
        const float goal = f > processor.getRate() * 0.5 ? 0.0f : (float) jlimit (0.0, 1.0, (db + 84.0) / 78.0);
        auto& s = spectrum[(size_t) i];
        s += (goal > s ? 0.55f : 0.14f) * (goal - s);
    }
}

void ScopeView::refresh()
{
    for (int i = 0; i < dyneq::numBands; ++i)
    {
        bands[(size_t) i] = processor.bandSettings (i);
        auto& m = moved[(size_t) i];
        m += 0.5f * (processor.getMovement (i) - m);
        if (std::abs (m) < 0.005f) m = 0.0f;
    }
    updateSpectrum();
    repaint();
}

void ScopeView::paint (Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight();
    Path glass;
    glass.addRoundedRectangle (0.0f, 2.0f, w, h - 4.0f, 12.0f);
    g.reduceClipRegion (glass);

    Path spec;
    spec.startNewSubPath (0.0f, h);
    for (size_t i = 0; i < spectrum.size(); ++i) spec.lineTo (w * (float) i / (float) (spectrum.size() - 1), h - h * 0.8f * spectrum[i]);
    spec.lineTo (w, h);
    spec.closeSubPath();
    g.setColour (Colour (0x2478f0a5));
    g.fillPath (spec);

    auto trace = [&] (Path& p, double amount, bool live, bool backwards)
    {
        const int steps = 266;
        bool first = ! backwards;
        for (int i = 0; i <= steps; ++i)
        {
            const float x = w * (float) (backwards ? steps - i : i) / (float) steps;
            const float y = jlimit (-20.0f, h + 20.0f, yFor (curveDb (jmax (20.0, freqAt (x)), amount, live)));
            if (first) p.startNewSubPath (x, y); else p.lineTo (x, y);
            first = false;
        }
    };

    Path area, still, line;
    trace (area, 0.0, false, false);
    still = area;
    trace (area, 1.0, false, true);
    area.closeSubPath();
    trace (line, 0.0, true, false);

    g.setColour (Colour (0x4dffbe5a));
    g.fillPath (area);

    Path dashed;
    const float dashes[] { 5.0f, 5.0f };
    PathStrokeType (1.3f).createDashedStroke (dashed, still, dashes, 2);
    g.setColour (Colour (0x99c8ffd7));
    g.fillPath (dashed);

    for (auto [size, alpha] : { std::pair { 13.0f, 0.07f }, { 8.5f, 0.12f }, { 5.0f, 0.22f } })
    {
        g.setColour (Colour (0xff4dff96).withAlpha (alpha));
        g.strokePath (line, PathStrokeType (size, PathStrokeType::curved, PathStrokeType::rounded));
    }
    g.setColour (Colour (0xffb8ffcf));
    g.strokePath (line, PathStrokeType (2.6f, PathStrokeType::curved, PathStrokeType::rounded));

    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < dyneq::numBands; ++i)
        {
            const bool sel = i == selected;
            if (sel != (pass == 1)) continue;
            const auto& b = bands[(size_t) i];
            const auto c = node (i, false);
            const float alpha = b.on ? 1.0f : 0.4f;
            if (std::abs (b.range) > 0.05f)
            {
                const auto e = node (i, true);
                g.setColour (Colour (0xffe9dcb8).withAlpha (alpha));
                g.drawLine ({ c, e }, 2.0f);
                g.drawLine (e.x - 6.0f, e.y, e.x + 6.0f, e.y, 2.0f);
            }
            const float r = sel ? 13.0f : 10.5f;
            const auto fill = Colour (sel ? 0xffffb04a : 0xffe9dcb8);
            g.setColour (Colours::black.withAlpha (0.35f * alpha));
            g.fillEllipse (Rectangle<float> (r * 2 + 2, r * 2 + 2).withCentre (c.translated (0.0f, 1.5f)));
            g.setColour (b.on ? fill : fill.interpolatedWith (Colour (0xff0f2c1f), 0.6f));
            g.fillEllipse (Rectangle<float> (r * 2, r * 2).withCentre (c));
            if (sel) { g.setColour (fill.withAlpha (alpha)); g.drawEllipse (Rectangle<float> (34.0f, 34.0f).withCentre (c), 2.0f); }
            g.setColour (Colour (0xff1d1208));
            g.setFont (look.label (sel ? 13.0f : 11.0f));
            g.drawText (String (i + 1), Rectangle<float> (30.0f, 30.0f).withCentre (c), Justification::centred, false);
        }

    Path shine;
    shine.startNewSubPath (0.0f, 0.0f);
    shine.lineTo (w, 0.0f);
    shine.quadraticTo (390.0f, 70.0f, 0.0f, 130.0f);
    shine.closeSubPath();
    g.setGradientFill ({ Colours::white.withAlpha (0.15f), 0.0f, 0.0f, Colours::transparentWhite, 0.0f, 130.0f, false });
    g.fillPath (shine);
}

//==============================================================================
namespace
{
struct ClickListener final : MouseListener
{
    explicit ClickListener (std::function<void()> f) : callback (std::move (f)) {}
    void mouseDown (const MouseEvent&) override { callback(); }
    std::function<void()> callback;
};
}

void DynamicEqEditor::Panel::paintTitle (Graphics& g)
{
    const auto title = String (JucePlugin_Name).toUpperCase();
    const auto font = Font (FontOptions (look.josefin).withPointHeight (26.0f)).withExtraKerningFactor (0.19f);
    const int width = roundToInt (GlyphArrangement::getStringWidth (font, title));
    g.setColour (Colour (0xff3a2415));
    g.setFont (font);
    g.drawText (title, 94, 44, width + 8, 40, Justification::centredLeft, false);
    g.setColour (Colour (0xff7a5b3a));
    g.setFont (look.label (13.0f).withExtraKerningFactor (0.22f));
    g.drawText ("SIX BAND DYNAMIC EQ", 94 + width + 14, 45, 260, 40, Justification::centredLeft, false);
}

DynamicEqEditor::DynamicEqEditor (DynamicEqProcessor& p) : AudioProcessorEditor (p), processor (p), scope (p, look)
{
    addAndMakeVisible (panel);

    scope.setBounds (scopeArea);
    scope.onSelect = [this] (int b) { selectBand (b); };
    panel.addAndMakeVisible (scope);
    for (auto* m : { &moveMeter, &outputMeter }) { m->setInterceptsMouseClicks (false, false); panel.addAndMakeVisible (*m); }
    moveMeter.setBounds (moveArea);
    outputMeter.setBounds (outputArea);

    auto place = [this] (KeyButton& k, int x, int y, int w, int h) { k.setBounds (x - 3, y - 3, w + 6, h + 6); panel.addAndMakeVisible (k); };
    const char* const names[] { "LOW", "LOW MID", "MID", "PRESENCE", "HIGH", "AIR" };
    for (int i = 0; i < dyneq::numBands; ++i)
    {
        auto* k = bandKeys.add (new KeyButton (look, String (i + 1) + "  " + names[i]));
        place (*k, 146 + i * 100, 438, 92, 34);
        k->onClick = [this, i] { selectBand (i); };
    }
    place (bell, 772, 438, 58, 34);
    place (shelf, 834, 438, 58, 34);
    place (bandOn, 922, 438, 76, 34);
    place (soloKey, 1006, 438, 76, 34);
    place (resetKey, 934, 48, 64, 32);
    place (bypassKey, 1008, 48, 78, 32);

    bell.onClick = [this] { setOnce (processor.param (scope.selected, Proc::shelf), 0.0); };
    shelf.onClick = [this] { setOnce (processor.param (scope.selected, Proc::shelf), 1.0); };
    bandOn.onClick = [this] { auto& o = processor.param (scope.selected, Proc::on); setOnce (o, o.getValue() > 0.5f ? 0.0 : 1.0); };
    soloKey.onClick = [this] { processor.setSolo (processor.getSolo() >= 0 ? -1 : scope.selected); };
    resetKey.onClick = [this] { processor.setSolo (-1); processor.loadPreset (0); };
    bypassKey.onClick = [this] { auto& b = processor.bypass(); setOnce (b, b.getValue() > 0.5f ? 0.0 : 1.0); };

    presetName.setBounds (708, 48, 184, 32);
    presetName.setFont (look.label (14.0f));
    presetName.setColour (Label::textColourId, Colour (0xfff0c98a));
    presetName.setInterceptsMouseClicks (false, false);
    presetClick.setBounds (700, 48, 220, 32);
    presetClick.setMouseCursor (MouseCursor::PointingHandCursor);
    presetClick.setTitle ("Presets");
    presetListener = std::make_unique<ClickListener> ([this] { showPresets(); });
    presetClick.addMouseListener (presetListener.get(), false);
    panel.addAndMakeVisible (presetName);
    panel.addAndMakeVisible (presetClick);

    for (int i = 0; i < numKnobs; ++i)
    {
        const int cx = roundToInt (144.0f + (float) i * 127.4f);
        auto* k = knobs.add (new PointerKnob (i >= 3 && i <= 6));
        k->setBounds (Rectangle<int> (92, 92).withCentre ({ cx, 572 }));
        k->setTitle (knobNames[i]);
        panel.addAndMakeVisible (k);

        auto* v = values.add (new Label());
        v->setBounds (cx - 37, 628, 74, 24);
        v->setFont (look.label (13.0f));
        v->setJustificationType (Justification::centred);
        v->setBorderSize ({ 0, 0, 0, 0 });
        v->setEditable (true, true, false);
        v->setTitle (String (knobNames[i]) + " value");
        v->setColour (Label::textColourId, Colour (0xfff0c98a));
        v->setColour (Label::textWhenEditingColourId, Colour (0xfffff2dc));
        v->setColour (TextEditor::highlightColourId, Colour (0xffa8321e));
        v->setColour (Label::outlineWhenEditingColourId, Colour (0xffa8321e));
        v->onTextChange = [this, i]
        {
            auto* q = knobParams[(size_t) i];
            const auto text = values[i]->getText();
            if (text.containsAnyOf ("0123456789")) setOnce (*q, q->getNormalisableRange().snapToLegalValue (q->convertFrom0to1 (q->getValueForText (text))));
            values[i]->setText (q->getCurrentValueAsText(), dontSendNotification);
        };
        panel.addAndMakeVisible (v);
    }

    selectBand (jlimit (0, dyneq::numBands - 1, (int) processor.state.state.getProperty ("band", 3)));

    const float scale = jlimit (0.6f, 2.0f, (float) processor.state.state.getProperty ("scale", 0.85));
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) baseWidth / baseHeight);
    setResizeLimits (baseWidth * 6 / 10, baseHeight * 6 / 10, baseWidth * 2, baseHeight * 2);
    setSize (roundToInt ((float) baseWidth * scale), roundToInt ((float) baseHeight * scale));
    startTimerHz (30);
}

DynamicEqEditor::~DynamicEqEditor()
{
    // Solo is a listening aid, so it never stays on behind a closed window.
    processor.setSolo (-1);
    presetClick.removeMouseListener (presetListener.get());
}

void DynamicEqEditor::resized()
{
    const float s = (float) getWidth() / (float) baseWidth;
    panel.setTransform (AffineTransform::scale (s));
    panel.setBounds (0, 0, baseWidth, baseHeight);
    processor.state.state.setProperty ("scale", s, nullptr);
}

void DynamicEqEditor::selectBand (int band)
{
    if (! attachments.empty() && band == scope.selected) return;
    scope.selected = band;
    processor.state.state.setProperty ("band", band, nullptr);
    if (processor.getSolo() >= 0) processor.setSolo (band);

    attachments.clear();
    knobParams.clear();
    for (int i = 0; i < numKnobs; ++i)
    {
        auto& q = i < numKnobs - 1 ? processor.param (band, knobOrder[i]) : processor.output();
        values[i]->hideEditor (true);
        knobParams.push_back (&q);
        attachments.push_back (std::make_unique<SliderParameterAttachment> (q, *knobs[i]));
        knobs[i]->setDoubleClickReturnValue (true, q.convertFrom0to1 (q.getDefaultValue()));
    }
    refresh();
}

void DynamicEqEditor::refresh()
{
    const int band = scope.selected;
    for (int i = 0; i < bandKeys.size(); ++i) bandKeys[i]->setToggleState (i == band, dontSendNotification);
    const bool isShelf = processor.param (band, Proc::shelf).getValue() > 0.5f;
    bell.setToggleState (! isShelf, dontSendNotification);
    shelf.setToggleState (isShelf, dontSendNotification);
    bandOn.setToggleState (processor.param (band, Proc::on).getValue() > 0.5f, dontSendNotification);
    soloKey.setToggleState (processor.getSolo() == band, dontSendNotification);
    bypassKey.setToggleState (processor.bypass().getValue() > 0.5f, dontSendNotification);
    presetName.setText (processor.presetLabel(), dontSendNotification);

    for (int i = 0; i < values.size(); ++i)
        if (! values[i]->isBeingEdited())
            values[i]->setText (knobParams[(size_t) i]->getCurrentValueAsText(), dontSendNotification);

    moveMeter.moveTo ((processor.getMovement (band) + 12.0f) / 18.0f);

    // The output dial reads 0 at -18 dBFS, with the marks spaced as printed on it.
    const float vu = processor.getOutputRmsDb() + 3.0f + 18.0f, marks[] { -20, -10, -7, -3, 0, 2, 3 };
    float pos = vu <= marks[0] ? jmax (-0.04f, (vu - marks[0]) / 200.0f) : 1.04f;
    for (int i = 0; i < 6; ++i)
        if (vu > marks[i] && vu <= marks[i + 1]) pos = ((float) i + (vu - marks[i]) / (marks[i + 1] - marks[i])) / 6.0f;
    outputMeter.moveTo (pos);

    scope.refresh();
}

void DynamicEqEditor::showPresets()
{
    PopupMenu menu;
    const auto names = Proc::presetNames();
    const auto current = processor.presetLabel();
    for (int i = 0; i < names.size(); ++i) menu.addItem (i + 1, names[i], true, names[i] == current);
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (presetClick),
                        [safe = Component::SafePointer<DynamicEqEditor> (this)] (int choice)
                        { if (safe != nullptr && choice > 0) safe->processor.loadPreset (choice - 1); });
}
