#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "lyrical/Params.h"

namespace lyrical::ids
{
// Pair names follow the panel: 12, 34, 56, 78. Groups: 1234, 5678.
inline const char* const kPairNames[kNumPairs]   { "12", "34", "56", "78" };
inline const char* const kGroupNames[kNumGroups] { "1234", "5678" };

inline juce::String tune (int voice)  { return "tune" + juce::String (voice + 1); }
inline juce::String sharp (int pair)  { return juce::String ("sharp") + kPairNames[pair]; }
inline juce::String mod (int pair)    { return juce::String ("mod") + kPairNames[pair]; }
inline juce::String source (int pair) { return juce::String ("src") + kPairNames[pair]; }
inline juce::String fast (int pair)   { return juce::String ("fast") + kPairNames[pair]; }
inline juce::String pan (int pair)    { return juce::String ("pan") + kPairNames[pair]; }
inline juce::String pitch (int group) { return juce::String ("pitch") + kGroupNames[group]; }
inline juce::String hold (int group)  { return juce::String ("hold") + kGroupNames[group]; }

inline const juce::String vibrato  = "vibrato";
inline const juce::String totalFb  = "totalFb";
inline const juce::String ring     = "ring";
inline const juce::String lfoA     = "lfoFreqA";
inline const juce::String lfoB     = "lfoFreqB";
inline const juce::String lfoAnd   = "lfoAnd";
inline const juce::String lfoLink  = "lfoLink";
inline juce::String delayTime (int k) { return "delayTime" + juce::String (k + 1); }
inline juce::String delayMod (int k)  { return "delayMod" + juce::String (k + 1); }
inline const juce::String delaySelf   = "delaySelf";
inline const juce::String delaySquare = "delaySquare";
inline const juce::String delayFb     = "delayFb";
inline const juce::String delayMix    = "delayMix";
inline const juce::String drive       = "drive";
inline const juce::String distMix     = "distMix";
inline const juce::String volume      = "volume";

// Playing / MIDI settings
inline const juce::String keyMap       = "keyMap";
inline const juce::String lowestNote   = "lowestNote";
inline const juce::String pressureMode = "pressureMode";
inline const juce::String sensitivity  = "sensitivity";

inline const juce::StringArray kLowestNoteNames { "C1", "C2", "C3", "C4" };
inline int lowestNoteFromIndex (int index) { return 24 + 12 * index; }
} // namespace lyrical::ids

namespace lyrical
{
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

// Cached raw parameter pointers, read lock-free on the audio thread.
class ParamReader
{
public:
    explicit ParamReader (juce::AudioProcessorValueTreeState& state);
    void read (Params& p) const;

    struct Playing { int keyMap = 0, lowestNote = 48, pressureMode = 0; float sensitivity = 0.5f; };
    Playing readPlaying() const;

private:
    using Ptr = std::atomic<float>*;
    Ptr tune[kNumVoices] {}, sharp[kNumPairs] {}, mod[kNumPairs] {}, source[kNumPairs] {}, fast[kNumPairs] {}, pan[kNumPairs] {};
    Ptr pitch[kNumGroups] {}, hold[kNumGroups] {};
    Ptr vibrato {}, totalFb {}, ring {}, lfoA {}, lfoB {}, lfoAnd {}, lfoLink {};
    Ptr delayTime[2] {}, delayMod[2] {}, delaySelf {}, delaySquare {}, delayFb {}, delayMix {};
    Ptr drive {}, distMix {}, volume {};
    Ptr keyMap {}, lowestNote {}, pressureMode {}, sensitivity {};
};
} // namespace lyrical
