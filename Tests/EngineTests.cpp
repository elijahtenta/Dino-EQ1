// Offline checks of the sound engine with real numbers.
#include "../Source/DynamicEqEngine.h"
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>
using namespace dyneq;
static int failures = 0;
static void check (bool ok, const char* what, double got, double limit)
{
    std::printf ("%s  %-66s %.5g (limit %.5g)\n", ok ? "PASS" : "FAIL", what, got, limit);
    if (! ok) ++failures;
}
using Vec = std::vector<float>;
static Vec sine (double f, double db, double sr, double secs)
{
    Vec v ((size_t) (sr * secs)); const double a = std::pow (10.0, db / 20.0);
    for (size_t i = 0; i < v.size(); ++i) v[i] = (float) (a * std::sin (2 * pi * f * (double) i / sr));
    return v;
}
static double levelAt (const Vec& v, double f, double sr, size_t from, size_t to)
{
    double c = 0, s = 0, wsum = 0;
    for (size_t i = from; i < to; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * pi * (double) (i - from) / (double) (to - from)); const double p = 2 * pi * f * (double) i / sr; c += w * v[i] * std::cos (p); s += w * v[i] * std::sin (p); wsum += w; }
    return 20 * std::log10 (2 * std::sqrt (c * c + s * s) / wsum + 1e-20);
}
static void run (Engine& e, Vec& l, Vec* r, int block) { for (size_t i = 0; i < l.size(); i += (size_t) block) e.process (l.data() + i, r ? r->data() + i : nullptr, (int) std::min ((size_t) block, l.size() - i)); }
static Settings flat() { Settings s; const float f[] { 85, 260, 900, 3200, 7200, 11500 }; for (int i = 0; i < 6; ++i) { s.bands[(size_t) i].freq = f[i]; } return s; }

