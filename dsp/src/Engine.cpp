#include "lyrical/Engine.h"

#include <algorithm>
#include <cmath>

namespace lyrical
{

using namespace dsp;

namespace
{
    // TUNE ranges. Voices 1-2 are the bass pair, 7-8 sit an octave above 3-6.
    constexpr float kTuneLo[kNumVoices] { 14.0f, 14.0f, 28.0f, 28.0f, 28.0f, 28.0f, 56.0f, 56.0f };
    constexpr float kTuneSpan = 100.0f; // each TUNE knob covers ~6.6 octaves

    // FM source pair for each pair (indices 0..3 = pairs 12, 34, 56, 78).
    constexpr int kLocalSource[kNumPairs] { 1, 0, 3, 2 }; // two loops: 12<->34, 56<->78
    constexpr int kRingSource[kNumPairs]  { 3, 0, 1, 2 }; // ring: 78->12, 12->34, 34->56, 56->78

    constexpr float kFmDepthHz      = 900.0f;  // linear FM, so low voices are the most sensitive
    constexpr float kVibratoDepth   = 0.0075f; // ~13 cents
    constexpr float kEnvPitch       = 0.03f;   // envelope lifts pitch by up to ~50 cents
    constexpr float kSagDepth       = 0.006f;  // loudness pulls pitch down slightly
    constexpr float kCrosstalk      = 0.0015f; // the whole mix wobbles every voice
    constexpr float kBleed          = 0.0015f; // closed voices still leak (-56 dB)
    constexpr float kNoiseFloor     = 0.0003f; // there is no final VCA: never silent
    constexpr float kMaxDelaySec    = 2.5f;
    constexpr float kDistBias       = 0.25f;   // asymmetric clipping -> even harmonics

