#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace lyrical;

namespace
{
// Factory programs, following the manual's learning steps. Each lists only
// the parameters that differ from the defaults.
struct Program
{
    const char* name;
    std::vector<std::pair<juce::String, float>> values;
};

const std::vector<Program>& programs()
{
    static const std::vector<Program> list {
        { "Organ", {} },
        { "FM Loops", { { "src12", 1 }, { "src34", 1 }, { "src56", 1 }, { "src78", 1 },
                        { "mod12", 0.5f }, { "mod34", 0.5f }, { "mod56", 0.5f }, { "mod78", 0.5f } } },
        { "FM Ring Drone", { { "src12", 1 }, { "src34", 1 }, { "src56", 1 }, { "src78", 1 }, { "ring", 1 },
                             { "mod12", 0.55f }, { "mod34", 0.45f }, { "mod56", 0.5f }, { "mod78", 0.4f },
                             { "hold1234", 0.55f }, { "delayMix", 0.4f } } },
        { "LFO Pulse", { { "src12", 2 }, { "src34", 2 }, { "src56", 2 }, { "src78", 2 },
                         { "mod12", 0.18f }, { "mod34", 0.18f }, { "mod56", 0.18f }, { "mod78", 0.18f },
                         { "lfoFreqA", 0.42f }, { "lfoFreqB", 0.5f }, { "lfoAnd", 1 },
                         { "hold1234", 0.5f }, { "hold5678", 0.5f }, { "vibrato", 1 } } },
        { "Reverb Space", { { "delayTime1", 0.62f }, { "delayTime2", 0.74f }, { "delayFb", 0.42f },
                            { "delayMix", 0.5f } } },
        { "Singing Delay", { { "delayFb", 0.58f }, { "delayMix", 0.55f }, { "delaySelf", 1 },
                             { "delayMod1", 0.25f }, { "delayMod2", 0.3f }, { "delayTime1", 0.5f } } },
        { "Organism", { { "src12", 2 }, { "src34", 1 }, { "src56", 2 }, { "src78", 1 }, { "ring", 1 },
                        { "totalFb", 1 }, { "mod12", 0.45f }, { "mod34", 0.45f }, { "mod56", 0.45f },
                        { "mod78", 0.45f }, { "hold1234", 0.45f }, { "hold5678", 0.45f },
                        { "delayFb", 0.5f }, { "delayMix", 0.45f }, { "delaySelf", 1 },
                        { "delayMod1", 0.2f }, { "delayMod2", 0.3f }, { "drive", 0.55f }, { "distMix", 0.6f } } },
    };
    return list;
}

constexpr int kWhiteKeysFromC3[kNumVoices] { 48, 50, 52, 53, 55, 57, 59, 60 };
} // namespace

//==============================================================================
LyricalProcessor::LyricalProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Ext In", juce::AudioChannelSet::stereo(), false)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "Lyrical", createParameterLayout()),
      reader (state)
{
    midiChannel.fill (0);
}

int LyricalProcessor::noteForVoice (int voice) { return kWhiteKeysFromC3[voice]; }

int LyricalProcessor::voiceForNote (int note)
{
    for (int v = 0; v < kNumVoices; ++v)
        if (kWhiteKeysFromC3[v] == note)
            return v;
    return -1;
}

bool LyricalProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    const auto in = layouts.getMainInputChannelSet();
    return in.isDisabled() || in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void LyricalProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto size = (size_t) juce::jmax (samplesPerBlock, 4096);
    extBuffer.assign (size, 0.0f);
    monoBuffer.assign (size, 0.0f);

    reader.read (params);
    engine.setParams (params);
    engine.prepare (sampleRate, samplesPerBlock);
    midiPressure.fill (0.0f);
}

void LyricalProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
    {
        if (const int v = voiceForNote (m.getNoteNumber()); v >= 0)
        {
            midiPressure[(size_t) v] = m.getFloatVelocity();
            midiChannel[(size_t) v] = m.getChannel();
        }
    }
    else if (m.isNoteOff())
    {
        if (const int v = voiceForNote (m.getNoteNumber()); v >= 0)
            midiPressure[(size_t) v] = 0.0f;
    }
    else if (m.isAftertouch())
    {
        // Polyphonic aftertouch: pressure is the finger on the sensor.
        if (const int v = voiceForNote (m.getNoteNumber()); v >= 0 && midiPressure[(size_t) v] > 0.0f)
            midiPressure[(size_t) v] = juce::jmax (0.01f, (float) m.getAfterTouchValue() / 127.0f);
    }
    else if (m.isChannelPressure())
    {
        // Channel / MPE pressure applies to held notes that arrived on this channel.
        const float p = juce::jmax (0.01f, (float) m.getChannelPressureValue() / 127.0f);
        for (int v = 0; v < kNumVoices; ++v)
            if (midiPressure[(size_t) v] > 0.0f && midiChannel[(size_t) v] == m.getChannel())
                midiPressure[(size_t) v] = p;
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        midiPressure.fill (0.0f);
    }
}

void LyricalProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();

    if ((size_t) n > monoBuffer.size()) // host exceeded its announced block size
    {
        monoBuffer.resize ((size_t) n);
        extBuffer.resize ((size_t) n);
    }

    reader.read (params);
    engine.setParams (params);

    // EXT IN: sum the input bus to mono before the output overwrites it.
    const float* ext = nullptr;
    auto in = getBusBuffer (buffer, true, 0);
    if (in.getNumChannels() > 0)
    {
        const float gain = 1.0f / (float) in.getNumChannels();
        juce::FloatVectorOperations::copyWithMultiply (extBuffer.data(), in.getReadPointer (0), gain, n);
        for (int c = 1; c < in.getNumChannels(); ++c)
            juce::FloatVectorOperations::addWithMultiply (extBuffer.data(), in.getReadPointer (c), gain, n);
        ext = extBuffer.data();
    }

    // Render in segments split at MIDI events so touches land sample-accurately.
    auto event = midi.cbegin();
    int pos = 0;
    while (pos < n)
    {
        while (event != midi.cend() && (*event).samplePosition <= pos)
        {
            handleMidi ((*event).getMessage());
            ++event;
        }
        const int end = event != midi.cend() ? juce::jmin (n, (*event).samplePosition) : n;

        for (int v = 0; v < kNumVoices; ++v)
            engine.setSensor (v, juce::jmax (midiPressure[(size_t) v], guiPressure[(size_t) v].load()));

        engine.process (ext != nullptr ? ext + pos : nullptr, monoBuffer.data() + pos, end - pos);
        pos = end;
    }
    while (event != midi.cend()) // events stamped at or past the block end
    {
        handleMidi ((*event).getMessage());
        ++event;
    }

    auto out = getBusBuffer (buffer, false, 0);
    for (int c = 0; c < out.getNumChannels(); ++c)
        out.copyFrom (c, 0, monoBuffer.data(), n);
    for (int c = out.getNumChannels(); c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, n);

    for (int v = 0; v < kNumVoices; ++v)
        voiceLevel[(size_t) v].store (engine.getVoiceLevel (v));
}

//==============================================================================
int LyricalProcessor::getNumPrograms() { return (int) programs().size(); }

const juce::String LyricalProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPrograms()) ? programs()[(size_t) index].name : "";
}

void LyricalProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms()))
        return;

    currentProgram = index;

    // Reset everything except the tuning, which belongs to the player.
    for (auto* p : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (! ranged->getParameterID().startsWith ("tune"))
                ranged->setValueNotifyingHost (ranged->getDefaultValue());

    for (const auto& [id, value] : programs()[(size_t) index].values)
        if (auto* p = state.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (value));
}

void LyricalProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto copy = state.copyState();
    copy.setProperty ("program", currentProgram, nullptr);
    if (auto xml = copy.createXml())
        copyXmlToBinary (*xml, destData);
}

void LyricalProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentProgram = tree.getProperty ("program", 0);
            state.replaceState (tree);
        }
}

juce::AudioProcessorEditor* LyricalProcessor::createEditor()
{
    return new LyricalEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LyricalProcessor();
}