int main()
{
    const double rates[] { 44100, 48000, 88200, 96000, 192000 };
    // 1. Flat settings leave audio untouched.
    for (double sr : rates) { Engine e; e.prepare (sr); e.setSettings (flat()); Vec v (20000), o; std::mt19937 g (1); std::uniform_real_distribution<float> d (-1, 1); for (auto& x : v) x = d (g); o = v; run (e, v, nullptr, 256); double m = 0; for (size_t i = 0; i < v.size(); ++i) m = std::max (m, (double) std::abs (v[i] - o[i])); char t[90]; std::snprintf (t, 90, "flat settings change nothing at %.0f Hz (largest difference)", sr); check (m < 1e-6, t, m, 1e-6); }
    // 2. Fixed gain matches the drawn curve for every shape and sample rate.
    for (double sr : rates) { double worst = 0; for (int band : { 0, 2, 3, 5 }) for (bool shelf : { false, true }) for (double g : { -12.0, 9.0 }) for (double q : { 0.5, 0.71, 4.0 }) for (double f : { 40.0, 300.0, 1000.0, 2500.0, 9000.0, 16000.0 }) {
        Engine e; e.prepare (sr); auto s = flat(); auto& b = s.bands[(size_t) band]; b.freq = 1000; b.gain = (float) g; b.q = (float) q; b.shelf = shelf; e.setSettings (s); auto v = sine (f, -20, sr, 0.6); run (e, v, nullptr, 512);
        worst = std::max (worst, std::abs (levelAt (v, f, sr, v.size() / 2, v.size()) + 20 - responseDb (shapeFor (band, shelf), 1000, q, g, f, sr))); }
        char t[90]; std::snprintf (t, 90, "sound matches the drawn curve at %.0f Hz (worst dB error)", sr); check (worst < 0.05, t, worst, 0.05); }
    // 3. Movement follows level, both directions, in every band and rate.
    for (double sr : rates) { double worst = 0; for (int band = 0; band < 6; ++band) for (float range : { -8.0f, 6.0f }) for (double lev : { -50.0, -30.0, -24.0, -18.0, -12.0, -3.0 }) {
        Engine e; e.prepare (sr); auto s = flat(); auto& b = s.bands[(size_t) band]; b.range = range; b.q = 1; e.setSettings (s); auto v = sine (b.freq, lev, sr, 1.5); run (e, v, nullptr, 512);
        worst = std::max (worst, std::abs (levelAt (v, b.freq, sr, v.size() * 2 / 3, v.size()) - lev - movement (lev + 24, range))); }
        char t[90]; std::snprintf (t, 90, "band gain follows its level as designed at %.0f Hz (worst dB error)", sr); check (worst < 0.15, t, worst, 0.15); }
    std::printf ("\n  3.2 kHz band, threshold -24, range -8:\n   level in   gain change\n");
    for (double lev = -36; lev <= 0; lev += 6) { Engine e; e.prepare (48000); auto s = flat(); s.bands[3].range = -8; e.setSettings (s); auto v = sine (3200, lev, 48000, 1.5); run (e, v, nullptr, 512); std::printf ("   %6.0f dB  %7.2f dB\n", lev, levelAt (v, 3200, 48000, 48000, v.size()) - lev); }
    std::printf ("\n");
    // 4. A loud bass note does not trigger the 3.2 kHz band.
    { Engine e; e.prepare (48000); auto s = flat(); s.bands[3].range = -12; s.bands[3].q = 2; e.setSettings (s); auto v = sine (100, -3, 48000, 1); run (e, v, nullptr, 256); check (std::abs (e.getMovement (3)) < 0.1, "loud 100 Hz leaves the 3.2 kHz band still (dB moved)", e.getMovement (3), 0.1); }
    // 5. Attack and release times: 63% points.
    for (double sr : { 44100.0, 96000.0 }) for (float ms : { 20.0f, 100.0f }) { Engine e; e.prepare (sr); auto s = flat(); auto& b = s.bands[3]; b.range = -10; b.attackMs = ms; b.releaseMs = ms * 3; e.setSettings (s); auto v = sine (3200, -4, sr, 2.0), q = Vec ((size_t) (sr * 2), 0.0f); const double full = std::abs (movement (20, -10)); double ta = 0, tr = 0; for (size_t i = 0; i < v.size(); ++i) { e.process (&v[i], nullptr, 1); if (ta == 0 && std::abs (e.getMovement (3)) > 0.632 * full) ta = 1000 * (double) i / sr; } for (size_t i = 0; i < q.size(); ++i) { e.process (&q[i], nullptr, 1); if (tr == 0 && std::abs (e.getMovement (3)) < 0.368 * full) tr = 1000 * (double) i / sr; }
        char t[90]; std::snprintf (t, 90, "attack %.0f ms at %.0f Hz (measured ms)", ms, sr); check (std::abs (ta - ms) < 3, t, ta, ms); std::snprintf (t, 90, "release %.0f ms at %.0f Hz (measured ms)", ms * 3, sr); check (std::abs (tr - ms * 3) < 6, t, tr, ms * 3); }
    // 6. Block size makes no difference.
    { auto make = [] (int block) { Engine e; e.prepare (48000); auto s = flat(); for (auto& b : s.bands) { b.range = -9; b.gain = 3; } e.setSettings (s); Vec l (48000), r (48000); std::mt19937 g (3); std::normal_distribution<float> d (0, .2f); for (size_t i = 0; i < l.size(); ++i) { l[i] = d (g); r[i] = d (g); } run (e, l, &r, block); l.insert (l.end(), r.begin(), r.end()); return l; }; auto ref = make (512); double m = 0; for (int b : { 1, 16, 37, 64, 441, 1024, 4096 }) { auto o = make (b); for (size_t i = 0; i < o.size(); ++i) m = std::max (m, (double) std::abs (o[i] - ref[i])); } check (m == 0, "block sizes 1 to 4096 give identical audio (largest difference)", m, 0); }
    // 7. Sudden control changes make no clicks. A click shows up as energy far from a
    //    pure 200 Hz tone, compared with an unsmoothed jump of the same size.
    { auto highEnergy = [] (const Vec& v) { double m = 0; for (size_t i = 4000; i + 3 < v.size(); ++i) m = std::max (m, std::abs ((double) v[i + 3] - 3.0 * v[i + 2] + 3.0 * v[i + 1] - v[i])); return m; };
      auto base = sine (200, -6, 48000, 1); auto hard = base; for (size_t i = 24060; i < hard.size(); ++i) hard[i] *= 4.0f; const double click = highEnergy (hard);
      struct Case { const char* name; void (*change) (Settings&); };
      const Case cases[] { { "gain +12", [] (Settings& s) { s.bands[1].gain = 12; } }, { "freq 260 to 2000", [] (Settings& s) { s.bands[1].freq = 2000; } }, { "width 0.8 to 10", [] (Settings& s) { s.bands[1].q = 10; } }, { "output +12", [] (Settings& s) { s.outputDb = 12; } }, { "bypass", [] (Settings& s) { s.bypass = true; } }, { "band off", [] (Settings& s) { s.bands[1].on = false; } }, { "bell to shelf", [] (Settings& s) { s.bands[1].shelf = true; } }, { "solo", [] (Settings& s) { s.solo = 1; } }, { "range 0 to -12", [] (Settings& s) { s.bands[1].range = -12; } } };
      for (auto& c : cases) { Engine e; e.prepare (48000); auto s = flat(); s.bands[1].gain = 6; e.setSettings (s); auto v = base; e.process (v.data(), nullptr, 24060); c.change (s); e.setSettings (s); e.process (v.data() + 24060, nullptr, (int) v.size() - 24060); const double r = 20 * std::log10 (highEnergy (v) / click); char t[90]; std::snprintf (t, 90, "no click on %s (dB against a raw jump)", c.name); check (r < -40, t, r, -40); } }
    // 8. Rough treatment: random settings every block, loud noise, bad samples.
    for (double sr : rates) { Engine e; e.prepare (sr); std::mt19937 g (9); std::uniform_real_distribution<float> u (0, 1); double m = 0; bool finite = true; for (int k = 0; k < 3000; ++k) { Settings s; for (auto& b : s.bands) { b.freq = 20.0f * std::pow (1000.0f, u (g)); b.gain = 36 * u (g) - 18; b.q = 0.1f * std::pow (100.0f, u (g)); b.threshold = -60 * u (g); b.range = 36 * u (g) - 18; b.attackMs = 0.5f + 200 * u (g) * u (g); b.releaseMs = 10 + 500 * u (g); b.shelf = u (g) > .5f; b.on = u (g) > .2f; } e.setSettings (s); float l[128], r[128]; for (int i = 0; i < 128; ++i) { l[i] = 2 * u (g) - 1; r[i] = 2 * u (g) - 1; } if (k % 500 == 7) l[5] = INFINITY, r[9] = NAN; e.process (l, r, 128); for (int i = 0; i < 128; ++i) { finite &= std::isfinite (l[i]) && std::isfinite (r[i]); m = std::max (m, (double) std::abs (l[i])); } }
        char t[90]; std::snprintf (t, 90, "stays stable under random settings at %.0f Hz (peak dB)", sr); check (finite && 20 * std::log10 (m) < 110, t, 20 * std::log10 (m), 110); }
    // 9. Stereo stays centred, and solo and bypass do their jobs.
    { Engine e; e.prepare (48000); auto s = flat(); s.bands[3].range = -12; e.setSettings (s); auto l = sine (3200, -6, 48000, 1), r = sine (3200, -26, 48000, 1); run (e, l, &r, 512); const double gl = levelAt (l, 3200, 48000, 24000, 48000) + 6, gr = levelAt (r, 3200, 48000, 24000, 48000) + 26; check (std::abs (gl - gr) < 0.01, "left and right move together (dB apart)", std::abs (gl - gr), 0.01); }
    { Engine e; e.prepare (48000); auto s = flat(); s.bands[1].gain = 12; s.bypass = true; e.setSettings (s); auto v = sine (260, -6, 48000, .5), o = v; run (e, v, nullptr, 512); double m = 0; for (size_t i = 0; i < v.size(); ++i) m = std::max (m, (double) std::abs (v[i] - o[i])); check (m == 0, "bypass is exact (largest difference)", m, 0); }
    // 10. Speed.
    for (double sr : { 48000.0, 192000.0 }) { Engine e; e.prepare (sr); auto s = flat(); for (auto& b : s.bands) b.range = -9; e.setSettings (s); std::mt19937 g (3); std::normal_distribution<float> d (0, .2f); Vec l ((size_t) sr * 5), r; for (auto& x : l) x = d (g); r = l; auto t0 = std::chrono::steady_clock::now(); run (e, l, &r, 128); const double pc = 100 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 5; char t[90]; std::snprintf (t, 90, "processor use, all six bands moving, stereo, %.0f Hz (%%)", sr); check (pc < 15, t, pc, 15); }
    std::printf ("\n%s, %d failed\n", failures ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED", failures);
    return failures != 0;
}
