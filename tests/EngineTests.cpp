// Engine tests: parameter table and presets, untouched passthrough while idle, each mangle mode reads
// the right part of the capture (roll repeats the slice, reverse plays it backwards, half / double
// speed, stretch keeps pitch), quantised triggers land on the grid, MIDI triggers and last-pressed
// priority, crusher and band filter only touch the repeats, no clicks when switching, auto mangler
// is repeatable, bypass, finite output at several sample rates, CPU headroom.
#include "Engine.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <set>
#include <string>

using namespace rc;

static int failures = 0;
#define CHECK(cond, ...) do { if (! (cond)) { ++failures; std::printf ("FAIL %s:%d: ", __FILE__, __LINE__); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static void applyAll (Engine& e, const std::array<float, NumParams>& v) { for (int i = 0; i < NumParams; ++i) e.setParam (i, v[(size_t) i]); }
static std::array<float, NumParams> defaults() { return presetValues (Preset { "", "", {} }); }

// White noise, repeatable.
static std::vector<float> noise (int n, uint32_t seed = 1, float level = 0.4f)
{
    Rng r; r.seed (seed);
    std::vector<float> v ((size_t) n);
    for (auto& x : v) x = (float) ((r.uniform() * 2.0 - 1.0) * level);
    return v;
}

static std::vector<float> sine (int n, double freq, double fs, float level = 0.5f)
{
    std::vector<float> v ((size_t) n);
    for (int i = 0; i < n; ++i) v[(size_t) i] = (float) (level * std::sin (kTwoPi * freq * i / fs));
    return v;
}

// Runs `in` (mono, fed to both sides) through the engine. `hook(pos)` is called before each block.
template <typename Hook>
static std::vector<float> run (Engine& e, const std::vector<float>& in, int block, Hook hook)
{
    std::vector<float> out (in.size()), outR (in.size());
    for (int pos = 0; pos < (int) in.size(); pos += block)
    {
        hook (pos);
        const int n = std::min (block, (int) in.size() - pos);
        e.process (in.data() + pos, in.data() + pos, out.data() + pos, outR.data() + pos, n);
    }
    return out;
}

static std::unique_ptr<Engine> makeEngine (double fs, std::array<float, NumParams> v)
{
    auto e = std::make_unique<Engine>();
    applyAll (*e, v);
    e->prepare (fs, 512);
    e->setTransport (120, false, -1);
    return e;
}

static float lerpAt (const std::vector<float>& v, double pos)
{
    const auto i = (size_t) std::floor (pos);
    const double f = pos - (double) i;
    return (float) (v[i] + f * (v[std::min (i + 1, v.size() - 1)] - v[i]));
}

static double maxErr (const std::vector<float>& out, int from, int to, const std::function<double (int)>& expected)
{
    double m = 0;
    for (int k = from; k < to; ++k) m = std::max (m, std::fabs (out[(size_t) k] - expected (k)));
    return m;
}

static int zeroCrossings (const std::vector<float>& v, int from, int to)
{
    int z = 0;
    for (int i = from + 1; i < to; ++i) if ((v[(size_t) i - 1] < 0) != (v[(size_t) i] < 0)) ++z;
    return z;
}

