// Tests for MIDI / MPE touch routing, plus an end-to-end check that
// continuous per-note pressure drives each voice independently.

#include "lyrical/Engine.h"
#include "lyrical/TouchRouter.h"

#include <cmath>
#include <cstdio>
#include <functional>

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

bool near (float a, float b, float eps = 1.0e-4f) { return std::fabs (a - b) < eps; }

void test (const char* name, std::function<void()> fn)
{
    const int before = failures;
    fn();
    std::printf ("%s %s\n", failures == before ? "ok  " : "FAIL", name);
}
} // namespace

int main()
{
    test ("white-key map from C3", [] {
        TouchRouter r;
        const int expected[] { 48, 50, 52, 53, 55, 57, 59, 60 };
        for (int v = 0; v < 8; ++v)
            CHECK (r.voiceForNote (expected[v]) == v, "note %d -> %d", expected[v], r.voiceForNote (expected[v]));
        CHECK (r.voiceForNote (49) == -1, "black key plays nothing");
        CHECK (r.voiceForNote (62) == -1 && r.voiceForNote (47) == -1, "outside the range plays nothing");
    });

    test ("chromatic map from a chosen note", [] {
        TouchRouter r;
        r.setKeyMap (TouchRouter::KeyMap::Chromatic, 36);
        CHECK (r.voiceForNote (36) == 0 && r.voiceForNote (43) == 7 && r.voiceForNote (44) == -1, "range 36..43");
    });

    test ("MPE: each note's channel pressure drives only its own sensor", [] {
        TouchRouter r;
        r.noteOn (2, 48, 0.5f); // sensor 1
        r.noteOn (3, 50, 0.5f); // sensor 2
        r.channelPressure (2, 0.9f);
        r.channelPressure (3, 0.2f);
        CHECK (near (r.voicePressure (0), 0.9f), "sensor 1 = %.3f", r.voicePressure (0));
        CHECK (near (r.voicePressure (1), 0.2f), "sensor 2 = %.3f", r.voicePressure (1));
        r.channelPressure (2, 0.4f);
        CHECK (near (r.voicePressure (0), 0.4f) && near (r.voicePressure (1), 0.2f), "independent updates");
    });

    test ("MPE: velocity only until the first pressure message", [] {
        TouchRouter r;
        r.noteOn (2, 48, 0.7f);
        CHECK (near (r.voicePressure (0), 0.7f), "before pressure %.3f", r.voicePressure (0));
        r.channelPressure (2, 0.0f); // finger resting lightly: pressure, not velocity, now rules
        CHECK (near (r.voicePressure (0), 0.0f), "after pressure 0 -> %.3f", r.voicePressure (0));
    });

    test ("note off releases the sensor", [] {
        TouchRouter r;
        r.noteOn (2, 52, 1.0f);
        r.noteOff (2, 52);
        CHECK (r.voicePressure (2) == 0.0f && r.activeTouches() == 0, "released");
    });

    test ("two fingers on one sensor: the firmer one wins", [] {
        TouchRouter r;
        r.setKeyMap (TouchRouter::KeyMap::Chromatic, 48);
        r.noteOn (2, 48, 0.3f);
        r.noteOn (3, 48, 0.8f);
        CHECK (near (r.voicePressure (0), 0.8f), "max %.3f", r.voicePressure (0));
        r.noteOff (3, 48);
        CHECK (near (r.voicePressure (0), 0.3f), "remaining %.3f", r.voicePressure (0));
    });

    test ("poly aftertouch addresses one note on a shared channel", [] {
        TouchRouter r;
        r.noteOn (1, 48, 0.5f);
        r.noteOn (1, 50, 0.5f);
        r.polyPressure (1, 50, 1.0f);
        CHECK (near (r.voicePressure (0), 0.5f) && near (r.voicePressure (1), 1.0f), "%.2f %.2f",
               r.voicePressure (0), r.voicePressure (1));
    });

    test ("keyboard mode keeps velocity when aftertouch falls back", [] {
        TouchRouter r;
        r.setPressureMode (TouchRouter::PressureMode::Keyboard);
        r.noteOn (1, 48, 0.6f);
        r.channelPressure (1, 0.9f);
        CHECK (near (r.voicePressure (0), 0.9f), "pressed %.3f", r.voicePressure (0));
        r.channelPressure (1, 0.0f);
        CHECK (near (r.voicePressure (0), 0.6f), "released aftertouch %.3f", r.voicePressure (0));
    });

    test ("velocity mode ignores pressure", [] {
        TouchRouter r;
        r.setPressureMode (TouchRouter::PressureMode::Velocity);
        r.noteOn (2, 48, 0.6f);
        r.channelPressure (2, 0.1f);
        CHECK (near (r.voicePressure (0), 0.6f), "%.3f", r.voicePressure (0));
    });

    test ("sensitivity curve", [] {
        TouchRouter r;
        r.noteOn (2, 48, 0.25f);
        r.setSensitivity (0.5f);
        const float linear = r.voicePressure (0);
        r.setSensitivity (1.0f);
        const float sensitive = r.voicePressure (0);
        r.setSensitivity (0.0f);
        const float firm = r.voicePressure (0);
        CHECK (near (linear, 0.25f) && sensitive > 0.5f && firm < 0.05f, "%.3f %.3f %.3f", linear, sensitive, firm);
    });

    test ("held notes keep their sensor when the key map changes", [] {
        TouchRouter r;
        r.noteOn (2, 50, 1.0f); // sensor 2 in white-key map
        r.setKeyMap (TouchRouter::KeyMap::Chromatic, 48);
        CHECK (r.voicePressure (1) > 0.99f && r.voicePressure (2) == 0.0f, "sensor kept");
    });

    test ("end to end: per-note pressure sets each voice's level independently", [] {
        Params p;
        p.delayMix = 0.0f;
        Engine e;
        e.setParams (p);
        e.prepare (48000.0, 64);
        TouchRouter r;
        r.noteOn (2, 48, 0.5f);
        r.noteOn (3, 52, 0.5f);
        float buf[64];
        auto run = [&] (float seconds) {
            for (int b = 0; b < (int) (seconds * 48000.0f / 64.0f); ++b)
            {
                for (int v = 0; v < kNumVoices; ++v)
                    e.setSensor (v, r.voicePressure (v));
                e.process (nullptr, buf, 64);
            }
        };

        // Swell sensor 1 slowly while sensor 3 holds a light touch.
        for (int step = 0; step <= 20; ++step)
        {
            r.channelPressure (2, (float) step / 20.0f);
            r.channelPressure (3, 0.3f);
            run (0.05f);
        }
        run (0.5f);
        const float swelled = e.getVoiceLevel (0), light = e.getVoiceLevel (2);
        CHECK (swelled > 0.9f, "sensor 1 level %.3f", swelled);
        CHECK (light > 0.2f && light < 0.4f, "sensor 3 level %.3f", light);
        CHECK (e.getVoiceLevel (1) < 0.01f, "untouched sensor 2 %.3f", e.getVoiceLevel (1));
    });

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
