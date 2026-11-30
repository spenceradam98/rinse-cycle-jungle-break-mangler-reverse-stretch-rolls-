// Small DSP building blocks shared by the engine. Plain C++17, no JUCE.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace rc
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }

// One-pole smoother towards a target.
struct Smoothed
{
    double value = 0, target = 0, coeff = 0.999;
    void setTime (double seconds, double fs) { coeff = seconds <= 0 ? 0.0 : std::exp (-1.0 / (seconds * fs)); }
    void snap (double v) { value = target = v; }
    double next() { value = target + (value - target) * coeff; return value; }
};

// Stereo capture ring addressed by an absolute sample index (int64), so heads can keep
// positions that never wrap. Linear interpolation for fractional reads.
class CaptureRing
{
public:
    void allocate (int64_t samples)
    {
        cap = std::max<int64_t> (16, samples);
        l.assign ((size_t) cap, 0.0f);
        r.assign ((size_t) cap, 0.0f);
        written = 0;
    }
    void clear() { std::fill (l.begin(), l.end(), 0.0f); std::fill (r.begin(), r.end(), 0.0f); written = 0; }

    void push (float a, float b)
    {
        const auto i = (size_t) (written % cap);
        l[i] = a; r[i] = b;
        ++written;
    }

    int64_t capacity() const { return cap; }
    int64_t newest() const { return written - 1; }   // absolute index of the last sample written

    // Read at an absolute (fractional) position. Anything outside what is held reads as silence.
    void read (double pos, float& a, float& b) const
    {
        const double lo = (double) std::max<int64_t> (0, written - cap + 1), hi = (double) (written - 1);
        if (written == 0 || pos < lo || pos > hi) { a = b = 0.0f; return; }
        const auto i0 = (int64_t) std::floor (pos);
        const float f = (float) (pos - (double) i0);
        const auto i1 = std::min<int64_t> (i0 + 1, written - 1);
        const auto k0 = (size_t) (i0 % cap), k1 = (size_t) (i1 % cap);
        a = l[k0] + f * (l[k1] - l[k0]);
        b = r[k0] + f * (r[k1] - r[k0]);
    }

private:
    std::vector<float> l, r;
    int64_t cap = 16, written = 0;
};

// Topology-preserving state variable filter, normalised band-pass (unity gain at the centre).
struct BandPass
{
    double g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    void set (double freq, double q, double fs)
    {
        freq = std::clamp (freq, 10.0, 0.45 * fs);
        g = std::tan (kPi * freq / fs);
        k = 1.0 / std::max (0.1, q);
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void reset() { ic1 = ic2 = 0; }
    double process (double v0)
    {
        const double v3 = v0 - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1;
        ic2 = 2 * v2 - ic2;
        return k * v1;
    }
};

// Sample-rate reducer + bit quantiser.
struct Crusher
{
    double phase = 0, held = 0;
    void reset() { phase = 0; held = 0; }
    double process (double x, double rate, double levels)
    {
        phase += 1.0;
        if (phase >= rate) { phase -= rate; held = x; }
        double y = rate > 1.0001 ? held : x;
        if (levels < 32768.0) y = std::round (y * levels) / levels;
        return y;
    }
};

// Deterministic xorshift RNG (the auto mangler must be repeatable for tests).
struct Rng
{
    uint32_t s = 0x9e3779b9u;
    void seed (uint32_t v) { s = v ? v : 0x9e3779b9u; }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    double uniform() { return (next() >> 8) * (1.0 / 16777216.0); }
};
} // namespace rc
