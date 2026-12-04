// Offline renderer: plays scripted "performances" through the engine and
// writes a mono 32-bit float WAV. Useful for listening tests and regression
// checks without a DAW.
//
//   lyrical_render <out.wav> [scene] [sampleRate]
//   scenes: organ, fm, lfo, delay, chaos, demo (default: all scenes in a row)

#include "lyrical/Engine.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

using namespace lyrical;

namespace
{
struct Scene
{
    const char* name;
    float seconds;
    std::function<void (float t, Params&, float* sensors)> play;
};

float tuneFor (int voice, float hz) { return Engine::hzToTune (voice, hz); }

// A minor-ish voicing: A1 E2 | A2 C3 | E3 G3 | C4 E4
void organTuning (Params& p)
{
    const float hz[8] { 55.0f, 82.41f, 110.0f, 130.81f, 164.81f, 196.0f, 261.63f, 329.63f };
    for (int i = 0; i < 8; ++i)
        p.tune[i] = tuneFor (i, hz[i]);
}

// Envelope of a finger: press at t0 with pressure, lift at t1.
float touch (float t, float t0, float t1, float pressure)
{
    return (t >= t0 && t < t1) ? pressure : 0.0f;
}

std::vector<Scene> makeScenes()
{
    std::vector<Scene> s;

    s.push_back ({ "organ", 14.0f, [] (float t, Params& p, float* x) {
        p = Params {};
        organTuning (p);
        p.delayMix = 0.3f;
        // Arpeggiate, then a full chord, then a light-touch swell.
        for (int i = 0; i < 8; ++i)
            x[i] = touch (t, 0.4f * i, 0.4f * i + 0.3f, 1.0f);
        for (int i : { 0, 2, 3, 4 })
            x[i] = std::max (x[i], touch (t, 4.0f, 8.0f, 0.9f));
        for (int i : { 1, 5, 6, 7 })
            x[i] = std::max (x[i], touch (t, 9.0f, 12.0f, 0.35f));
    } });

    s.push_back ({ "fm", 16.0f, [] (float t, Params& p, float* x) {
        p = Params {};
        organTuning (p);
        for (auto& m : p.modSource)
            m = ModSource::Neighbour;
        const float sweep = std::min (1.0f, t / 14.0f);
        for (auto& m : p.mod)
            m = 0.2f + 0.75f * sweep;          // toward self-oscillating loops
        p.ring = t > 8.0f;
        p.hold[0] = 0.5f;                      // group 1234 drones
        p.delayMix = 0.35f;
        for (int i = 4; i < 8; ++i)
            x[i] = touch (t, 1.0f + 1.5f * (i - 4), 3.0f + 1.5f * (i - 4), 0.8f);
        x[5] = std::max (x[5], touch (t, 10.0f, 15.0f, 1.0f));
    } });

    s.push_back ({ "lfo", 12.0f, [] (float t, Params& p, float* x) {
        p = Params {};
        organTuning (p);
        for (int k = 0; k < 4; ++k)
            p.modSource[k] = ModSource::Lfo;
        for (auto& m : p.mod)
            m = 0.18f;
        p.lfoFreqA = 0.42f;
        p.lfoFreqB = 0.5f;
        p.lfoAnd = t > 6.0f;
        p.lfoLink = t > 9.0f;
        p.hold[0] = p.hold[1] = 0.55f;
        p.vibrato = true;
        p.delayMix = 0.4f;
        (void) x;
    } });

    s.push_back ({ "delay", 16.0f, [] (float t, Params& p, float* x) {
        p = Params {};
        organTuning (p);
        p.delayTime[0] = 0.6f;
        p.delayTime[1] = 0.72f;
        p.delayMix = 0.5f;
        p.delayFb = t < 6.0f ? 0.4f : 0.62f;   // past the middle: self-oscillation
        p.delaySelf = t > 10.0f;
        p.delayMod[0] = p.delayMod[1] = t > 10.0f ? 0.35f : 0.0f;
        p.delayTime[0] = 0.6f - 0.15f * std::max (0.0f, std::min (1.0f, (t - 7.0f) / 3.0f));
        for (int i = 0; i < 8; i += 3)
            x[i] = touch (t, 0.5f + 0.6f * i, 0.8f + 0.6f * i, 1.0f);
    } });

    s.push_back ({ "chaos", 14.0f, [] (float t, Params& p, float* x) {
        p = Params {};
        organTuning (p);
        for (int k = 0; k < 4; ++k)
            p.modSource[k] = (k % 2 == 0) ? ModSource::Lfo : ModSource::Neighbour;
        for (auto& m : p.mod)
            m = 0.45f;
        p.totalFb = true;
        p.ring = true;
        p.hold[0] = p.hold[1] = 0.45f;
        p.delayFb = 0.5f;
        p.delayMix = 0.45f;
        p.delaySelf = true;
        p.delayMod[0] = 0.2f;
        p.delayMod[1] = 0.3f;
        p.drive = 0.55f;
        p.distMix = std::min (1.0f, t / 8.0f);
        x[1] = touch (t, 3.0f, 6.0f, 0.9f);
        x[6] = touch (t, 8.0f, 11.0f, 0.7f);
    } });

    return s;
}

bool writeWav (const char* path, const std::vector<float>& data, int sampleRate)
{
    FILE* f = std::fopen (path, "wb");
    if (f == nullptr)
        return false;

    auto u32 = [f] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto u16 = [f] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    const uint32_t bytes = (uint32_t) (data.size() * sizeof (float));

    std::fwrite ("RIFF", 1, 4, f); u32 (36 + bytes);
    std::fwrite ("WAVE", 1, 4, f);
    std::fwrite ("fmt ", 1, 4, f); u32 (16); u16 (3); u16 (1);
    u32 ((uint32_t) sampleRate); u32 ((uint32_t) sampleRate * 4); u16 (4); u16 (32);
    std::fwrite ("data", 1, 4, f); u32 (bytes);
    std::fwrite (data.data(), sizeof (float), data.size(), f);
    std::fclose (f);
    return true;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf (stderr, "usage: %s <out.wav> [organ|fm|lfo|delay|chaos|demo] [sampleRate]\n", argv[0]);
        return 1;
    }

