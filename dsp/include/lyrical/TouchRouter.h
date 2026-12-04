#pragma once

#include "Params.h"

#include <array>

namespace lyrical
{

// Turns MIDI touches into the eight sensor pressures.
//
// On the hardware, each sensor is a continuous pressure input: the finger's
// contact charges that voice's envelope, and the voice only knows how hard
// it is being touched right now. This class reproduces that per voice from
// MPE (one note per channel, channel pressure per note), polyphonic
// aftertouch, or plain velocity.
//
// Several notes may land on the same sensor (e.g. two fingers on an MPE
// surface); the sensor then sees the firmest of them, like two fingers on
// one plate.
class TouchRouter
{
public:
    enum class KeyMap { WhiteKeys = 0, Chromatic = 1 };

    enum class PressureMode
    {
        Mpe = 0,       // velocity until the note's first pressure message, then pressure only
        Keyboard = 1,  // the larger of velocity and aftertouch (for ordinary keyboards)
        Velocity = 2   // velocity only, pressure ignored
    };

    static constexpr int kMaxTouches = 32;

    void setKeyMap (KeyMap map, int lowestNote);
    void setPressureMode (PressureMode m) { mode = m; }

    // 0 = needs a firm touch, 0.5 = linear, 1 = very sensitive.
    void setSensitivity (float sensitivity01);

    // Sensor 0..7 for a MIDI note, or -1 if the note plays nothing.
    int voiceForNote (int note) const;

    // channel: 1..16, values normalised to 0..1.
    void noteOn (int channel, int note, float velocity);
    void noteOff (int channel, int note);
    void polyPressure (int channel, int note, float pressure);
    void channelPressure (int channel, float pressure);
    void allNotesOff();

    // Pressure on sensor `voice` after the sensitivity curve, 0..1.
    float voicePressure (int voice) const;

    int activeTouches() const;

private:
    struct Touch
    {
        bool active = false;
        int channel = 0, note = 0, voice = -1;
        float velocity = 0.0f;
        float pressure = 0.0f;
        bool hasPressure = false;
        unsigned age = 0;
    };

    float rawPressure (const Touch&) const;

    std::array<Touch, kMaxTouches> touches {};
    KeyMap keyMap = KeyMap::WhiteKeys;
    int lowest = 48;
    PressureMode mode = PressureMode::Mpe;
    float gamma = 1.0f;
    unsigned clock = 0;
};

} // namespace lyrical