int main()
{
    const double fs = 48000;
    const int beat = 24000;   // samples per beat at 120 BPM
    const int T = 3 * beat;   // trigger point (1.5 s in, after the buffer has 3 beats)

    // ------------------------------------------------------------ parameter table
    {
        const auto* d = paramDefs();
        std::set<std::string> ids;
        for (int i = 0; i < NumParams; ++i)
        {
            CHECK (d[i].def >= d[i].min && d[i].def <= d[i].max, "default out of range: %s", d[i].id);
            CHECK (ids.insert (d[i].id).second, "duplicate id %s", d[i].id);
            CHECK (paramIndex (d[i].id) == i, "paramIndex %s", d[i].id);
        }
        CHECK (paramIndex ("nope") == -1, "unknown id");
    }

    // ------------------------------------------------------------ presets
    {
        const auto& ps = factoryPresets();
        CHECK (ps.size() >= 12, "only %d presets", (int) ps.size());
        std::set<std::string> names;
        for (const auto& p : ps)
        {
            CHECK (names.insert (p.name).second, "duplicate preset %s", p.name.c_str());
            for (const auto& kv : p.values)
            {
                const int idx = paramIndex (kv.first.c_str());
                CHECK (idx >= 0, "%s: unknown id %s", p.name.c_str(), kv.first.c_str());
                if (idx < 0) continue;
                CHECK (idx > Roll && idx != Bypass, "%s sets a trigger or bypass", p.name.c_str());
                CHECK (kv.second >= paramDefs()[idx].min && kv.second <= paramDefs()[idx].max, "%s: %s out of range", p.name.c_str(), kv.first.c_str());
            }
            for (double rate : { 44100.0, 48000.0, 96000.0 })
            {
                auto e = makeEngine (rate, presetValues (p));
                const auto in = noise ((int) (rate * 3));
                int flip = 0;
                const auto out = run (*e, in, 300, [&] (int pos) {
                    // cycle through every trigger while the preset runs
                    const int slot = (pos / (int) (rate * 0.25)) % 6;
                    if (slot != flip) { flip = slot; for (int t = 0; t < 5; ++t) e->setParam (Reverse + t, t + 1 == slot ? 1.0f : 0.0f); }
                });
                bool finite = true; float peak = 0;
                for (float x : out) { finite = finite && std::isfinite (x); peak = std::max (peak, std::fabs (x)); }
                CHECK (finite && peak < 4.0f, "%s @%.0f: finite %d peak %.2f", p.name.c_str(), rate, (int) finite, peak);
            }
        }
    }

    auto quantOff = defaults();
    quantOff[Quantize] = 0;

    // ------------------------------------------------------------ idle passthrough is bit exact
    {
        auto e = makeEngine (fs, quantOff);
        const auto in = noise (beat * 2);
        const auto out = run (*e, in, 256, [] (int) {});
        CHECK (maxErr (out, 0, (int) in.size(), [&] (int k) { return in[(size_t) k]; }) == 0.0, "idle is not a clean passthrough");
    }

    const auto in = noise (T + 4 * beat, 7);

    // ------------------------------------------------------------ roll repeats the slice
    {
        auto v = quantOff; v[RollDiv] = 1;   // 1/8 = 12000 samples
        auto e = makeEngine (fs, v);
        const int L = beat / 2;
        const auto out = run (*e, in, 1, [&] (int pos) { if (pos == T) e->setParam (Roll, 1); });
        CHECK (e->activeAction() == Action::Roll, "roll not active");
        const double err0 = maxErr (out, T + 200, T + L - 200, [&] (int k) { return in[(size_t) k]; });
        const double err1 = maxErr (out, T + L + 200, T + 2 * L - 200, [&] (int k) { return in[(size_t) (k - L)]; });
        const double err3 = maxErr (out, T + 3 * L + 200, T + 4 * L - 200, [&] (int k) { return in[(size_t) (k - 3 * L)]; });
        CHECK (err0 < 1e-6 && err1 < 1e-6 && err3 < 1e-6, "roll repeats: %g %g %g", err0, err1, err3);
    }

    // ------------------------------------------------------------ roll gate, decay and pitch
    {
        auto v = quantOff; v[RollDiv] = 2; v[RollGate] = 0.5f; v[RollDecay] = 1.0f;
        auto e = makeEngine (fs, v);
        const int L = beat / 4;
        const auto out = run (*e, in, 1, [&] (int pos) { if (pos == T) e->setParam (Roll, 1); });
        double gated = 0;
        for (int k = T + 2 * L + L / 2 + 200; k < T + 3 * L - 200; ++k) gated = std::max (gated, (double) std::fabs (out[(size_t) k]));
        CHECK (gated < 1e-6, "roll gate leaks %g", gated);
        const double r2 = maxErr (out, T + 2 * L + 200, T + 2 * L + L / 2 - 200, [&] (int k) { return 0.36 * in[(size_t) (k - 2 * L)]; });
        CHECK (r2 < 1e-5, "roll decay (0.6^2) err %g", r2);

        auto p = quantOff; p[RollDiv] = 0; p[RollPitch] = 12;
        auto ep = makeEngine (fs, p);
        const auto sin = sine (T + 6 * beat, 200, fs);
        const auto po = run (*ep, sin, 64, [&] (int pos) { if (pos == T) ep->setParam (Roll, 1); });
        const int z0 = zeroCrossings (po, T + 1000, T + beat - 1000);
        const int z4 = zeroCrossings (po, T + 4 * beat + 1000, T + 5 * beat - 1000);
        CHECK (std::abs (z4 - 2 * z0) <= 4, "roll pitch +12 after a bar should double the pitch: %d vs %d", z0, z4);
    }

    // ------------------------------------------------------------ reverse plays the segment backwards
    {
        auto v = quantOff; v[SegLen] = 0;   // 1/4 = 24000
        auto e = makeEngine (fs, v);
        const auto out = run (*e, in, 1, [&] (int pos) { if (pos == T) e->setParam (Reverse, 1); });
        const double err = maxErr (out, T + 300, T + beat - 300, [&] (int k) { return in[(size_t) (T - (k - T))]; });
        const double err2 = maxErr (out, T + beat + 300, T + 2 * beat - 300, [&] (int k) { return in[(size_t) (T - (k - T - beat))]; });
        CHECK (err < 1e-6 && err2 < 1e-6, "reverse: %g, second pass %g", err, err2);
    }

    // ------------------------------------------------------------ half and double speed
    {
        auto v = quantOff; v[SegLen] = 0;
        auto e = makeEngine (fs, v);
        const auto out = run (*e, in, 1, [&] (int pos) { if (pos == T) e->setParam (Half, 1); });
        const double err = maxErr (out, T + 300, T + 2 * beat - 300, [&] (int k) { return lerpAt (in, T + 0.5 * (k - T)); });
        CHECK (err < 1e-5, "half speed err %g", err);

        auto e2 = makeEngine (fs, v);
        const auto out2 = run (*e2, in, 1, [&] (int pos) { if (pos == T) e2->setParam (Double, 1); });
        const double err2 = maxErr (out2, T + 300, T + beat / 2 - 300, [&] (int k) { return in[(size_t) (T - beat + 2 * (k - T))]; });
        const double err3 = maxErr (out2, T + beat / 2 + 300, T + beat - 300, [&] (int k) { return in[(size_t) (T - beat + 2 * (k - T - beat / 2))]; });
        CHECK (err2 < 1e-6 && err3 < 1e-6, "double speed err %g / %g", err2, err3);
    }

    // ------------------------------------------------------------ stretch slows time but keeps pitch
    {
        auto v = quantOff; v[SegLen] = 1; v[StretchSpeed] = 0.5f; v[StretchGrain] = 60;
        auto e = makeEngine (fs, v);
        const auto s = sine (T + 4 * beat, 440, fs);
        const auto out = run (*e, s, 128, [&] (int pos) { if (pos == T) e->setParam (Stretch, 1); });
        const int zin = zeroCrossings (s, T, T + beat);
        const int zout = zeroCrossings (out, T + 3000, T + 3000 + beat);
        CHECK (std::abs (zout - zin) < zin / 20, "stretch changed pitch: %d vs %d crossings", zout, zin);
        double rms = 0;
        for (int k = T + 3000; k < T + 3000 + beat; ++k) rms += out[(size_t) k] * out[(size_t) k];
        rms = std::sqrt (rms / beat);
        CHECK (rms > 0.25, "stretch too quiet: rms %g", rms);
    }

    // ------------------------------------------------------------ quantised triggers land on the grid
    {
        auto v = defaults(); v[Quantize] = 4;   // 1/4
        auto e = makeEngine (fs, v);
        const auto quiet = noise (3 * beat, 3);
        int engagedAt = -1;
        run (*e, quiet, 1, [&] (int pos) {
            if (pos == beat + beat / 4) e->setParam (Roll, 1);
            if (engagedAt < 0 && e->activeAction() == Action::Roll) engagedAt = pos - 1;
        });
        CHECK (engagedAt == 2 * beat, "quantised roll engaged at %d, expected %d", engagedAt, 2 * beat);

        // host transport: the grid follows the host's beat position
        auto h = makeEngine (fs, v);
        int at = -1;
        for (int pos = 0; pos < 2 * beat; pos += 1)
        {
            if (pos == 0) h->setTransport (120, true, 0.5);   // host starts half a beat in
            if (pos == 100) h->setParam (Roll, 1);
            float x = 0, y = 0, o = 0, p = 0;
            h->process (&x, &y, &o, &p, 1);
            if (at < 0 && h->activeAction() == Action::Roll) at = pos;
        }
        CHECK (at == beat / 2, "host-synced quantise engaged at %d, expected %d", at, beat / 2);
    }

    // ------------------------------------------------------------ MIDI triggers, last pressed wins
    {
        auto e = makeEngine (fs, quantOff);
        float x[64] = {}, o[64], p[64];
        e->noteOn (47); e->process (x, x, o, p, 64);
        CHECK (e->activeAction() == Action::Roll && e->activeRollDiv() == 2, "B1 should roll 1/16");
        e->noteOn (36); e->process (x, x, o, p, 64);
        CHECK (e->activeAction() == Action::Reverse, "C1 should reverse");
        e->setParam (Half, 1); e->process (x, x, o, p, 64);
        CHECK (e->activeAction() == Action::Half, "the newest trigger (Half param) wins");
        e->setParam (Half, 0); e->process (x, x, o, p, 64);
        CHECK (e->activeAction() == Action::Reverse, "release returns to the still-held C1");
        e->noteOff (36); e->process (x, x, o, p, 64);
        CHECK (e->activeAction() == Action::Roll, "then to the held B1");
        e->noteOn (60); e->allNotesOff(); e->process (x, x, o, p, 64);
        CHECK (e->activeAction() == Action::None, "all notes off returns to dry");
    }

    // ------------------------------------------------------------ crusher only touches the repeats
    {
        auto v = quantOff; v[CrushBits] = 4; v[CrushRate] = 1; v[CrushMix] = 1;
        auto e = makeEngine (fs, v);
        const auto out = run (*e, in, 1, [&] (int pos) { if (pos == T) e->setParam (Roll, 1); });
        CHECK (maxErr (out, 0, T, [&] (int k) { return in[(size_t) k]; }) == 0.0, "crusher touched the dry");
        double offGrid = 0;
        for (int k = T + 500; k < T + beat; ++k) offGrid = std::max (offGrid, std::fabs (out[(size_t) k] * 8.0 - std::round (out[(size_t) k] * 8.0)));
        CHECK (offGrid < 1e-4, "4-bit crush not on a 1/8 grid (%g)", offGrid);
    }

    // ------------------------------------------------------------ band filter on the repeats
    {
        auto v = quantOff; v[FilterOn] = 1; v[FilterFreq] = 1000; v[FilterQ] = 4;
        auto e = makeEngine (fs, v);
        auto ref = makeEngine (fs, quantOff);
        const auto out = run (*e, in, 64, [&] (int pos) { if (pos == T) e->setParam (Roll, 1); });
        const auto raw = run (*ref, in, 64, [&] (int pos) { if (pos == T) ref->setParam (Roll, 1); });
        double ef = 0, er = 0;
        for (int k = T + 2000; k < T + 2 * beat; ++k) { ef += out[(size_t) k] * out[(size_t) k]; er += raw[(size_t) k] * raw[(size_t) k]; }
        CHECK (ef < er * 0.15, "band filter should cut most of white noise (%.3f)", ef / er);
        CHECK (maxErr (out, 0, T, [&] (int k) { return in[(size_t) k]; }) == 0.0, "filter touched the dry");
    }

    // ------------------------------------------------------------ switching never clicks
    {
        auto v = quantOff; v[SegLen] = 0; v[RollDiv] = 2;
        auto e = makeEngine (fs, v);
        const auto s = sine (12 * beat, 110, fs, 0.5f);
        const auto out = run (*e, s, 32, [&] (int pos) {
            const int slot = (pos / 3001) % 7;   // hop between all modes off the grid
            for (int t = 0; t < 5; ++t) e->setParam (Reverse + t, t + 1 == slot ? 1.0f : 0.0f);
        });
        double maxDelta = 0;
        for (size_t k = 1; k < out.size(); ++k) maxDelta = std::max (maxDelta, (double) std::fabs (out[k] - out[k - 1]));
        CHECK (maxDelta < 0.06, "click: max step %g", maxDelta);
    }

    // ------------------------------------------------------------ auto mangler: repeatable and active
    {
        auto v = defaults(); v[Auto] = 0.6f;
        auto a = makeEngine (fs, v), b = makeEngine (fs, v);
        const auto outA = run (*a, in, 128, [] (int) {});
        const auto outB = run (*b, in, 256, [] (int) {});
        CHECK (maxErr (outA, 0, (int) in.size(), [&] (int k) { return outB[(size_t) k]; }) < 1e-6, "auto mangler is not repeatable");
        CHECK (maxErr (outA, 0, (int) in.size(), [&] (int k) { return in[(size_t) k]; }) > 0.05, "auto mangler did nothing");
    }

    // ------------------------------------------------------------ bypass
    {
        auto v = quantOff; v[Bypass] = 1; v[CrushBits] = 3;
        auto e = makeEngine (fs, v);
        const auto out = run (*e, in, 64, [&] (int pos) { if (pos == T) e->setParam (Roll, 1); });
        CHECK (e->activeAction() == Action::None, "bypass should hold the mangler off");
        CHECK (maxErr (out, 0, (int) in.size(), [&] (int k) { return in[(size_t) k]; }) < 1e-6, "bypass is not clean");
    }

    // ------------------------------------------------------------ CPU
    {
        auto v = defaults(); v[Auto] = 1; v[CrushBits] = 8; v[FilterOn] = 1; v[StretchGrain] = 5;
        auto e = makeEngine (48000, v);
        const auto big = noise (48000 * 20, 9);
        const auto t0 = std::chrono::steady_clock::now();
        run (*e, big, 512, [] (int) {});
        const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("20 s of audio, auto mangle + crush + filter: %.3f s\n", sec);
        CHECK (sec < 2.0, "too slow: %.2f s for 20 s of audio", sec);
    }

    if (failures == 0) std::printf ("All engine tests passed.\n");
    return failures == 0 ? 0 : 1;
}
