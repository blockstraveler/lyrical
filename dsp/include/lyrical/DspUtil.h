#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace lyrical::dsp
{

constexpr float kPi    = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float clamp01 (float x) { return std::clamp (x, 0.0f, 1.0f); }

// Rational tanh approximation, clamped. Smooth, monotonic, cheap.
inline float fastTanh (float x)
{
    x = std::clamp (x, -3.0f, 3.0f);
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

// Sine of a normalised phase in [0, 1). Parabolic approximation with one
// refinement step; plenty for vibrato / LFO duty.
inline float fastSin01 (float phase)
{
    float x = phase * 2.0f - 1.0f;             // -1..1, maps to -pi..pi
    float y = 4.0f * x * (1.0f - std::fabs (x)); // parabola, negative of sin
    y = 0.225f * (y * std::fabs (y) - y) + y;
    return -y;
}

// Coefficient for a one-pole smoother with time constant tau seconds.
inline float onePoleCoef (float tauSeconds, float sampleRate)
{
    if (tauSeconds <= 0.0f)
        return 1.0f;
    return 1.0f - std::exp (-1.0f / (tauSeconds * sampleRate));
}

inline float onePoleCoefHz (float cutoffHz, float sampleRate)
{
    return 1.0f - std::exp (-kTwoPi * cutoffHz / sampleRate);
}

struct OnePole
{
    float y = 0.0f;
    float process (float x, float coef) { y += coef * (x - y); return y; }
};

struct DcBlocker
{
    float x1 = 0.0f, y1 = 0.0f, r = 0.9995f;
    void setCutoff (float hz, float sampleRate) { r = 1.0f - kTwoPi * hz / sampleRate; }
    float process (float x)
    {
        const float y = x - x1 + r * y1;
        x1 = x;
        y1 = y;
        return y;
    }
    void reset() { x1 = y1 = 0.0f; }
};

// RBJ cookbook biquad, transposed direct form II.
struct Biquad
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float z1 = 0.0f, z2 = 0.0f;

    float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void reset() { z1 = z2 = 0.0f; }

    void setLowpass (double fs, double f, double q)
    {
        const double w = 2.0 * 3.14159265358979323846 * f / fs;
        const double cw = std::cos (w), alpha = std::sin (w) / (2.0 * q);
        const double a0 = 1.0 + alpha;
        set ((1.0 - cw) * 0.5 / a0, (1.0 - cw) / a0, (1.0 - cw) * 0.5 / a0,
             -2.0 * cw / a0, (1.0 - alpha) / a0);
    }

    void setShelf (double fs, double f, double gainDb, bool high)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2.0 * 3.14159265358979323846 * f / fs;
        const double cw = std::cos (w), sw = std::sin (w);
        const double alpha = sw / 2.0 * std::sqrt (2.0); // shelf slope S = 1
        const double sA = 2.0 * std::sqrt (A) * alpha;
        double nb0, nb1, nb2, na0, na1, na2;
        if (high)
        {
            nb0 = A * ((A + 1) + (A - 1) * cw + sA);
            nb1 = -2 * A * ((A - 1) + (A + 1) * cw);
            nb2 = A * ((A + 1) + (A - 1) * cw - sA);
            na0 = (A + 1) - (A - 1) * cw + sA;
            na1 = 2 * ((A - 1) - (A + 1) * cw);
            na2 = (A + 1) - (A - 1) * cw - sA;
        }
        else
        {
            nb0 = A * ((A + 1) - (A - 1) * cw + sA);
            nb1 = 2 * A * ((A - 1) - (A + 1) * cw);
            nb2 = A * ((A + 1) - (A - 1) * cw - sA);
            na0 = (A + 1) + (A - 1) * cw + sA;
            na1 = -2 * ((A - 1) + (A + 1) * cw);
            na2 = (A + 1) + (A - 1) * cw - sA;
        }
        set (nb0 / na0, nb1 / na0, nb2 / na0, na1 / na0, na2 / na0);
    }

private:
    void set (double nb0, double nb1, double nb2, double na1, double na2)
    {
        b0 = (float) nb0; b1 = (float) nb1; b2 = (float) nb2;
        a1 = (float) na1; a2 = (float) na2;
    }
};

// 8th-order Butterworth lowpass (4 cascaded biquads), used for decimation.
struct Butterworth8
{
    Biquad s[4];
    void setup (double fs, double cutoff)
    {
        static constexpr double q[4] { 0.50979558, 0.60134489, 0.89997622, 2.56291545 };
        for (int i = 0; i < 4; ++i)
            s[i].setLowpass (fs, cutoff, q[i]);
    }
    float process (float x)
    {
        for (auto& b : s)
            x = b.process (x);
        return x;
    }
    void reset() { for (auto& b : s) b.reset(); }
};

struct Rng
{
    uint32_t state = 0x9E3779B9u;
    explicit Rng (uint32_t seed = 0x9E3779B9u) : state (seed ? seed : 1u) {}
    uint32_t next()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    float bipolar() { return (float) (int32_t) next() * (1.0f / 2147483648.0f); } // -1..1
    float unipolar() { return (float) (next() >> 8) * (1.0f / 16777216.0f); }    // 0..1
};

// Power-of-two circular buffer with 4-point Hermite interpolated reads.
class DelayLine
{
public:
    void allocate (int minSamples)
    {
        int size = 1;
        while (size < minSamples + 4)
            size <<= 1;
        buffer.assign ((size_t) size, 0.0f);
        mask = size - 1;
        writePos = 0;
    }

    void reset() { std::fill (buffer.begin(), buffer.end(), 0.0f); writePos = 0; }

    int maxDelay() const { return mask - 3; }

    void write (float x)
    {
        buffer[(size_t) writePos] = x;
        writePos = (writePos + 1) & mask;
    }

    // delaySamples is measured from the most recently written sample.
    float read (float delaySamples) const
    {
        delaySamples = std::clamp (delaySamples, 3.0f, (float) maxDelay());
        const float pos = (float) writePos - delaySamples;
        const int   i   = (int) std::floor (pos);
        const float f   = pos - (float) i;
        const float xm1 = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }

private:
    float at (int i) const { return buffer[(size_t) (i & mask)]; }

    std::vector<float> buffer;
    int mask = 0;
    int writePos = 0;
};

} // namespace lyrical::dsp
