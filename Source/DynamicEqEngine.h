#pragma once
// Six band dynamic EQ. Plain C++, no framework, so it can be tested on its own.
// Each band listens to its own part of the input. When that part gets louder than
// the band's threshold, the band's gain moves toward "gain + range".

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace dyneq
{
constexpr int numBands = 6;
constexpr double pi = 3.14159265358979323846;

enum class Shape { bell, lowShelf, highShelf };

// Bands 1 to 3 shelve the lows and bands 4 to 6 shelve the highs.
inline Shape shapeFor (int band, bool shelf)
{
    return ! shelf ? Shape::bell : (band < numBands / 2 ? Shape::lowShelf : Shape::highShelf);
}

struct BandSettings
{
    float freq = 1000.0f, gain = 0.0f, q = 0.8f, threshold = -24.0f, range = 0.0f, attackMs = 10.0f, releaseMs = 150.0f;
    bool shelf = false, on = true;
};

struct Settings
{
    std::array<BandSettings, numBands> bands;
    float outputDb = 0.0f;
    bool bypass = false;
    int solo = -1;
};

inline double limitFreq (double f, double sampleRate) { return std::clamp (f, 10.0, sampleRate * 0.48); }

// How far the gain moves for a level this many dB over the threshold. It starts at
// a 4:1 slope through a soft knee and settles smoothly at the full range.
inline double movement (double overDb, double rangeDb)
{
    const double size = std::abs (rangeDb), knee = 6.0;
    if (size < 1.0e-4) return 0.0;
    double over = overDb;
    if (over <= -knee * 0.5) return 0.0;
    if (over < knee * 0.5) over = (over + knee * 0.5) * (over + knee * 0.5) / (2.0 * knee);
    return std::copysign (size * (1.0 - std::exp (-0.75 * over / size)), rangeDb);
}

// State variable filter that stays stable while its settings move.
struct Coefs
{
    double a1 = 1, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0;

    void setSolver (double g, double k) { a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2; }

    void set (Shape shape, double t, double q, double db)
    {
        const double A = std::pow (10.0, db / 40.0);
        if (shape == Shape::bell)
        {
            const double k = 1.0 / (q * A);
            setSolver (t, k); m0 = 1; m1 = k * (A * A - 1.0); m2 = 0;
        }
        else if (shape == Shape::lowShelf)
        {
            const double k = 1.0 / q;
            setSolver (t / std::sqrt (A), k); m0 = 1; m1 = k * (A - 1.0); m2 = A * A - 1.0;
        }
        else
        {
            const double k = 1.0 / q;
            setSolver (t * std::sqrt (A), k); m0 = A * A; m1 = k * (1.0 - A) * A; m2 = 1.0 - A * A;
        }
    }
};

struct State
{
    double s1 = 0, s2 = 0, v1 = 0, v2 = 0;

    void tick (const Coefs& c, double x)
    {
        const double v3 = x - s2;
        v1 = c.a1 * s1 + c.a2 * v3;
        v2 = s2 + c.a2 * s1 + c.a3 * v3;
        s1 = 2.0 * v1 - s1;
        s2 = 2.0 * v2 - s2;
    }
};

// Gain in dB of one band at a frequency, matching what the filter above does.
inline double responseDb (Shape shape, double freq, double q, double db, double atFreq, double sampleRate)
{
    if (std::abs (db) < 1.0e-6) return 0.0;
    const double t = std::tan (pi * limitFreq (freq, sampleRate) / sampleRate);
    const double w = std::tan (pi * std::min (atFreq, sampleRate * 0.499) / sampleRate) / t;
    const double A = std::pow (10.0, db / 40.0), w2 = w * w;
    double nr, ni, dr, di;
    if (shape == Shape::bell)          { nr = dr = 1.0 - w2; ni = w * A / q; di = w / (A * q); }
    else
    {
        const double r = std::sqrt (A) / q;
        if (shape == Shape::lowShelf)  { nr = A * (A - w2);       ni = A * w * r; dr = 1.0 - A * w2; di = w * r; }
        else                           { nr = A * (1.0 - A * w2); ni = A * w * r; dr = A - w2; di = w * r; }
    }
    return 10.0 * std::log10 (std::max (1.0e-20, nr * nr + ni * ni) / std::max (1.0e-20, dr * dr + di * di));
}

class Engine
{
public:
    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        controlStep = sampleRate <= 50000.0 ? 1 : sampleRate <= 100000.0 ? 2 : 4;
        controlRate = sampleRate / controlStep;
        glide = coef (12.0);
        fade = coef (6.0);
        reset();
    }

    void reset()
    {
        for (auto& b : bands) b = Band {};
        snap = true;
        counter = 0;
        for (auto& m : movementDb) m.store (0.0f);
    }

    void setSettings (const Settings& s) { target = s; }

    // Gain change each band is making right now, in dB. Safe to read from the window.
    float getMovement (int band) const { return movementDb[(size_t) band].load (std::memory_order_relaxed); }

    void process (float* left, float* right, int numSamples)
    {
        if (snap) snapToTarget();

        for (auto& b : bands) b.prepareTimes (*this);

        for (int n = 0; n < numSamples; ++n)
        {
            const double dryL = std::isfinite (left[n]) ? (double) left[n] : 0.0;
            const double dryR = right != nullptr ? (std::isfinite (right[n]) ? (double) right[n] : 0.0) : dryL;

            const bool control = counter == 0;
            if (++counter >= controlStep) counter = 0;

            if (control) updateShared();

            double l = dryL, r = dryR, soloL = 0.0, soloR = 0.0;

            for (int i = 0; i < numBands; ++i)
            {
                auto& b = bands[(size_t) i];
                if (control) b.updateFilter (*this, i);

                // The band's own part of the untouched input drives its movement.
                b.detL.tick (b.detector, dryL);
                double pickL = b.pick (b.detL, dryL), pickR = pickL;
                if (right != nullptr) { b.detR.tick (b.detector, dryR); pickR = b.pick (b.detR, dryR); }
                b.power += b.powerCoef * (std::max (pickL * pickL, pickR * pickR) - b.power);
                if (b.soloAmount > 0.0) { soloL += pickL * b.soloAmount; soloR += pickR * b.soloAmount; }

                b.eqL.tick (b.filter, l);
                l = b.filter.m0 * l + b.filter.m1 * b.eqL.v1 + b.filter.m2 * b.eqL.v2;
                if (right != nullptr)
                {
                    b.eqR.tick (b.filter, r);
                    r = b.filter.m0 * r + b.filter.m1 * b.eqR.v1 + b.filter.m2 * b.eqR.v2;
                }
            }

            const double eqAmount = 1.0 - soloMix;
            l = (l * eqAmount + soloL) * outputGain;
            r = (r * eqAmount + soloR) * outputGain;

            left[n] = (float) (dryL + (l - dryL) * wet);
            if (right != nullptr) right[n] = (float) (dryR + (r - dryR) * wet);
        }

        for (int i = 0; i < numBands; ++i)
            movementDb[(size_t) i].store ((float) (bands[(size_t) i].moved * bands[(size_t) i].amount), std::memory_order_relaxed);
    }

private:
    struct Band
    {
        double logFreq = 0, gain = 0, logQ = 0, amount = 0, moved = 0, power = 0, soloAmount = 0, threshold = -24, range = 0;
        double t = 0, q = 1, appliedDb = 1.0e9, powerCoef = 0.01, attack = 0.1, release = 0.01;
        Shape shape = Shape::bell;
        bool dirty = true;
        Coefs filter, detector;
        State eqL, eqR, detL, detR;

        double pick (const State& s, double x) const
        {
            if (shape == Shape::bell) return s.v1 / q;
            if (shape == Shape::lowShelf) return s.v2;
            return x - s.v1 * 1.4142135623730951 - s.v2;
        }

        void prepareTimes (const Engine& e)
        {
            const auto& w = e.target.bands[(size_t) (this - e.bands.data())];
            attack = e.coef (w.attackMs);
            release = e.coef (w.releaseMs);
        }

        void updateFilter (const Engine& e, int index)
        {
            const auto& w = e.target.bands[(size_t) index];
            const Shape wanted = shapeFor (index, w.shelf);

            // A change of shape fades the band out, switches while it is silent, and fades back.
            approach (amount, w.on && wanted == shape ? 1.0 : 0.0, e.fade);
            if (wanted != shape && amount == 0.0) { shape = wanted; dirty = true; }

            dirty |= approach (logFreq, std::log (limitFreq (w.freq, e.sampleRate)), e.glide);
            dirty |= approach (logQ, std::log ((double) w.q), e.glide);
            approach (gain, w.gain, e.glide);
            approach (threshold, w.threshold, e.glide);
            approach (range, w.range, e.glide);
            approach (soloAmount, e.target.solo == index ? 1.0 : 0.0, e.fade);

            if (dirty) updateTuning (e);

            double wantMove = 0.0;
            if (range != 0.0)
                wantMove = movement (10.0 * std::log10 (2.0 * power + 1.0e-20) - threshold, range);
            moved += (std::abs (wantMove) > std::abs (moved) ? attack : release) * (wantMove - moved);
            if (std::abs (moved) < 1.0e-6 && wantMove == 0.0) moved = 0.0;

            const double db = (gain + moved) * amount;
            if (dirty || db != appliedDb) { filter.set (shape, t, q, db); appliedDb = db; }
            dirty = false;
        }

        void updateTuning (const Engine& e)
        {
            const double f = std::exp (logFreq);
            t = std::tan (pi * f / e.sampleRate);
            q = std::exp (logQ);
            detector.setSolver (t, shape == Shape::bell ? 1.0 / q : 1.4142135623730951);
            // Average over about a cycle and a half so low notes don't wobble the gain.
            const double ms = std::clamp (1500.0 / f, 0.4, 20.0);
            powerCoef = 1.0 - std::exp (-1000.0 / (ms * e.sampleRate));
        }
    };

    static bool approach (double& value, double goal, double c)
    {
        if (value == goal) return false;
        value += c * (goal - value);
        if (std::abs (goal - value) < 1.0e-5) value = goal;
        return true;
    }

    double coef (double ms) const { return 1.0 - std::exp (-1000.0 / (std::max (0.05, ms) * controlRate)); }

    void updateShared()
    {
        approach (outputDb, target.outputDb, glide);
        if (outputDb != outputDbApplied) { outputDbApplied = outputDb; outputGain = std::pow (10.0, outputDb / 20.0); }
        approach (wet, target.bypass ? 0.0 : 1.0, fade);
        approach (soloMix, target.solo >= 0 ? 1.0 : 0.0, fade);
    }

    void snapToTarget()
    {
        snap = false;
        outputDb = target.outputDb; wet = target.bypass ? 0.0 : 1.0; soloMix = target.solo >= 0 ? 1.0 : 0.0;
        for (int i = 0; i < numBands; ++i)
        {
            auto& b = bands[(size_t) i];
            const auto& w = target.bands[(size_t) i];
            b.logFreq = std::log (limitFreq (w.freq, sampleRate)); b.logQ = std::log ((double) w.q);
            b.gain = w.gain; b.threshold = w.threshold; b.range = w.range; b.amount = w.on ? 1.0 : 0.0;
            b.soloAmount = target.solo == i ? 1.0 : 0.0; b.shape = shapeFor (i, w.shelf); b.dirty = true;
        }
    }

    double sampleRate = 48000, controlRate = 48000, glide = 0.01, fade = 0.01;
    double outputDb = 0, outputDbApplied = 1.0e9, outputGain = 1, wet = 1, soloMix = 0;
    int controlStep = 1, counter = 0;
    bool snap = true;
    Settings target;
    std::array<Band, numBands> bands;
    std::array<std::atomic<float>, numBands> movementDb {};
};
} // namespace dyneq