    const std::string which = argc > 2 ? argv[2] : "demo";
    const int sampleRate = argc > 3 ? std::atoi (argv[3]) : 48000;

    Engine engine;
    engine.prepare (sampleRate, 64);

    std::vector<float> out;
    constexpr int block = 64;
    float buf[block];
    int rendered = 0;

    for (const auto& scene : makeScenes())
    {
        if (which != "demo" && which != scene.name)
            continue;

        Params p;
        float sensors[8] {};
        scene.play (0.0f, p, sensors);
        engine.setParams (p);
        engine.reset();

        const int total = (int) (scene.seconds * (float) sampleRate);
        for (int pos = 0; pos < total; pos += block)
        {
            const float t = (float) pos / (float) sampleRate;
            scene.play (t, p, sensors);
            engine.setParams (p);
            for (int v = 0; v < 8; ++v)
                engine.setSensor (v, sensors[v]);
            engine.process (nullptr, buf, block);
            out.insert (out.end(), buf, buf + block);
        }
        ++rendered;
        std::printf ("rendered %-6s %5.1f s\n", scene.name, scene.seconds);
    }

    if (rendered == 0)
    {
        std::fprintf (stderr, "unknown scene '%s'\n", which.c_str());
        return 1;
    }

    if (! writeWav (argv[1], out, sampleRate))
    {
        std::fprintf (stderr, "could not write %s\n", argv[1]);
        return 1;
    }
    std::printf ("wrote %s (%.1f s @ %d Hz)\n", argv[1], (double) out.size() / sampleRate, sampleRate);
    return 0;
}
