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

private:
    using Ptr = std::atomic<float>*;
    Ptr tune[kNumVoices] {}, sharp[kNumPairs] {}, mod[kNumPairs] {}, source[kNumPairs] {}, fast[kNumPairs] {};
    Ptr pitch[kNumGroups] {}, hold[kNumGroups] {};
    Ptr vibrato {}, totalFb {}, ring {}, lfoA {}, lfoB {}, lfoAnd {}, lfoLink {};
    Ptr delayTime[2] {}, delayMod[2] {}, delaySelf {}, delaySquare {}, delayFb {}, delayMix {};
    Ptr drive {}, distMix {}, volume {};
};
} // namespace lyrical
