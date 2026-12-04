#pragma once

// Control state for the Lyrical engine. Every continuous value is normalised
// to 0..1 (knob position); the engine applies the tapers and ranges.
//
// Topology (from the reference manual):
//   8 voices -> 4 pairs (12, 34, 56, 78) -> 2 groups (1234, 5678).
//   Per voice : TUNE
//   Per pair  : SHARP, MOD, modulation source switch, FAST
//   Per group : PITCH, HOLD
//   Global    : VIBRATO, TOTAL FB, FM structure (ring) switch,
//               Hyper LFO, Mod Delay, Distortion.

namespace lyrical
{

constexpr int kNumVoices = 8;
constexpr int kNumPairs  = 4;
constexpr int kNumGroups = 2;

// Three-position modulation source switch for each voice pair.
enum class ModSource : int
{
    Off = 0,       // centre position: MOD knob has no effect
    Neighbour = 1, // up: FM from the neighbouring pair (see ring switch)
    Lfo = 2        // down: Hyper LFO, or the instrument's output when TOTAL FB is on
};

struct Params
{
    // Voices
    float     tune[kNumVoices] { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };
    float     sharp[kNumPairs] { 0.2f, 0.2f, 0.2f, 0.2f };
    float     mod[kNumPairs]   { 0.3f, 0.3f, 0.3f, 0.3f };
    ModSource modSource[kNumPairs] { ModSource::Off, ModSource::Off, ModSource::Off, ModSource::Off };
    bool      fast[kNumPairs]  { false, false, false, false };
    float     pan[kNumPairs]   { 0.0f, 0.0f, 0.0f, 0.0f }; // -1 = left, 0 = centre, +1 = right

    float pitch[kNumGroups] { 0.9f, 0.9f }; // "close to maximum is the normal position"
    float hold[kNumGroups]  { 0.0f, 0.0f };

    bool vibrato = false;
    bool totalFb = false;
    bool ring    = false; // FM structure switch: false = two loops (12<->34, 56<->78),
                          //                      true  = one ring (12->34->56->78->12)

    // Hyper LFO
    float lfoFreqA = 0.35f;
    float lfoFreqB = 0.45f;
    bool  lfoAnd   = false; // false = OR (A + B), true = AND (A * B)
    bool  lfoLink  = false; // soft FM of B by A

    // Mod delay
    float delayTime[2] { 0.55f, 0.68f };
    float delayMod[2]  { 0.0f, 0.0f };
    bool  delaySelf      = false; // true = SELF modulation, false = LFO
    bool  delayLfoSquare = false; // true = square (AND formula), false = triangle (A + B)
    float delayFb  = 0.35f;
    float delayMix = 0.3f;

    // Distortion / output
    float drive   = 0.3f;
    float distMix = 0.0f;
    float volume  = 0.7f;
};

} // namespace lyrical
