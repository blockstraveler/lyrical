// Behavioural tests for the Lyrical engine. Each test checks one property the
// reference manual describes, plus stability under extreme settings.

#include "lyrical/Engine.h"

#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

using namespace lyrical;

namespace
{
int failures = 0;

#define CHECK(cond, ...)                                              \
    do {                                                              \
        if (! (cond)) {                                               \
            ++failures;                                               \
            std::printf ("  FAIL %s:%d: %s -- ", __FILE__, __LINE__, #cond); \
            std::printf (__VA_ARGS__);                                \
            std::printf ("\n");                                       \
        }                                                             \
    } while (0)

constexpr int kRate = 48000;

Params quiet()
{
    Params p;
    p.delayMix = 0.0f;
    p.distMix = 0.0f;
    p.sharp[0] = p.sharp[1] = p.sharp[2] = p.sharp[3] = 0.0f;
    return p;
}

struct Rig
{
    Engine e;
    explicit Rig (const Params& p, int rate = kRate)
    {
        e.setParams (p);
        e.prepare (rate, 256);
    }

    std::vector<float> run (float seconds, std::function<void (float)> perBlock = {})
    {
        std::vector<float> out;
        const int total = (int) (seconds * kRate);
        float buf[64];
        for (int pos = 0; pos < total; pos += 64)
        {
            if (perBlock)
                perBlock ((float) pos / kRate);
            e.process (nullptr, buf, 64);
            out.insert (out.end(), buf, buf + 64);
        }
        return out;
    }
};

float rms (const std::vector<float>& x, size_t from = 0)
{
    double s = 0.0;
    for (size_t i = from; i < x.size(); ++i)
        s += (double) x[i] * x[i];
    return (float) std::sqrt (s / (double) std::max<size_t> (1, x.size() - from));
}

float db (float v) { return 20.0f * std::log10 (std::max (v, 1e-9f)); }

float zeroCrossingHz (const std::vector<float>& x, size_t from)
{
    int crossings = 0;
    for (size_t i = from + 1; i < x.size(); ++i)
        if ((x[i - 1] < 0.0f) != (x[i] < 0.0f))
            ++crossings;
    return 0.5f * (float) crossings * kRate / (float) (x.size() - from);
}

void test (const char* name, std::function<void()> fn)
{
    const int before = failures;
    fn();
    std::printf ("%s %s\n", failures == before ? "ok  " : "FAIL", name);
}
} // namespace

int main()
{
    test ("tune knob sets pitch (voice 3 at 220 Hz)", [] {
        Params p = quiet();
        p.tune[2] = Engine::hzToTune (2, 220.0f);
        Rig r (p);
        r.e.setSensor (2, 1.0f);
        auto x = r.run (1.5f);
        const float hz = zeroCrossingHz (x, kRate / 2);
        // The envelope deliberately lifts pitch a little (part of the voice design).
        CHECK (hz > 218.0f && hz < 230.0f, "measured %.2f Hz", hz);
    });

    test ("pitch knob transposes its group only", [] {
        Params p = quiet();
        p.tune[0] = Engine::hzToTune (0, 110.0f);
        p.pitch[0] = 0.9f - 12.0f / 30.0f; // one octave down
        Rig r (p);
        r.e.setSensor (0, 1.0f);
        auto x = r.run (1.5f);
        const float hz = zeroCrossingHz (x, kRate / 2);
        CHECK (hz > 54.0f && hz < 58.0f, "measured %.2f Hz", hz);
    });

    test ("untouched instrument is near-silent but never dead", [] {
        Rig r (quiet());
        auto x = r.run (1.0f);
        const float level = db (rms (x, kRate / 4));
        CHECK (level < -45.0f && level > -100.0f, "level %.1f dBFS", level);
    });

    test ("HOLD sounds voices without touching", [] {
        Params p = quiet();
        p.hold[0] = 0.8f;
        Rig r (p);
        auto x = r.run (1.0f);
        const float level = db (rms (x, kRate / 2));
        CHECK (level > -20.0f, "level %.1f dBFS", level);
        CHECK (r.e.getVoiceLevel (0) > 0.5f && r.e.getVoiceLevel (5) < 0.01f, "group isolation");
    });

    test ("FAST pairs need more HOLD", [] {
        Params p = quiet();
        p.hold[0] = 0.3f;
        p.fast[0] = true;
        Rig r (p);
        r.run (0.5f);
        CHECK (r.e.getVoiceLevel (0) < 0.01f, "fast pair level %.3f", r.e.getVoiceLevel (0));
        CHECK (r.e.getVoiceLevel (2) > 0.1f, "normal pair level %.3f", r.e.getVoiceLevel (2));
    });

    test ("FAST gives a short release", [] {
        Params p = quiet();
        p.fast[1] = true;
        Rig r (p);
        r.e.setSensor (0, 1.0f);
        r.e.setSensor (2, 1.0f);
        r.run (0.5f);
        r.e.setSensor (0, 0.0f);
        r.e.setSensor (2, 0.0f);
        r.run (0.3f);
        const float slow = r.e.getVoiceLevel (0), fast = r.e.getVoiceLevel (2);
        CHECK (slow > 0.5f && fast < 0.05f, "normal %.3f, fast %.3f", slow, fast);
    });

    test ("FAST sensors need more pressure", [] {
        Params p = quiet();
        p.fast[0] = true;
        Rig r (p);
        r.e.setSensor (0, 0.2f);
        r.e.setSensor (2, 0.2f);
        r.run (1.0f);
        CHECK (r.e.getVoiceLevel (0) < 0.01f, "fast %.3f", r.e.getVoiceLevel (0));
        CHECK (r.e.getVoiceLevel (2) > 0.1f, "normal %.3f", r.e.getVoiceLevel (2));
    });

    test ("light touch gives slow attack", [] {
        Params p = quiet();
        Rig r (p);
        r.e.setSensor (0, 1.0f);
        r.e.setSensor (2, 0.4f);
        r.run (0.03f);
        const float firm = r.e.getVoiceLevel (0), light = r.e.getVoiceLevel (2) / 0.39f;
        CHECK (firm > 0.9f && light < 0.4f, "firm %.2f, light (normalised) %.2f", firm, light);
    });

    test ("delay self-oscillates just past the middle", [] {
        Params p = quiet();
        p.delayMix = 1.0f;
        p.delayFb = 0.4f;
        Rig a (p);
        const float below = db (rms (a.run (4.0f), 3 * kRate));
        p.delayFb = 0.65f;
        Rig b (p);
        const float above = db (rms (b.run (4.0f), 3 * kRate));
        CHECK (below < -40.0f, "fb 0.40: %.1f dBFS", below);
        CHECK (above > -25.0f, "fb 0.65: %.1f dBFS", above);
    });

    test ("FM changes the sound", [] {
        Params p = quiet();
        p.hold[0] = 0.8f;
        Rig a (p);
        const float hzA = zeroCrossingHz (a.run (1.0f), kRate / 2);
        p.modSource[0] = p.modSource[1] = ModSource::Neighbour;
        p.mod[0] = p.mod[1] = 0.6f;
        Rig b (p);
        const float hzB = zeroCrossingHz (b.run (1.0f), kRate / 2);
        CHECK (std::fabs (hzA - hzB) > 5.0f, "organ %.1f Hz vs FM %.1f Hz zero-crossing rate", hzA, hzB);
    });

    test ("deterministic", [] {
        Params p = quiet();
        p.hold[0] = p.hold[1] = 0.6f;
        p.modSource[0] = ModSource::Neighbour;
        Rig a (p), b (p);
        auto x = a.run (0.5f), y = b.run (0.5f);
        CHECK (x == y, "outputs differ");
    });

    test ("stable and bounded under random extreme settings", [] {
        dsp::Rng rng (42);
        for (int rate : { 44100, 48000, 96000, 192000 })
        {
            int bad = 0;
            for (int trial = 0; trial < 12; ++trial)
            {
                Params p;
                for (auto& v : p.tune) v = rng.unipolar();
                for (int k = 0; k < 4; ++k)
                {
                    p.sharp[k] = rng.unipolar();
                    p.mod[k] = rng.unipolar();
                    p.modSource[k] = (ModSource) (rng.next() % 3);
                    p.fast[k] = rng.next() & 1;
                }
                for (int g = 0; g < 2; ++g)
                {
                    p.pitch[g] = rng.unipolar();
                    p.hold[g] = rng.unipolar();
                }
                p.vibrato = rng.next() & 1;
                p.totalFb = rng.next() & 1;
                p.ring = rng.next() & 1;
                p.lfoFreqA = rng.unipolar();
                p.lfoFreqB = rng.unipolar();
                p.lfoAnd = rng.next() & 1;
                p.lfoLink = rng.next() & 1;
                for (int k = 0; k < 2; ++k)
                {
                    p.delayTime[k] = rng.unipolar();
                    p.delayMod[k] = rng.unipolar();
                }
                p.delaySelf = rng.next() & 1;
                p.delayLfoSquare = rng.next() & 1;
                p.delayFb = rng.unipolar();
                p.delayMix = rng.unipolar();
                p.drive = rng.unipolar();
                p.distMix = rng.unipolar();
                p.volume = 1.0f;

                Engine e;
                e.setParams (p);
                e.prepare (rate, 64);
                float buf[64];
                for (int blk = 0; blk < rate / 64; ++blk)
                {
                    for (int v = 0; v < 8; ++v)
                        e.setSensor (v, rng.unipolar() > 0.5f ? rng.unipolar() : 0.0f);
                    e.process (nullptr, buf, 64);
                    for (float s : buf)
                        if (! std::isfinite (s) || std::fabs (s) > 1.0001f)
                            ++bad;
                }
            }
            CHECK (bad == 0, "%d bad samples at %d Hz", bad, rate);
        }
    });

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