    float pairSensorThreshold (bool fast) { return fast ? 0.3f : 0.02f; }
}

//==============================================================================
float Engine::tuneToHz (int voice, float tune)
{
    return kTuneLo[voice] * std::pow (kTuneSpan, clamp01 (tune));
}

float Engine::hzToTune (int voice, float hz)
{
    return clamp01 (std::log (hz / kTuneLo[voice]) / std::log (kTuneSpan));
}

float Engine::pitchToRatio (float pitch)
{
    // 0.9 is unity; the knob reaches 27 semitones down and 3 up.
    return std::exp2 ((clamp01 (pitch) - 0.9f) * 30.0f / 12.0f);
}

float Engine::delayTimeToSeconds (float time)
{
    return 0.002f * std::pow (600.0f, clamp01 (time)); // 2 ms .. 1.2 s
}

float Engine::lfoFreqToHz (float freq)
{
    return 0.03f * std::pow (4000.0f, clamp01 (freq)); // 0.03 Hz .. 120 Hz
}

//==============================================================================
Engine::Engine()
{
    prepare (48000.0, 512);
}

void Engine::prepare (double hostSampleRate, int /*maxBlockSize*/)
{
    fsH = hostSampleRate;
    os  = fsH <= 50000.0 ? 4 : (fsH <= 100000.0 ? 2 : 1);
    fsI = fsH * os;
    invFsI = (float) (1.0 / fsI);

    const float fsCtl = (float) fsI / (float) kControlInterval;
    coefKnob     = onePoleCoef (0.02f, fsCtl);
    coefTune     = onePoleCoef (0.03f, fsCtl);
    coefTime     = onePoleCoef (0.12f, fsCtl); // delay chips glide when the time knob moves
    coefPressure = onePoleCoef (0.003f, (float) fsI);
    coefLfoSlew  = onePoleCoef (0.0015f, (float) fsI); // the analogue LFO sum has a gradient
    coefSag      = onePoleCoefHz (8.0f, (float) fsI);
    coefSelf     = onePoleCoefHz (3000.0f, (float) fsI);
    coefDistTone = onePoleCoefHz (6500.0f, (float) fsI);

    for (auto& l : line)
        l.allocate ((int) std::ceil (kMaxDelaySec * fsI) + 8);

    for (auto& d : lineDc)
        d.setCutoff (20.0f, (float) fsI);
    const double decimCut = std::min (18000.0, 0.4 * fsH);
    for (int c = 0; c < 2; ++c)
    {
        distDc[c].setCutoff (15.0f, (float) fsI);
        outDc[c].setCutoff (8.0f, (float) fsH);
        decimator[c].setup (fsI, decimCut);

        // Voicing for live use: a little more low end, softer highs.
        lowShelf[c].setShelf (fsH, 140.0, 3.5, false);
        highShelf[c].setShelf (fsH, 5500.0, -3.5, true);
    }
    for (auto& d : pairDecimator)
        d.setup (fsI, decimCut);

    // Slow analogue drift: low-passed noise scaled to roughly +-0.15 %.
    driftCoef  = onePoleCoefHz (0.3f, (float) fsI);
    driftScale = 0.0015f / (0.577f * std::sqrt (driftCoef * 0.5f));

    reset();
}

void Engine::reset()
{
    // Jump smoothers to their targets so a fresh instance does not sweep.
    for (int p = 0; p < kNumPairs; ++p)
    {
        sm.sharp[p] = target.sharp[p];
        sm.mod[p]   = target.mod[p];
        sm.pan[p]   = target.pan[p];
    }
    for (int g = 0; g < kNumGroups; ++g)
    {
        sm.pitch[g] = target.pitch[g];
        sm.hold[g]  = target.hold[g];
    }
    sm.lfoA = target.lfoFreqA;
    sm.lfoB = target.lfoFreqB;
    for (int k = 0; k < 2; ++k)
    {
        sm.delayTime[k] = target.delayTime[k];
        sm.delayMod[k]  = target.delayMod[k];
    }
    sm.delayFb  = target.delayFb;
    sm.delayMix = target.delayMix;
    sm.drive    = target.drive;
    sm.distMix  = target.distMix;
    sm.volume   = target.volume;

    Rng seeder (0xC0FFEEu);
    for (int i = 0; i < kNumVoices; ++i)
    {
        auto& v = voices[(size_t) i];
        v = Voice {};
        v.tune = target.tune[i];
        v.phase = seeder.unipolar();
        v.vibPhase = seeder.unipolar();
        v.vibRate = 4.3f + 1.8f * seeder.unipolar(); // eight independent vibrato generators
        sensorTarget[i] = 0.0f;
    }

    std::fill (std::begin (pairOut), std::end (pairOut), 0.0f);
    lfoPhaseA = lfoPhaseB = 0.0f;
    lfoSlew = {};
    lfoSquareSlew = {};
    mixPrev = 0.0f;
    sag = {};

    for (int k = 0; k < 2; ++k)
    {
        line[k].reset();
        lineLp1[k] = {};
        lineLp2[k] = {};
        selfLp[k] = {};
        lineDc[k].reset();
        lineOut[k] = 0.0f;
    }
    for (int c = 0; c < 2; ++c)
    {
        distTone[c] = {};
        distDc[c].reset();
        decimator[c].reset();
        lowShelf[c].reset();
        highShelf[c].reset();
        outDc[c].reset();
    }
    for (auto& d : pairDecimator)
        d.reset();
    totalOut = 0.0f;

    controlCounter = 0;
    controlTick();
}

void Engine::setSensor (int voice, float pressure)
{
    if (voice >= 0 && voice < kNumVoices)
        sensorTarget[voice] = clamp01 (pressure);
}

//==============================================================================
void Engine::controlTick()
{
    const auto& t = target;
    auto smooth = [] (float& s, float tgt, float c) { s += c * (tgt - s); };

    for (int p = 0; p < kNumPairs; ++p)
    {
        smooth (sm.sharp[p], t.sharp[p], coefKnob);
        smooth (sm.mod[p], t.mod[p], coefKnob);
        smooth (sm.pan[p], t.pan[p], coefKnob);
    }
    for (int g = 0; g < kNumGroups; ++g)
    {
        smooth (sm.pitch[g], t.pitch[g], coefTune);
        smooth (sm.hold[g], t.hold[g], coefKnob);
    }
    smooth (sm.lfoA, t.lfoFreqA, coefKnob);
    smooth (sm.lfoB, t.lfoFreqB, coefKnob);
    for (int k = 0; k < 2; ++k)
    {
        smooth (sm.delayTime[k], t.delayTime[k], coefTime);
        smooth (sm.delayMod[k], t.delayMod[k], coefKnob);
    }
    smooth (sm.delayFb, t.delayFb, coefKnob);
    smooth (sm.delayMix, t.delayMix, coefKnob);
    smooth (sm.drive, t.drive, coefKnob);
    smooth (sm.distMix, t.distMix, coefKnob);
    smooth (sm.volume, t.volume, coefKnob);

    const float fs = (float) fsI;

    for (int i = 0; i < kNumVoices; ++i)
    {
        auto& v = voices[(size_t) i];
        smooth (v.tune, t.tune[i], coefTune);
        dv.baseHz[i] = tuneToHz (i, v.tune) * pitchToRatio (sm.pitch[i / 4]);

        // Light touch -> slow attack; firm touch -> fast attack.
        const float lightness = 1.0f - v.pressure;
        dv.attackCoef[i] = onePoleCoef (0.004f + 0.3f * lightness * lightness, fs);
    }

    for (int p = 0; p < kNumPairs; ++p)
    {
        const bool fast = t.fast[p];
        dv.releaseCoef[p] = onePoleCoef (fast ? 0.05f : 0.9f, fs);
        dv.threshold[p] = pairSensorThreshold (fast);

        // FAST pairs need a higher HOLD setting before they start to sound.
        float h = sm.hold[p / 2];
        if (fast)
            h = std::max (0.0f, (h - 0.4f) / 0.6f);
        dv.holdLevel[p] = h * std::sqrt (h);

        dv.shapeGain[p] = 40.0f * sm.sharp[p] * sm.sharp[p];
        dv.fmDepthHz[p] = sm.mod[p] * sm.mod[p] * kFmDepthHz;

        // Balance law: centre is full level on both sides (identical to the
        // original mono instrument); turning toward one side fades the other.
        const float pan = std::clamp (sm.pan[p], -1.0f, 1.0f);
        dv.panL[p] = std::min (1.0f, 1.0f - pan);
        dv.panR[p] = std::min (1.0f, 1.0f + pan);
    }

    dv.lfoHzA = lfoFreqToHz (sm.lfoA);
    dv.lfoHzB = lfoFreqToHz (sm.lfoB);

    for (int k = 0; k < 2; ++k)
    {
        const float sec = delayTimeToSeconds (sm.delayTime[k]);
        dv.delayBase[k] = sec * fs;
        dv.delayDepth[k] = 1.6f * sm.delayMod[k] * sm.delayMod[k];

        // Lo-fi delay chip: longer time -> lower clock -> darker and noisier.
        const float cut = std::clamp (9000.0f * std::sqrt (0.05f / sec), 1600.0f, 12000.0f);
        dv.lineCut[k] = onePoleCoefHz (cut, fs);
        dv.lineNoise[k] = 0.0008f + 0.01f * std::max (0.0f, (sec - 0.25f) / 0.95f);
    }

    // Cross-feedback loop gain passes unity just over the middle of the knob.
    dv.fbGain    = 1.85f * sm.delayFb;
    dv.delayMix  = sm.delayMix;
    dv.driveGain = 1.0f + 60.0f * sm.drive * sm.drive;
    dv.distMix   = sm.distMix;
    dv.outGain   = 1.6f * sm.volume * sm.volume;
}

//==============================================================================
Engine::Frame Engine::renderInternal (float ext)
{
    if (--controlCounter <= 0)
    {
        controlTick();
        controlCounter = kControlInterval;
    }

    const auto& t = target;

    //--- Hyper LFO -------------------------------------------------------------
    const float triA = 1.0f - 4.0f * std::fabs (lfoPhaseA - 0.5f);
    const float triB = 1.0f - 4.0f * std::fabs (lfoPhaseB - 0.5f);
    float hzB = dv.lfoHzB;
    if (t.lfoLink)
        hzB *= std::exp2 (0.8f * triA); // soft FM: A modulates B

    lfoPhaseA += dv.lfoHzA * invFsI;
    lfoPhaseB += hzB * invFsI;
    lfoPhaseA -= std::floor (lfoPhaseA);
    lfoPhaseB -= std::floor (lfoPhaseB);

    const float sqA = lfoPhaseA < 0.5f ? 1.0f : 0.0f;
    const float sqB = lfoPhaseB < 0.5f ? 1.0f : 0.0f;
    const float slew = coefLfoSlew;
    const float lfoRaw = t.lfoAnd ? sqA * sqB : 0.5f * (sqA + sqB);
    lfoBipolar = 2.0f * lfoSlew.process (lfoRaw, slew) - 1.0f;
    delayLfoSquare = 2.0f * lfoSquareSlew.process (sqA * sqB, slew) - 1.0f;
    delayLfoTri = 0.5f * (triA + triB);

    //--- FM matrix -------------------------------------------------------------
    float fmHz[kNumPairs];
    for (int p = 0; p < kNumPairs; ++p)
    {
        float src = 0.0f;
        switch (t.modSource[p])
        {
            case ModSource::Neighbour: src = pairOut[t.ring ? kRingSource[p] : kLocalSource[p]]; break;
            case ModSource::Lfo:       src = t.totalFb ? 1.5f * totalOut : lfoBipolar; break;
            case ModSource::Off:       break;
        }
        fmHz[p] = dv.fmDepthHz[p] * src;
    }

    //--- Voices ----------------------------------------------------------------
    const float sagV = sag.process (std::fabs (mixPrev), coefSag);
    const float common = 1.0f - kSagDepth * sagV + kCrosstalk * mixPrev;

    float sum = 0.0f;
    float newPairOut[kNumPairs] {};

    for (int i = 0; i < kNumVoices; ++i)
    {
        auto& v = voices[(size_t) i];
        const int p = i / 2;

        // Envelope: the sensor charges it, release discharges it.
        v.pressure += coefPressure * (sensorTarget[i] - v.pressure);
        const float thr = dv.threshold[p];
        const float tgt = std::max (0.0f, (v.pressure - thr) / (1.0f - thr));
        v.env += (tgt > v.env ? dv.attackCoef[i] : dv.releaseCoef[p]) * (tgt - v.env);

        // HOLD sets a floor the envelope can only push above.
        v.level = std::max (std::max (v.env, dv.holdLevel[p]), kBleed);

        // Pitch: knob, vibrato, drift, envelope, sag, crosstalk, then linear FM.
        float vib = 0.0f;
        if (t.vibrato)
        {
            vib = kVibratoDepth * fastSin01 (v.vibPhase);
            v.vibPhase += v.vibRate * invFsI;
            if (v.vibPhase >= 1.0f)
                v.vibPhase -= 1.0f;
        }
        v.drift += driftCoef * (rng.bipolar() - v.drift);

        float hz = dv.baseHz[i] * (common + vib + driftScale * v.drift + kEnvPitch * v.env) + fmHz[p];
        hz = std::clamp (hz, 0.05f, 0.45f * (float) fsI);

        v.phase += hz * invFsI;
        if (v.phase >= 1.0f)
            v.phase -= 1.0f;

        // Triangle core, shaped toward square. The envelope is part of the
        // waveshaper: quieter voices are rounder.
        const float tri = 1.0f - 4.0f * std::fabs (v.phase - 0.5f);
        const float g = 1.0f + dv.shapeGain[p] * (0.35f + 0.65f * v.level);
        const float wave = fastTanh (g * tri) / fastTanh (g);

        v.out = wave * v.level;
        newPairOut[p] += v.out;
        sum += v.out;
    }
    std::copy (std::begin (newPairOut), std::end (newPairOut), std::begin (pairOut));

    mixPrev = 0.25f * sum;

    // Stereo mix: each pair panned. With every pan centred, both sides equal
    // the original mono mix.
    float sumL = 0.0f, sumR = 0.0f;
    for (int p = 0; p < kNumPairs; ++p)
    {
        sumL += dv.panL[p] * pairOut[p];
        sumR += dv.panR[p] * pairOut[p];
    }
    const float noise = kNoiseFloor * rng.bipolar();
    const float x[2] { 0.85f * fastTanh (0.25f * sumL) + ext + noise,
                       0.85f * fastTanh (0.25f * sumR) + ext + noise };

    //--- Mod delay (two lines, cross-fed) --------------------------------------
    for (int k = 0; k < 2; ++k)
    {
        float m;
        if (t.delaySelf)
            // The line's own output wobbles its clock. Kept shallow: deeper
            // self-modulation scatters the loop's energy and kills resonances.
            m = 0.15f * selfLp[k].process (lineOut[k], coefSelf);
        else
            m = t.delayLfoSquare ? delayLfoSquare : delayLfoTri;

        const float d = dv.delayBase[k] * std::exp (dv.delayDepth[k] * std::clamp (m, -1.5f, 1.5f));
        lineOut[k] = line[k].read (d);
    }

    for (int k = 0; k < 2; ++k)
    {
        // Left feeds line 1, right feeds line 2; the cross-feedback still
        // couples the two lines into one resonant loop.
        float in = x[k] + dv.fbGain * lineOut[1 - k];
        in = lineLp1[k].process (in, dv.lineCut[k]);
        in = lineLp2[k].process (in, dv.lineCut[k]);
        in = lineDc[k].process (in);
        in = fastTanh (0.9f * in) / 0.9f;
        in += dv.lineNoise[k] * rng.bipolar();
        line[k].write (in);
    }

    Frame f;
    static const float biasOffset = fastTanh (kDistBias);
    float z[2];
    for (int c = 0; c < 2; ++c)
    {
        // Line 1 returns on the left, line 2 on the right. Their average is the
        // original mono delay output.
        const float y = x[c] * (1.0f - dv.delayMix) + 1.3f * lineOut[c] * dv.delayMix;

        //--- Distortion --------------------------------------------------------
        float dist = fastTanh (dv.driveGain * y + kDistBias) - biasOffset;
        dist = distDc[c].process (dist);
        dist = distTone[c].process (dist, coefDistTone);
        z[c] = y * (1.0f - dv.distMix) + 0.8f * dist * dv.distMix;
    }

    totalOut = 0.5f * (z[0] + z[1]); // TOTAL FB hears the mono output
    f.left = z[0];
    f.right = z[1];
    for (int p = 0; p < kNumPairs; ++p)
        f.pair[p] = pairOut[p];
    return f;
}

void Engine::process (const float* extIn, float* left, float* right, float* const* pairOuts, int n)
{
    for (int s = 0; s < n; ++s)
    {
        const float ext = extIn != nullptr ? extIn[s] : 0.0f;
        float dec[2] {}, decPair[kNumPairs] {};
        for (int o = 0; o < os; ++o)
        {
            const Frame f = renderInternal (ext);
            dec[0] = decimator[0].process (f.left);
            dec[1] = decimator[1].process (f.right);
            if (pairOuts != nullptr)
                for (int p = 0; p < kNumPairs; ++p)
                    if (pairOuts[p] != nullptr)
                        decPair[p] = pairDecimator[p].process (f.pair[p]);
        }

        for (int c = 0; c < 2; ++c)
        {
            float y = lowShelf[c].process (dec[c]);
            y = highShelf[c].process (y);
            y = outDc[c].process (y) * dv.outGain;
            dec[c] = fastTanh (y); // balanced output: loud, never harsh-clipped
        }
        if (left != nullptr)  left[s] = dec[0];
        if (right != nullptr) right[s] = dec[1];

        // Direct outs: the pair's dry voices at a fixed level (two full voices
        // just reach full scale), independent of VOLUME and the effects.
        if (pairOuts != nullptr)
            for (int p = 0; p < kNumPairs; ++p)
                if (pairOuts[p] != nullptr)
                    pairOuts[p][s] = fastTanh (0.5f * decPair[p]);
    }
}

void Engine::process (const float* extIn, float* out, int n)
{
    constexpr int chunk = 64;
    float l[chunk], r[chunk];
    for (int pos = 0; pos < n; pos += chunk)
    {
        const int len = std::min (chunk, n - pos);
        process (extIn != nullptr ? extIn + pos : nullptr, l, r, nullptr, len);
        for (int i = 0; i < len; ++i)
            out[pos + i] = 0.5f * (l[i] + r[i]);
    }
}

} // namespace lyrical
