#include "Parameters.h"

#include "lyrical/Engine.h"

namespace lyrical
{
namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

    juce::String percent (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }

    void addKnob (Layout& layout, const juce::String& id, const juce::String& name, float def,
                  std::function<juce::String (float, int)> toText = percent)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (0.0f, 1.0f), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (std::move (toText))));
    }

    void addBool (Layout& layout, const juce::String& id, const juce::String& name, bool def,
                  const juce::String& offText, const juce::String& onText)
    {
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { id, 1 }, name, def,
            juce::AudioParameterBoolAttributes().withStringFromValueFunction (
                [offText, onText] (bool v, int) { return v ? onText : offText; })));
    }

    juce::String hzText (float hz)
    {
        return hz < 10.0f ? juce::String (hz, 2) + " Hz"
             : hz < 1000.0f ? juce::String (hz, 1) + " Hz"
                            : juce::String (hz / 1000.0f, 2) + " kHz";
    }
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    Layout layout;

    // Default voicing: A1 E2 | A2 C3 | E3 G3 | C4 E4 (PITCH at its normal position).
    constexpr float defaultHz[kNumVoices] { 55.0f, 82.41f, 110.0f, 130.81f, 164.81f, 196.0f, 261.63f, 329.63f };

    for (int v = 0; v < kNumVoices; ++v)
        addKnob (layout, ids::tune (v), "Tune " + juce::String (v + 1), Engine::hzToTune (v, defaultHz[v]),
                 [v] (float x, int) { return hzText (Engine::tuneToHz (v, x)); });

    for (int p = 0; p < kNumPairs; ++p)
    {
        const juce::String pair = ids::kPairNames[p];
        addKnob (layout, ids::sharp (p), "Sharp " + pair, 0.2f);
        addKnob (layout, ids::mod (p), "Mod " + pair, 0.3f);
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { ids::source (p), 1 }, "Mod Source " + pair,
            juce::StringArray { "Off", "FM", "LFO" }, 0));
        addBool (layout, ids::fast (p), "Fast " + pair, false, "Normal", "Fast");
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { ids::pan (p), 1 }, "Pan " + pair, juce::NormalisableRange<float> (-1.0f, 1.0f), 0.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
                const int amount = juce::roundToInt (std::abs (v) * 100.0f);
                return amount == 0 ? juce::String ("C") : juce::String (v < 0 ? "L " : "R ") + juce::String (amount);
            })));
    }

    for (int g = 0; g < kNumGroups; ++g)
    {
        const juce::String group = ids::kGroupNames[g];
        addKnob (layout, ids::pitch (g), "Pitch " + group, 0.9f, [] (float x, int) {
            const float semis = (x - 0.9f) * 30.0f;
            return (semis >= 0 ? "+" : "") + juce::String (semis, 1) + " st";
        });
        addKnob (layout, ids::hold (g), "Hold " + group, 0.0f);
    }

    addBool (layout, ids::vibrato, "Vibrato", false, "Off", "On");
    addBool (layout, ids::totalFb, "Total FB", false, "Off", "On");
    addBool (layout, ids::ring, "FM Structure", false, "Two loops", "Ring 34>56 78>12");

    auto lfoText = [] (float x, int) { return hzText (Engine::lfoFreqToHz (x)); };
    addKnob (layout, ids::lfoA, "LFO Freq A", 0.35f, lfoText);
    addKnob (layout, ids::lfoB, "LFO Freq B", 0.45f, lfoText);
    addBool (layout, ids::lfoAnd, "LFO AND/OR", false, "OR (A+B)", "AND (AxB)");
    addBool (layout, ids::lfoLink, "LFO Link", false, "Off", "On");

    auto msText = [] (float x, int) {
        const float s = Engine::delayTimeToSeconds (x);
        return s < 1.0f ? juce::String (s * 1000.0f, 1) + " ms" : juce::String (s, 2) + " s";
    };
    addKnob (layout, ids::delayTime (0), "Delay Time 1", 0.55f, msText);
    addKnob (layout, ids::delayTime (1), "Delay Time 2", 0.68f, msText);
    addKnob (layout, ids::delayMod (0), "Delay Mod 1", 0.0f);
    addKnob (layout, ids::delayMod (1), "Delay Mod 2", 0.0f);
    addBool (layout, ids::delaySelf, "Delay Mod Source", false, "LFO", "Self");
    addBool (layout, ids::delaySquare, "Delay LFO Wave", false, "Triangle", "Square");
    addKnob (layout, ids::delayFb, "Delay Feedback", 0.35f);
    addKnob (layout, ids::delayMix, "Delay Mix", 0.3f);

    addKnob (layout, ids::drive, "Drive", 0.3f);
    addKnob (layout, ids::distMix, "Distortion Mix", 0.0f);
    addKnob (layout, ids::volume, "Volume", 0.7f);

    // Playing settings: how MIDI notes and pressure reach the eight sensors.
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ids::keyMap, 1 }, "Key Map", juce::StringArray { "White keys", "Chromatic" }, 0));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ids::lowestNote, 1 }, "Lowest Note", ids::kLowestNoteNames, 2));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ids::pressureMode, 1 }, "Pressure Source",
        juce::StringArray { "MPE pressure", "Velocity + aftertouch", "Velocity only" }, 0));
    addKnob (layout, ids::sensitivity, "Pressure Sensitivity", 0.5f);

    return layout;
}

