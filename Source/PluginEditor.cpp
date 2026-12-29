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
// The panel is seen a little from below, so what stands higher shows a little further up.
constexpr float lean = 0.1944f;
const Rectangle<int> litRow { 84, 428, 1012, 56 }, litTop { 926, 40, 168, 46 }, ribRow { 90, 520, 1000, 98 };
constexpr int ribs = 22, ribSteps = 8;
Image picture (const char* data, int size) { return ImageFileFormat::loadFrom (data, (size_t) size); }
const char* const knobNames[] { "Freq", "Gain", "Width", "Threshold", "Range", "Attack", "Release", "Output" };

void setParam (RangedAudioParameter& p, double value) { p.setValueNotifyingHost (p.convertTo0to1 ((float) value)); }
void setOnce (RangedAudioParameter& p, double value) { p.beginChangeGesture(); setParam (p, value); p.endChangeGesture(); }
}

Look::Look()
    : background (picture (BinaryData::background_jpg, BinaryData::background_jpgSize)),
      litKeys (picture (BinaryData::keyslit_jpg, BinaryData::keyslit_jpgSize)),
      litTopKeys (picture (BinaryData::topkeyslit_jpg, BinaryData::topkeyslit_jpgSize)),
      ribs (picture (BinaryData::ribs_jpg, BinaryData::ribs_jpgSize)),
      oswald (Typeface::createSystemTypefaceFor (BinaryData::OswaldMedium_ttf, (size_t) BinaryData::OswaldMedium_ttfSize))
{
}

//==============================================================================
// Cuts this key's lit picture out of the row, softening towards the edge so its glow fades into the glass around it.
void KeyButton::placeAround (Rectangle<int> key)
{
    setBounds (key.getX() - 2, key.getY() - 6, key.getWidth() + 4, key.getHeight() + 9);
    const bool top = litTop.contains (key.getCentre());
    const auto area = getBounds() - (top ? litTop : litRow).getPosition();
    lit = (top ? look.litTopKeys : look.litKeys).getClippedImage (area * 2).convertedToFormat (Image::ARGB);
    const auto body = Rectangle<float> (2.0f, 6.0f, (float) key.getWidth(), (float) key.getHeight()).withTrimmedTop (-3.0f).withTrimmedBottom (2.0f);
    for (int y = 0; y < lit.getHeight(); ++y)
        for (int x = 0; x < lit.getWidth(); ++x)
        {
            const Point<float> p (((float) x + 0.5f) * 0.5f, ((float) y + 0.5f) * 0.5f);
            const auto away = p.getDistanceFrom (body.getConstrainedPoint (p));
            if (away > 0.0f) lit.multiplyAlphaAt (x, y, jlimit (0.0f, 1.0f, 1.0f - away / 2.6f));
        }
}

void KeyButton::paintButton (Graphics& g, bool over, bool down)
{
    if (getToggleState())
    {
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.drawImage (lit, getLocalBounds().toFloat());
    }
    if (! over && ! down) return;
    g.setColour (down ? Colours::black.withAlpha (0.16f) : Colours::white.withAlpha (getToggleState() ? 0.08f : 0.22f));
    g.fillRoundedRectangle (getLocalBounds().toFloat().withTrimmedLeft (2.0f).withTrimmedRight (2.0f).withTrimmedTop (2.6f).withTrimmedBottom (6.4f), 7.0f);
}

