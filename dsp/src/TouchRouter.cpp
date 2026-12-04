#include "lyrical/TouchRouter.h"

#include <algorithm>
#include <cmath>

namespace lyrical
{
namespace
{
    bool isWhiteKey (int note)
    {
        switch (((note % 12) + 12) % 12)
        {
            case 0: case 2: case 4: case 5: case 7: case 9: case 11: return true;
            default: return false;
        }
    }
}

void TouchRouter::setKeyMap (KeyMap map, int lowestNote)
{
    keyMap = map;
    lowest = std::clamp (lowestNote, 0, 127);
}

void TouchRouter::setSensitivity (float s)
{
    // Exponent applied to pressure: 2.5 (firm) .. 1 (linear) .. 0.4 (sensitive).
    gamma = std::exp2 ((0.5f - std::clamp (s, 0.0f, 1.0f)) * 2.6f);
}

int TouchRouter::voiceForNote (int note) const
{
    if (note < lowest || note > 127)
        return -1;

    if (keyMap == KeyMap::Chromatic)
    {
        const int v = note - lowest;
        return v < kNumVoices ? v : -1;
    }

    if (! isWhiteKey (note))
        return -1;

    int v = 0;
    for (int n = lowest; n < note; ++n)
        if (isWhiteKey (n))
            ++v;
    return v < kNumVoices ? v : -1;
}

void TouchRouter::noteOn (int channel, int note, float velocity)
{
    const int voice = voiceForNote (note);
    if (voice < 0)
        return;

    // Retrigger of a note already held on this channel reuses its slot.
    Touch* slot = nullptr;
    for (auto& t : touches)
        if (t.active && t.channel == channel && t.note == note)
            slot = &t;

    if (slot == nullptr)
        for (auto& t : touches)
            if (! t.active) { slot = &t; break; }

    if (slot == nullptr) // all slots busy: steal the oldest touch
        slot = &*std::min_element (touches.begin(), touches.end(),
                                   [] (const Touch& a, const Touch& b) { return a.age < b.age; });

    *slot = Touch {};
    slot->active = true;
    slot->channel = channel;
    slot->note = note;
    slot->voice = voice; // fixed for the note's lifetime, even if the key map changes
    slot->velocity = std::clamp (velocity, 0.0f, 1.0f);
    slot->age = ++clock;
}

void TouchRouter::noteOff (int channel, int note)
{
    for (auto& t : touches)
        if (t.active && t.channel == channel && t.note == note)
            t.active = false;
}

void TouchRouter::polyPressure (int channel, int note, float pressure)
{
    for (auto& t : touches)
        if (t.active && t.channel == channel && t.note == note)
        {
            t.pressure = std::clamp (pressure, 0.0f, 1.0f);
            t.hasPressure = true;
        }
}

void TouchRouter::channelPressure (int channel, float pressure)
{
    // In MPE every note has its own channel, so this is per-note pressure.
    // On an ordinary keyboard it applies to all notes held on the channel.
    for (auto& t : touches)
        if (t.active && t.channel == channel)
        {
            t.pressure = std::clamp (pressure, 0.0f, 1.0f);
            t.hasPressure = true;
        }
}

void TouchRouter::allNotesOff()
{
    for (auto& t : touches)
        t.active = false;
}

float TouchRouter::rawPressure (const Touch& t) const
{
    switch (mode)
    {
        case PressureMode::Mpe:      return t.hasPressure ? t.pressure : t.velocity;
        case PressureMode::Keyboard: return std::max (t.velocity, t.hasPressure ? t.pressure : 0.0f);
        case PressureMode::Velocity: return t.velocity;
    }
    return 0.0f;
}

float TouchRouter::voicePressure (int voice) const
{
    float p = 0.0f;
    for (const auto& t : touches)
        if (t.active && t.voice == voice)
            p = std::max (p, rawPressure (t));
    return p > 0.0f ? std::pow (p, gamma) : 0.0f;
}

int TouchRouter::activeTouches() const
{
    return (int) std::count_if (touches.begin(), touches.end(), [] (const Touch& t) { return t.active; });
}

} // namespace lyrical
