#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Parameters.h"
#include "lyrical/Engine.h"
#include "lyrical/TouchRouter.h"

#include <array>
#include <atomic>
#include <vector>

class LyricalProcessor : public juce::AudioProcessor
{
public:
    LyricalProcessor();
    ~LyricalProcessor() override = default;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    bool supportsMPE() const override { return true; }
    double getTailLengthSeconds() const override { return 5.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    // Sensor pressure from the on-screen pads / computer keyboard (message thread).
    void setGuiPressure (int voice, float pressure) { guiPressure[(size_t) voice].store (pressure); }
    float getVoiceLevel (int voice) const { return voiceLevel[(size_t) voice].load(); }
    // Pressure arriving from MIDI / MPE on each sensor, for display.
    float getMidiPressure (int voice) const { return midiPressureView[(size_t) voice].load(); }

    juce::AudioProcessorValueTreeState state;

private:
    void handleMidi (const juce::MidiMessage& m);

    lyrical::ParamReader reader;
    lyrical::Engine engine;
    lyrical::Params params;

    std::array<std::atomic<float>, lyrical::kNumVoices> guiPressure {};
    std::array<std::atomic<float>, lyrical::kNumVoices> voiceLevel {};
    std::array<std::atomic<float>, lyrical::kNumVoices> midiPressureView {};
    lyrical::TouchRouter touches;

    void allocateBuffers (size_t size);

    std::vector<float> extBuffer, leftBuffer, rightBuffer;
    std::array<std::vector<float>, lyrical::kNumPairs> pairBuffer;
    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LyricalProcessor)
};
