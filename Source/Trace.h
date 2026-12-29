#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <cmath>
#include <vector>

// Draws a glowing curve straight into pixels. The curve only ever moves from left to right, so each soft line is worked
// out as one upright strip per pixel column. That takes a small part of the time a stroked path does, and looks the same.
class Trace
{
public:
    struct Line { float width, alpha; };

    // Points in pixels, left to right.
    void setCurve (const std::vector<juce::Point<float>>& points, int widthPx, int heightPx)
    {
        if (columns != widthPx || rows != heightPx)
        {
            columns = widthPx; rows = heightPx;
            cover.assign ((size_t) (columns * rows), 0.0f);
            from.assign ((size_t) columns, 0); to = from;
        }
        for (int c = 0; c < columns; ++c)   // wipe the last curve, and only that
        {
            float* at = cover.data() + from[(size_t) c] * columns + c;
            for (int y = from[(size_t) c]; y < to[(size_t) c]; ++y, at += columns) *at = 0.0f;
            from[(size_t) c] = rows; to[(size_t) c] = 0;
        }
        const int cells = columns * fine;
        low.assign ((size_t) cells, 1.0e9f); high.assign ((size_t) cells, -1.0e9f);
        for (size_t i = 1; i < points.size(); ++i)
        {
            const auto a = points[i - 1], b = points[i];
            const float x0 = a.x * (float) fine, x1 = b.x * (float) fine, slope = x1 > x0 ? (b.y - a.y) / (x1 - x0) : 0.0f;
            const int k0 = juce::jlimit (0, cells - 1, (int) std::floor (x0)), k1 = juce::jlimit (0, cells - 1, (int) std::floor (x1));
            for (int k = k0; k <= k1; ++k)
            {
                const float ya = k == k0 ? a.y : a.y + slope * ((float) k - x0), yb = k == k1 ? b.y : a.y + slope * ((float) (k + 1) - x0);
                low[(size_t) k] = juce::jmin (low[(size_t) k], ya, yb); high[(size_t) k] = juce::jmax (high[(size_t) k], ya, yb);
            }
        }
        roughLow.assign ((size_t) columns, 1.0e9f); roughHigh.assign ((size_t) columns, -1.0e9f);
        for (int k = 0; k < cells; ++k)
        {
            const auto c = (size_t) (k / fine);
            roughLow[c] = juce::jmin (roughLow[c], low[(size_t) k]); roughHigh[c] = juce::jmax (roughHigh[c], high[(size_t) k]);
        }
    }

    // Lays a line over what is already there. row() holds the result, 0 to 1.
    void add (Line line, float scale)
    {
        const float half = line.width * scale * 0.5f;
        const bool wide = half > 3.0f;   // the edge of a wide soft line is too faint to need the fine cells
        const int per = wide ? 1 : fine;
        const auto& lo = wide ? roughLow : low; const auto& hi = wide ? roughHigh : high;
        const int cells = columns * per, reach = (int) (half * (float) per);
        padLow.assign ((size_t) (cells + 2 * reach), 1.0e9f); padHigh.assign ((size_t) (cells + 2 * reach), -1.0e9f);
        std::copy (lo.begin(), lo.end(), padLow.begin() + reach); std::copy (hi.begin(), hi.end(), padHigh.begin() + reach);
        outLow.assign ((size_t) cells, 1.0e9f); outHigh.assign ((size_t) cells, -1.0e9f);
        for (int d = 0; d <= 2 * reach; ++d)
        {
            const float x = (float) (d - reach) / (float) per, e = std::sqrt (juce::jmax (0.0f, half * half - x * x));
            const float* a = padLow.data() + d; const float* b = padHigh.data() + d; float* p = outLow.data(); float* q = outHigh.data();
            for (int k = 0; k < cells; ++k) { p[k] = std::min (p[k], a[k] - e); q[k] = std::max (q[k], b[k] + e); }
        }

        const float part = 1.0f / (float) per;
        steps.assign ((size_t) rows + 3, 0.0f);
        for (int c = 0; c < columns; ++c)
        {
            int y0 = rows, y1 = 0;
            for (int k = c * per; k < (c + 1) * per; ++k)
            {
                const float a = juce::jlimit (0.0f, (float) rows, outLow[(size_t) k]), b = juce::jlimit (0.0f, (float) rows, outHigh[(size_t) k]);
                if (b <= a) continue;
                const int ia = (int) a, ib = (int) b; const float fa = a - (float) ia, fb = b - (float) ib;
                steps[(size_t) ia] += (1.0f - fa) * part; steps[(size_t) ia + 1] += fa * part; steps[(size_t) ib] -= (1.0f - fb) * part; steps[(size_t) ib + 1] -= fb * part;
                y0 = juce::jmin (y0, ia); y1 = juce::jmax (y1, ib + 1);
            }
            if (y1 <= y0) continue;
            float sum = 0.0f, *here = cover.data() + y0 * columns + c;
            const int end = juce::jmin (rows, y1);
            for (int y = y0; y < end; ++y, here += columns) { sum += steps[(size_t) y]; *here += line.alpha * juce::jlimit (0.0f, 1.0f, sum) * (1.0f - *here); }
            std::fill (steps.begin() + y0, steps.begin() + y1 + 1, 0.0f);
            from[(size_t) c] = juce::jmin (from[(size_t) c], y0); to[(size_t) c] = juce::jmax (to[(size_t) c], end);
        }
    }

    const float* row (int y) const { return cover.data() + y * columns; }
    int top (int column) const { return from[(size_t) column]; }        // the rows of a column that hold anything
    int bottom (int column) const { return to[(size_t) column]; }

private:
    static constexpr int fine = 4;   // cells to a pixel, for smooth steep parts
    int columns = 0, rows = 0;
    std::vector<int> from, to;
    std::vector<float> low, high, roughLow, roughHigh, cover, padLow, padHigh, outLow, outHigh, steps;
};

// The whole screen pixels a component covers, so that a picture made for it lands on them exactly and is only copied.
struct PixelFrame
{
    juce::Rectangle<int> area;
    float scale = 0.0f;

    bool fit (juce::Graphics& g, const juce::Component& c)   // true if something changed
    {
        const float s = g.getInternalContext().getPhysicalPixelScaleFactor();
        const auto a = (c.getBounds().toFloat() * s).getSmallestIntegerContainer();
        if (a == area && s == scale) return false;
        area = a; scale = s; return true;
    }
    // from the component's own coordinates to the picture's pixels
    juce::AffineTransform toPixels (const juce::Component& c) const { return juce::AffineTransform::translation (c.getPosition().toFloat()).scaled (scale).translated (-(float) area.getX(), -(float) area.getY()); }
    juce::AffineTransform fromPixels (const juce::Component& c) const { return toPixels (c).inverted(); }
};