//==============================================================================
PointerKnob::PointerKnob (const Look& l, bool dynamicControl) : look (l), colour (dynamicControl ? 0xffffa46a : 0xfff8eed6)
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
    const float a = jmap ((float) valueToProportionOfLength (getValue()), MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f);
    const float turned = -a * (float) ribs / MathConstants<float>::twoPi;   // in ribs, the way the pictures were made
    const int step = roundToInt ((turned - std::floor (turned)) * (float) ribSteps) % ribSteps;
    const auto from = (getBounds() - ribRow.getPosition()) * 2;
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    g.drawImage (look.ribs, 0, 0, getWidth(), getHeight(), from.getX(), from.getY() + step * ribRow.getHeight() * 2, from.getWidth(), from.getHeight());

    // the pointer runs over the crown of the knob and down its shoulder
    Path p;
    bool first = true;
    for (auto [out, up] : { std::pair { 13.0f, 35.2f }, { 22.0f, 33.7f }, { 26.0f, 33.9f }, { 31.0f, 33.3f }, { 33.6f, 30.9f } })
    {
        const auto at = centre.getPointOnCircumference (out, a).translated (0.0f, -up * lean);
        if (first) p.startNewSubPath (at); else p.lineTo (at);
        first = false;
    }
    g.setColour (Colours::black.withAlpha (0.45f));
    g.strokePath (p, PathStrokeType (4.2f, PathStrokeType::curved, PathStrokeType::rounded), AffineTransform::translation (0.8f, 1.0f));
    g.setColour (isMouseOverOrDragging() ? colour.brighter (0.5f) : colour);
    g.strokePath (p, PathStrokeType (3.3f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (Colours::white.withAlpha (0.45f));
    g.strokePath (p, PathStrokeType (0.9f, PathStrokeType::curved, PathStrokeType::rounded), AffineTransform::translation (-0.6f, -0.6f));
}

//==============================================================================
void NeedleMeter::moveTo (float position)
{
    const float next = shown + 0.416f * (jlimit (-0.04f, 1.04f, position) - shown);
    if (std::abs (next - shown) < 0.0004f) return;
    shown = next;
    repaint();
}

void NeedleMeter::paint (Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight(), r = h * 0.86f;
    const Point<float> pivot { w * 0.5f, h * 1.18f };
    const float a = degreesToRadians ((shown - 0.5f) * 62.0f);
    // it comes out from behind the small cover at the bottom of the dial
    const float cover = (pivot.y - h + 8.0f) / std::cos (a);
    Line<float> needle { pivot.getPointOnCircumference (cover, a), pivot.getPointOnCircumference (r + 5.0f, a) };
    auto shadow = needle;
    shadow.applyTransform (AffineTransform::translation (6.0f, 2.5f));
    for (float width : { 6.0f, 3.5f }) { g.setColour (Colour (0xff3a1c06).withAlpha (0.10f)); g.drawLine (shadow, width); }
    needle.applyTransform (AffineTransform::translation (0.0f, -4.0f * lean));
    g.setColour (Colour (0xff170b05));
    g.drawLine (needle, 1.6f);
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

// Returns true once the picture of the spectrum has moved by enough to see.
bool ScopeView::updateSpectrum()
{
    float chunk[2048];
    bool fresh = false;
    for (int n; (n = processor.readScope (chunk, 2048)) > 0;)
    {
        fresh = true;
        for (int i = 0; i < n; ++i) { ring[(size_t) ringPos] = chunk[i]; ringPos = (ringPos + 1) % fftSize; }
    }
    if (! fresh && settled) return false;

    const double rate = processor.getRate();
    if (rate != tableRate)
    {
        tableRate = rate;
        const double hzPerBin = rate / fftSize;
        const int lastBin = fftSize / 2 - 1;
        for (int i = 0; i < points; ++i)
        {
            const double f = 20.0 * std::pow (1000.0, (double) i / (points - 1)), next = f * std::pow (1000.0, 1.0 / (points - 1));
            const double pos = jlimit (0.0, (double) lastBin - 1.0, f / hzPerBin);
            bin[(size_t) i] = (int) pos; binPart[(size_t) i] = (float) (pos - (int) pos);
            bin[(size_t) i + 1] = jmin (lastBin, (int) (next / hzPerBin));
            tilt[(size_t) i] = f > rate * 0.5 ? -1.0e6f : (float) (3.5 * std::log2 (f / 1000.0));
        }
    }

    float loudest = 0.0f;
    for (auto v : ring) loudest = jmax (loudest, std::abs (v));
    const bool sounding = loudest > 1.0e-6f;
    if (sounding)
    {
        for (int i = 0; i < fftSize; ++i) work[(size_t) i] = ring[(size_t) ((ringPos + i) % fftSize)];
        window.multiplyWithWindowingTable (work.data(), (size_t) fftSize);
        fft.performFrequencyOnlyForwardTransform (work.data(), true);
    }

    float change = 0.0f, travel = 0.0f;
    for (size_t i = 0; i < points; ++i)
    {
        float goal = 0.0f;
        if (sounding)
        {
            const auto b = (size_t) bin[i];
            float m = work[b] + binPart[i] * (work[b + 1] - work[b]);
            for (auto k = b + 1; k <= (size_t) bin[i + 1]; ++k) m = jmax (m, work[k]);
            goal = jlimit (0.0f, 1.0f, (20.0f * std::log10 (m * 4.0f / fftSize + 1.0e-9f) + tilt[i] + 84.0f) / 78.0f);
        }
        auto& s = spectrum[i];
        const float step = (goal > s ? 0.631f : 0.172f) * (goal - s);
        s += step;
        travel = jmax (travel, std::abs (step));
        change = jmax (change, std::abs (s - spectrumShown[i]));
    }
    settled = travel < 1.0e-5f;
    return change > 0.0008f;   // a fifth of a point on the screen
}

void ScopeView::refresh()
{
    for (int i = 0; i < dyneq::numBands; ++i)
    {
        const auto next = processor.bandSettings (i);
        auto& b = bands[(size_t) i];
        stillChanged = stillChanged || next.freq != b.freq || next.gain != b.gain || next.q != b.q || next.range != b.range || next.shelf != b.shelf || next.on != b.on;
        b = next;
        auto& m = moved[(size_t) i];
        m += 0.58f * (processor.getMovement (i) - m);
        if (std::abs (m) < 0.005f) m = 0.0f;
        liveChanged = liveChanged || (b.on && std::abs (m - movedShown[(size_t) i]) > 0.03f) || (m == 0.0f && movedShown[(size_t) i] != 0.0f);
    }
    const bool spectrumMoved = updateSpectrum();
    if (spectrumMoved || stillChanged || liveChanged) repaint();
}

void ScopeView::select (int band)
{
    selected = band; stillChanged = true; repaint();
}

void ScopeView::traceCurve (Path& p, double amount, bool isLive, bool backwards) const
{
    // Same sums as dyneq::responseDb, with everything that doesn't depend on the place along the curve worked out once per band.
    const float w = (float) getWidth(), h = (float) getHeight();
    const double rate = processor.getRate();
    constexpr int steps = 266;
    struct Shaped { dyneq::Shape shape; double t, A, q, r; };
    std::array<Shaped, dyneq::numBands> shaped;
    int count = 0;
    for (int i = 0; i < dyneq::numBands; ++i)
    {
        const auto& b = bands[(size_t) i];
        const double db = b.gain + (isLive ? (double) moved[(size_t) i] : b.range * amount);
        if (! b.on || std::abs (db) < 1.0e-6) continue;
        const double A = std::pow (10.0, db / 40.0);
        shaped[(size_t) count++] = { dyneq::shapeFor (i, b.shelf), std::tan (dyneq::pi * dyneq::limitFreq (b.freq, rate) / rate), A, b.q, std::sqrt (A) / b.q };
    }
    std::array<double, steps + 1> total;
    for (int i = 0; i <= steps; ++i)
    {
        const double f = jmax (20.0, freqAt (w * (float) i / (float) steps)), place = std::tan (dyneq::pi * std::min (f, rate * 0.499) / rate);
        double ratio = 1.0;
        for (int k = 0; k < count; ++k)
        {
            const auto& s = shaped[(size_t) k];
            const double x = place / s.t, x2 = x * x, A = s.A;
            double nr, ni, dr, di;
            if (s.shape == dyneq::Shape::bell)          { nr = dr = 1.0 - x2; ni = x * A / s.q; di = x / (A * s.q); }
            else if (s.shape == dyneq::Shape::lowShelf) { nr = A * (A - x2);       ni = A * x * s.r; dr = 1.0 - A * x2; di = x * s.r; }
            else                                        { nr = A * (1.0 - A * x2); ni = A * x * s.r; dr = A - x2; di = x * s.r; }
            ratio *= std::max (1.0e-20, nr * nr + ni * ni) / std::max (1.0e-20, dr * dr + di * di);
        }
        total[(size_t) i] = 10.0 * std::log10 (ratio);
    }
    bool first = ! backwards;
    for (int i = 0; i <= steps; ++i)
    {
        const int at = backwards ? steps - i : i;
        const float x = w * (float) at / (float) steps, y = jlimit (-20.0f, h + 20.0f, yFor (total[(size_t) at]));
        if (first) p.startNewSubPath (x, y); else p.lineTo (x, y);
        first = false;
    }
}

namespace
{
const PixelARGB* rowOf (const Image::BitmapData& d, int y) { return reinterpret_cast<const PixelARGB*> (d.getLinePointer (y)); }
PixelARGB* rowOf (Image::BitmapData& d, int y) { return reinterpret_cast<PixelARGB*> (d.getLinePointer (y)); }
}

inline void ScopeView::composePixel (int n, PixelARGB top)
{
    const auto i = (size_t) n;
    auto a = glass[i], b = glassLit[i];
    if (live[i].getAlpha() > 0) { a.blend (live[i]); b.blend (live[i]); }
    if (top.getAlpha() > 0) { a.blend (top); b.blend (top); }
    above[i] = a; below[i] = b;
}

// What changes only with the controls: the shaded range, the dashed line, the numbered dots and the light on the glass.
void ScopeView::drawStill()
{
    const int pw = frame.area.getWidth(), ph = frame.area.getHeight();
    const float w = (float) getWidth(), h = (float) getHeight();
    const auto size = (size_t) (pw * ph);
    const auto toPixels = frame.toPixels (*this);
    Path outline;
    outline.addRoundedRectangle (0.0f, 1.0f, w, h - 6.0f, 12.0f);   // the front of the glass frame hides the lowest few points

    const bool newSize = base.getWidth() != pw || base.getHeight() != ph;
    if (newSize)
    {
        base = Image (Image::ARGB, pw, ph, true);
        {
            Graphics g (base);
            g.addTransform (toPixels);
            g.addTransform (AffineTransform::translation (-getPosition().toFloat()));
            g.setImageResamplingQuality (Graphics::highResamplingQuality);
            g.drawImage (look.background, getParentComponent()->getLocalBounds().toFloat());
        }
        corners = Image (Image::ARGB, pw, ph, true);
        { Graphics g (corners); g.addTransform (toPixels); g.setColour (Colours::white); g.fillPath (outline); }
        under = Image (Image::ARGB, pw, ph, true); over = under.createCopy();
        for (auto* v : { &glass, &glassLit, &above, &below, &live }) v->assign (size, PixelARGB (0, 0, 0, 0));
        for (auto& f : finished) { f.image = Image (Image::ARGB, pw, ph, true); f.edge.assign ((size_t) pw, 0.0f); f.stale = {}; }
    }

    under.clear (under.getBounds()); over.clear (over.getBounds());
    {
        Graphics g (under);
        g.addTransform (toPixels);
        g.reduceClipRegion (outline);
        Path area, line;
        traceCurve (area, 0.0, false, false);
        line = area;
        traceCurve (area, 1.0, false, true);
        area.closeSubPath();
        g.setColour (Colour (0x4dffbe5a));
        g.fillPath (area);
        Path dashed;
        const float dashes[] { 5.0f, 5.0f };
        PathStrokeType (1.3f).createDashedStroke (dashed, line, dashes, 2);
        g.setColour (Colour (0x99c8ffd7));
        g.fillPath (dashed);
    }
    {
        Graphics g (over);
        g.addTransform (toPixels);
        g.reduceClipRegion (outline);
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
    }

    const Image::BitmapData b (base, Image::BitmapData::readOnly), u (under, Image::BitmapData::readOnly), c (corners, Image::BitmapData::readOnly);
    const auto lit = Colour (0x2478f0a5).getPixelARGB();
    for (int y = 0; y < ph; ++y)
    {
        const auto *from = rowOf (b, y), *tint = rowOf (u, y), *mask = rowOf (c, y);
        auto *plain = glass.data() + y * pw, *bright = glassLit.data() + y * pw;
        for (int x = 0; x < pw; ++x)
        {
            plain[x] = from[x]; bright[x] = from[x];
            if (mask[x].getAlpha() == 255) bright[x].blend (lit); else bright[x].blend (lit, mask[x].getAlpha());
            plain[x].blend (tint[x]); bright[x].blend (tint[x]);
        }
    }
    drawLive();
    const Image::BitmapData o (over, Image::BitmapData::readOnly);
    for (int y = 0; y < ph; ++y) { const auto* top = rowOf (o, y); for (int x = 0; x < pw; ++x) composePixel (y * pw + x, top[x]); }
    markStale ({ 0, ph });
    stillChanged = false;
}

// The glowing curve, which follows what the bands do to the sound.
void ScopeView::drawLive()
{
    const int pw = frame.area.getWidth(), ph = frame.area.getHeight();
    movedShown = moved;
    std::vector<Point<float>> at;
    Path p;
    traceCurve (p, 0.0, true, false);
    p.applyTransform (frame.toPixels (*this));
    for (Path::Iterator i (p); i.next();) at.push_back ({ i.x1, i.y1 });

    // the pixels of the last curve go back to what they were, column by column
    int first = ph, end = 0;
    std::vector<Range<int>> was ((size_t) pw);
    if (haveCurve)
        for (int x = 0; x < pw; ++x)
        {
            was[(size_t) x] = Range<int>::between (jmin (glow.top (x), core.top (x)), jmax (glow.bottom (x), core.bottom (x)));
            for (int y = was[(size_t) x].getStart(); y < was[(size_t) x].getEnd(); ++y) live[(size_t) (y * pw + x)] = PixelARGB (0, 0, 0, 0);
        }
    glow.setCurve (at, pw, ph); core.setCurve (at, pw, ph);
    for (auto line : { Trace::Line { 13.0f, 0.07f }, { 8.5f, 0.12f }, { 5.0f, 0.22f } }) glow.add (line, frame.scale);
    core.add ({ 2.6f, 1.0f }, frame.scale);
    haveCurve = true;

    const Image::BitmapData c (corners, Image::BitmapData::readOnly), o (over, Image::BitmapData::readOnly);
    std::vector<Range<int>> spans ((size_t) pw);
    for (int x = 0; x < pw; ++x)
    {
        const Range<int> now (glow.top (x), jmax (glow.top (x), glow.bottom (x))), old = was[(size_t) x];
        const auto span = old.isEmpty() ? now : now.isEmpty() ? old : now.getUnionWith (old);
        spans[(size_t) x] = span;
        if (! span.isEmpty()) { first = jmin (first, span.getStart()); end = jmax (end, span.getEnd()); }
    }
    for (int y = first; y < end; ++y)
    {
        const auto *mask = rowOf (c, y), *top = rowOf (o, y);
        const float *soft = glow.row (y), *line = core.row (y);
        const int n = y * pw;
        for (int x = 0; x < pw; ++x)
        {
            if (y < spans[(size_t) x].getStart() || y >= spans[(size_t) x].getEnd()) continue;
            if (soft[x] > 0.0f)
            {
                const float shown = (float) mask[x].getAlpha(), l = line[x] * shown, s = soft[x] * (shown - l);   // both 0 to 255
                const auto a = (uint8) (l + s + 0.5f);
                live[(size_t) (n + x)] = PixelARGB (a, (uint8) (l * (184.0f / 255.0f) + s * (77.0f / 255.0f) + 0.5f), a, (uint8) (l * (207.0f / 255.0f) + s * (150.0f / 255.0f) + 0.5f));
            }
            if (! stillChanged) composePixel (n + x, top[x]);
        }
    }
    liveChanged = false;
    if (! stillChanged && end > first) markStale ({ first, end });
}


void ScopeView::markStale (Range<int> lines)
{
    for (auto& f : finished) f.stale = f.stale.isEmpty() ? lines : f.stale.getUnionWith (lines);
}

void ScopeView::paint (Graphics& g)
{
    if (frame.fit (g, *this)) { stillChanged = true; base = {}; haveCurve = false; }
    const bool redraw = stillChanged || liveChanged || spectrumShown != spectrum;
    if (stillChanged) drawStill();
    else if (liveChanged) drawLive();

    const int pw = frame.area.getWidth(), ph = frame.area.getHeight();
    if (redraw)
    {
        current = 1 - current;   // the picture on the screen may still be in use, so the other one is filled
        auto& f = finished[(size_t) current];
        spectrumShown = spectrum;
        // the spectrum's upper edge in every pixel column, and the rows that differ from what this picture holds
        const auto back = frame.fromPixels (*this);
        const float h = (float) getHeight(), perPoint = (float) (points - 1) / (float) getWidth();
        const float bottom = h * frame.scale + (frame.toPixels (*this).getTranslationY()), tall = h * 0.8f * frame.scale;
        float changedTop = 1.0e9f, changedBottom = -1.0f;
        for (int x = 0; x < pw; ++x)
        {
            const float at = jlimit (0.0f, (float) points - 1.001f, (((float) x + 0.5f) * back.mat00 + back.mat02) * perPoint);
            const int i = (int) at;
            const float e = jlimit (0.0f, (float) ph, bottom - tall * (spectrum[(size_t) i] + (at - (float) i) * (spectrum[(size_t) i + 1] - spectrum[(size_t) i])));
            auto& was = f.edge[(size_t) x];
            if (e != was) { changedTop = jmin (changedTop, e, was); changedBottom = jmax (changedBottom, e, was); was = e; }
        }
        int first = f.stale.isEmpty() ? ph : f.stale.getStart(), end = f.stale.getEnd();
        if (changedBottom >= 0.0f) { first = jmin (first, (int) changedTop); end = jmax (end, jmin (ph, (int) changedBottom + 1)); }
        f.stale = {};
        if (end > first)
        {
            Image::BitmapData d (f.image, 0, first, pw, end - first, Image::BitmapData::readWrite);
            const float* edge = f.edge.data();
            for (int y = first; y < end; ++y)
            {
                auto* out = reinterpret_cast<uint32*> (d.getLinePointer (y - first));
                const auto *a = reinterpret_cast<const uint32*> (above.data() + y * pw), *b = reinterpret_cast<const uint32*> (below.data() + y * pw);
                const float line = (float) y + 0.5f;
                for (int x = 0; x < pw; ++x) out[x] = line < edge[x] ? a[x] : b[x];
            }
            for (int x = 0; x < pw; ++x)   // the edge itself, softened
            {
                const int y = (int) edge[x];
                if (y < first || y >= end) continue;
                auto v = above[(size_t) (y * pw + x)];
                v.tween (below[(size_t) (y * pw + x)], (uint32) (255.0f * (1.0f - (edge[x] - (float) y))));
                *reinterpret_cast<PixelARGB*> (d.getPixelPointer (x, y - first)) = v;
            }
        }
    }
    g.drawImageTransformed (finished[(size_t) current].image, frame.fromPixels (*this));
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

DynamicEqEditor::DynamicEqEditor (DynamicEqProcessor& p) : AudioProcessorEditor (p), processor (p), scope (p, look)
{
    addAndMakeVisible (panel);
    for (auto* c : std::initializer_list<Component*> { &still, &artwork }) c->setBounds (0, 0, baseWidth, baseHeight);
    panel.addAndMakeVisible (still);
    still.addAndMakeVisible (artwork);

    scope.setBounds (scopeArea);
    scope.onSelect = [this] (int b) { selectBand (b); };
    panel.addAndMakeVisible (scope);
    for (auto* m : { &moveMeter, &outputMeter }) { m->setInterceptsMouseClicks (false, false); panel.addAndMakeVisible (*m); }
    moveMeter.setBounds (moveArea);
    outputMeter.setBounds (outputArea);

    auto place = [this] (KeyButton& k, int x, int y, int w, int h) { k.placeAround ({ x, y, w, h }); still.addAndMakeVisible (k); };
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

    warmth.setGlowProperties (3.5f, Colour (0xffff9a3c).withAlpha (0.45f));
    presetName.setBounds (708, 46, 184, 32);
    presetName.setComponentEffect (&warmth);
    presetName.setFont (look.label (14.0f));
    presetName.setColour (Label::textColourId, Colour (0xffffc47c));
    presetName.setInterceptsMouseClicks (false, false);
    presetClick.setBounds (700, 48, 220, 32);
    presetClick.setMouseCursor (MouseCursor::PointingHandCursor);
    presetClick.setTitle ("Presets");
    presetListener = std::make_unique<ClickListener> ([this] { showPresets(); });
    presetClick.addMouseListener (presetListener.get(), false);
    still.addAndMakeVisible (presetName);
    still.addAndMakeVisible (presetClick);

    for (int i = 0; i < numKnobs; ++i)
    {
        const int cx = roundToInt (144.0f + (float) i * 127.4f);
        auto* k = knobs.add (new PointerKnob (look, i >= 3 && i <= 6));
        k->setBounds (Rectangle<int> (92, 92).withCentre ({ cx, 572 }));
        k->setTitle (knobNames[i]);
        still.addAndMakeVisible (k);

        auto* v = values.add (new Label());
        v->setBounds (cx - 37, 625, 74, 24);
        v->setFont (look.label (13.0f));
        v->setJustificationType (Justification::centred);
        v->setBorderSize ({ 0, 0, 0, 0 });
        v->setEditable (true, true, false);
        v->setTitle (String (knobNames[i]) + " value");
        v->setColour (Label::textColourId, Colour (0xffffc47c));
        v->setComponentEffect (&warmth);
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
        still.addAndMakeVisible (v);
    }

    selectBand (jlimit (0, dyneq::numBands - 1, (int) processor.state.state.getProperty ("band", 3)));

    const float scale = jlimit (0.6f, 2.0f, (float) processor.state.state.getProperty ("scale", 0.85));
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) baseWidth / baseHeight);
    setResizeLimits (baseWidth * 6 / 10, baseHeight * 6 / 10, baseWidth * 2, baseHeight * 2);
    setSize (roundToInt ((float) baseWidth * scale), roundToInt ((float) baseHeight * scale));
    refresh();
    startTimerHz (framesPerSecond);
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
    scope.select (band);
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
    showControls();
}

// True if any control has moved since the last look. Turning values into words is far slower than comparing them.
bool DynamicEqEditor::controlsMoved()
{
    const auto& all = processor.getParameters();
    bool moved = (int) lastValues.size() != all.size() || lastSolo != processor.getSolo() || lastPreset != (int) processor.state.state.getProperty ("preset", 0);
    lastValues.resize ((size_t) all.size());
    lastSolo = processor.getSolo(); lastPreset = processor.state.state.getProperty ("preset", 0);
    for (int i = 0; i < all.size(); ++i)
        if (const float v = all[i]->getValue(); v != lastValues[(size_t) i]) { lastValues[(size_t) i] = v; moved = true; }
    return moved;
}

void DynamicEqEditor::timerCallback()
{
    if (isShowing()) refresh();
}

void DynamicEqEditor::refresh()
{
    if (controlsMoved()) showControls();
    const int band = scope.selected;
    moveMeter.moveTo ((processor.getMovement (band) + 12.0f) / 18.0f);

    // The output dial reads 0 at -18 dBFS, with the marks spaced as printed on it.
    const float vu = processor.getOutputRmsDb() + 3.0f + 18.0f, marks[] { -20, -10, -7, -3, 0, 2, 3 };
    float pos = vu <= marks[0] ? jmax (-0.04f, (vu - marks[0]) / 200.0f) : 1.04f;
    for (int i = 0; i < 6; ++i)
        if (vu > marks[i] && vu <= marks[i + 1]) pos = ((float) i + (vu - marks[i]) / (marks[i + 1] - marks[i])) / 6.0f;
    outputMeter.moveTo (pos);

    scope.refresh();
}

void DynamicEqEditor::showControls()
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