//==============================================================================
ParamReader::ParamReader (juce::AudioProcessorValueTreeState& s)
{
    auto get = [&s] (const juce::String& id) {
        auto* p = s.getRawParameterValue (id);
        jassert (p != nullptr);
        return p;
    };

    for (int v = 0; v < kNumVoices; ++v)
        tune[v] = get (ids::tune (v));
    for (int p = 0; p < kNumPairs; ++p)
    {
        sharp[p] = get (ids::sharp (p));
        mod[p] = get (ids::mod (p));
        source[p] = get (ids::source (p));
        fast[p] = get (ids::fast (p));
        pan[p] = get (ids::pan (p));
    }
    for (int g = 0; g < kNumGroups; ++g)
    {
        pitch[g] = get (ids::pitch (g));
        hold[g] = get (ids::hold (g));
    }
    vibrato = get (ids::vibrato);
    totalFb = get (ids::totalFb);
    ring = get (ids::ring);
    lfoA = get (ids::lfoA);
    lfoB = get (ids::lfoB);
    lfoAnd = get (ids::lfoAnd);
    lfoLink = get (ids::lfoLink);
    for (int k = 0; k < 2; ++k)
    {
        delayTime[k] = get (ids::delayTime (k));
        delayMod[k] = get (ids::delayMod (k));
    }
    delaySelf = get (ids::delaySelf);
    delaySquare = get (ids::delaySquare);
    delayFb = get (ids::delayFb);
    delayMix = get (ids::delayMix);
    drive = get (ids::drive);
    distMix = get (ids::distMix);
    volume = get (ids::volume);
    keyMap = get (ids::keyMap);
    lowestNote = get (ids::lowestNote);
    pressureMode = get (ids::pressureMode);
    sensitivity = get (ids::sensitivity);
}

void ParamReader::read (Params& p) const
{
    auto f = [] (Ptr x) { return x->load (std::memory_order_relaxed); };
    auto b = [&f] (Ptr x) { return f (x) >= 0.5f; };

    for (int v = 0; v < kNumVoices; ++v)
        p.tune[v] = f (tune[v]);
    for (int k = 0; k < kNumPairs; ++k)
    {
        p.sharp[k] = f (sharp[k]);
        p.mod[k] = f (mod[k]);
        p.modSource[k] = (ModSource) juce::jlimit (0, 2, juce::roundToInt (f (source[k])));
        p.fast[k] = b (fast[k]);
        p.pan[k] = f (pan[k]);
    }
    for (int g = 0; g < kNumGroups; ++g)
    {
        p.pitch[g] = f (pitch[g]);
        p.hold[g] = f (hold[g]);
    }
    p.vibrato = b (vibrato);
    p.totalFb = b (totalFb);
    p.ring = b (ring);
    p.lfoFreqA = f (lfoA);
    p.lfoFreqB = f (lfoB);
    p.lfoAnd = b (lfoAnd);
    p.lfoLink = b (lfoLink);
    for (int k = 0; k < 2; ++k)
    {
        p.delayTime[k] = f (delayTime[k]);
        p.delayMod[k] = f (delayMod[k]);
    }
    p.delaySelf = b (delaySelf);
    p.delayLfoSquare = b (delaySquare);
    p.delayFb = f (delayFb);
    p.delayMix = f (delayMix);
    p.drive = f (drive);
    p.distMix = f (distMix);
    p.volume = f (volume);
}

ParamReader::Playing ParamReader::readPlaying() const
{
    Playing out;
    out.keyMap = juce::roundToInt (keyMap->load (std::memory_order_relaxed));
    out.lowestNote = ids::lowestNoteFromIndex (juce::roundToInt (lowestNote->load (std::memory_order_relaxed)));
    out.pressureMode = juce::roundToInt (pressureMode->load (std::memory_order_relaxed));
    out.sensitivity = sensitivity->load (std::memory_order_relaxed);
    return out;
}
} // namespace lyrical
