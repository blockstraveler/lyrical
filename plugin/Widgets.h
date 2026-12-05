#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace lyrical::ui
{
namespace colours
{
    // Black and white. Greys only come from white at reduced opacity.
    const juce::Colour black     { 0xff000000 };
    const juce::Colour white     { 0xffffffff };
    const juce::Colour panel     = black;
    const juce::Colour section   = black;
    const juce::Colour outline   = white.withAlpha (0.55f);
    const juce::Colour brass     = white;               // accents
    const juce::Colour cream     = white;               // pointers, highlights
    const juce::Colour text      = white;
    const juce::Colour dimText   = white.withAlpha (0.5f);
    const juce::Colour knobBody  = black;
    const juce::Colour glow      = white;
}

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;

    // Standalone window title-bar buttons, drawn in white instead of JUCE's red/yellow.
    juce::Button* createDocumentWindowButton (int buttonType) override;
};

// Rotary knob bound to a parameter, with a caption and an optional readout.
class Knob : public juce::Component
{
public:
    enum class Style { small, medium, tune };

    Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
          const juce::String& caption, Style style = Style::medium);

    // Supplies the readout text under the caption (polled by refreshReadout()).
    std::function<juce::String()> readout;
    void refreshReadout();

    void resized() override;
    void paint (juce::Graphics&) override;

    juce::Slider slider;

private:
    juce::String caption, readoutText;
    Style style;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// Toggle-switch lever with two or three positions. `values` lists the
// parameter value for each position, top to bottom.
class LeverSwitch : public juce::Component, public juce::SettableTooltipClient
{
public:
    LeverSwitch (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                 std::vector<float> values, std::vector<juce::String> labels,
                 const juce::String& caption = {});

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    int positionFor (float value) const;
    void setFromY (float y);
    juce::Rectangle<float> leverArea() const;

    std::vector<float> values;
    std::vector<juce::String> labels;
    juce::String caption;
    float current = 0.0f;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};

// Touch sensor. Uses real pen/touch pressure when the platform reports it,
// otherwise the vertical position of the finger (top = light, bottom = firm).
class TouchPad : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit TouchPad (int voiceIndex);

    std::function<void (int voice, float pressure)> onPressure;
    void setLevel (float newLevel);
    void setMidiPressure (float pressure); // shows pressure arriving from MIDI / MPE
    void setKeyHint (const juce::String& hint) { keyHint = hint; }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    float pressureFrom (const juce::MouseEvent&) const;

    int voice;
    float level = 0.0f, touchPressure = 0.0f, midiPressure = 0.0f;
    juce::String keyHint;
};

// Rounded, captioned box drawn behind a group of controls.
void drawSection (juce::Graphics&, juce::Rectangle<float> area, const juce::String& title);

} // namespace lyrical::ui
