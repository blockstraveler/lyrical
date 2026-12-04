#pragma once

#include "DspUtil.h"
#include "Params.h"

#include <array>

namespace lyrical
{

// Lyrical: an 8-voice touch drone/FM instrument modelled on the published
// architecture of the Soma Lyra-8. Framework-free, real-time safe after
// prepare(). Stereo main output (each voice pair panned), plus a dry
// direct output for each voice pair.
//
// Signal flow (internal rate = host rate x oversampling factor):
//
//   sensors -> envelopes -> 8 voices (FM matrix, HOLD floor, SHARP shaper)
//           -> mixer (+ EXT IN) -> cross-fed modulated delay -> distortion
//           -> decimation -> output voicing EQ -> out
//   distortion output is fed back as the TOTAL FB modulation source.
class Engine
{
public:
    Engine();

    void prepare (double hostSampleRate, int maxBlockSize);
    void reset();

    // Call once per block (or sub-block); values are smoothed internally.
    void setParams (const Params& p) { target = p; }

    // Finger pressure on sensor `voice`, 0 = not touching, 1 = full contact.
    void setSensor (int voice, float pressure);

    // Renders n samples. extIn may be nullptr.
    // left/right: main stereo output (voices -> delay -> distortion).
    // pairOuts: optional array of kNumPairs pointers (or nullptr), each receiving
    // that pair's dry signal before the delay and distortion. Null entries are skipped.
    void process (const float* extIn, float* left, float* right, float* const* pairOuts, int n);

    // Mono convenience: (left + right) / 2.
    void process (const float* extIn, float* out, int n);

    // Current amplitude of each voice (envelope / HOLD), for metering.
    float getVoiceLevel (int voice) const { return voices[(size_t) voice].level; }

    double getInternalRate() const { return fsI; }
    int    getOversampling() const { return os; }

    // Mapping helpers (also used by UIs for readouts).
    static float tuneToHz (int voice, float tune);       // TUNE knob only
    static float hzToTune (int voice, float hz);
    static float pitchToRatio (float pitch);             // PITCH knob multiplier
    static float delayTimeToSeconds (float time);
    static float lfoFreqToHz (float freq);

private:
    struct Voice
    {
        float phase = 0.0f;
        float env = 0.0f;
        float level = 0.0f;
        float out = 0.0f;
        float pressure = 0.0f;       // smoothed sensor input
        float vibPhase = 0.0f;
        float vibRate = 5.0f;
        float drift = 0.0f;
        float tune = 0.5f;           // smoothed knob
    };

    struct Smoothed
    {
        float sharp[kNumPairs] {}, mod[kNumPairs] {}, pan[kNumPairs] {};
        float pitch[kNumGroups] {}, hold[kNumGroups] {};
        float lfoA = 0, lfoB = 0;
        float delayTime[2] {}, delayMod[2] {};
        float delayFb = 0, delayMix = 0, drive = 0, distMix = 0, volume = 0;
    };

    // Values derived from smoothed knobs, refreshed at control rate.
    struct Derived
    {
        float baseHz[kNumVoices] {};
        float attackCoef[kNumVoices] {};
        float releaseCoef[kNumPairs] {};
        float threshold[kNumPairs] {};
        float holdLevel[kNumPairs] {};
        float shapeGain[kNumPairs] {};
        float fmDepthHz[kNumPairs] {};
        float panL[kNumPairs] {}, panR[kNumPairs] {};
        float lfoHzA = 1, lfoHzB = 1;
        float delayBase[2] {}, delayDepth[2] {}, lineCut[2] {}, lineNoise[2] {};
        float fbGain = 0, delayMix = 0, driveGain = 1, distMix = 0, outGain = 1;
    };

    static constexpr int kControlInterval = 16;

    struct Frame
    {
        float left = 0.0f, right = 0.0f;
        float pair[kNumPairs] {};
    };

    void controlTick();
    Frame renderInternal (float ext);

    // configuration
    double fsH = 48000.0, fsI = 192000.0;
    int os = 4;
    float invFsI = 1.0f / 192000.0f;

    Params target;
    Smoothed sm;
    Derived dv;
    int controlCounter = 0;
    float sensorTarget[kNumVoices] {};
    float coefKnob = 0.0f, coefTune = 0.0f, coefTime = 0.0f, coefPressure = 0.0f;
    float coefLfoSlew = 0.0f, coefSag = 0.0f, coefSelf = 0.0f, coefDistTone = 0.0f;

    std::array<Voice, kNumVoices> voices;
    float pairOut[kNumPairs] {};

    // Hyper LFO
    float lfoPhaseA = 0.0f, lfoPhaseB = 0.0f;
    dsp::OnePole lfoSlew, lfoSquareSlew;
    float lfoBipolar = 0.0f, delayLfoSquare = 0.0f, delayLfoTri = 0.0f;

    // Mixer / organism
    float mixPrev = 0.0f;
    dsp::OnePole sag;
    float driftCoef = 0.0f, driftScale = 0.0f;

    // Delay
    dsp::DelayLine line[2];
    dsp::OnePole lineLp1[2], lineLp2[2], selfLp[2];
    dsp::DcBlocker lineDc[2];
    float lineOut[2] {};
    float delaySamples[2] {};

    // Distortion
    dsp::OnePole distTone[2];
    dsp::DcBlocker distDc[2];
    float totalOut = 0.0f; // post-distortion, for TOTAL FB

    // Output
    dsp::Butterworth8 decimator[2], pairDecimator[kNumPairs];
    dsp::Biquad lowShelf[2], highShelf[2];
    dsp::DcBlocker outDc[2];

    dsp::Rng rng { 0x1234567u };
};

} // namespace lyrical
