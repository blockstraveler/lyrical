#pragma once

#include "PluginProcessor.h"
#include "Widgets.h"

#include <array>
#include <memory>
#include <vector>

// The whole instrument face, laid out at a fixed base size and scaled by the editor.
class LyricalPanel : public juce::Component, private juce::Timer
{
public:
    static constexpr int baseWidth = 1180, baseHeight = 790;

    explicit LyricalPanel (LyricalProcessor&);
    ~LyricalPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // Computer-keyboard sensors: a s d f j k l ;
    bool keyStateChanged (bool isKeyDown) override;

private:
    void timerCallback() override;
    void pushPressure (int voice);
    void refreshProgramBox();

    using Knob = lyrical::ui::Knob;
    using Lever = lyrical::ui::LeverSwitch;

    LyricalProcessor& processor;
    lyrical::ui::LookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 900 };

    juce::ComboBox programBox, keyMapBox, lowestNoteBox, pressureModeBox;
    juce::Slider sensitivitySlider;
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    std::unique_ptr<ComboAttachment> keyMapAttachment, lowestNoteAttachment, pressureModeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sensitivityAttachment;

    // Hyper LFO
    std::unique_ptr<Knob> lfoA, lfoB;
    std::unique_ptr<Lever> lfoAnd, lfoLink;
    // Mod delay
    std::unique_ptr<Knob> time1, time2, dmod1, dmod2, dfb, dmix;
    std::unique_ptr<Lever> dself, dsquare;
    // Distortion
    std::unique_ptr<Knob> drive, distMix, volume;
    // Groups and global
    std::array<std::unique_ptr<Knob>, lyrical::kNumGroups> hold, pitch;
    std::unique_ptr<Lever> totalFb, vibrato, ring;
    // Pairs and voices
    std::array<std::unique_ptr<Knob>, lyrical::kNumPairs> mod, sharp, pan;
    std::array<std::unique_ptr<Lever>, lyrical::kNumPairs> source, fast;
    std::array<std::unique_ptr<Knob>, lyrical::kNumVoices> tune;
    std::array<std::unique_ptr<lyrical::ui::TouchPad>, lyrical::kNumVoices> pads;

    std::array<float, lyrical::kNumVoices> padPressure {}, keyPressure {};

    // Section rectangles (base coordinates) for paint().
    struct Section { juce::Rectangle<int> area; juce::String title; };
    std::vector<Section> sections;
};

class LyricalEditor : public juce::AudioProcessorEditor
{
public:
    explicit LyricalEditor (LyricalProcessor&);
    ~LyricalEditor() override;
    void resized() override;
    void parentHierarchyChanged() override;

private:
    // In the standalone app, the window frame and Options button follow the theme too.
    lyrical::ui::LookAndFeel chromeLnf;
    juce::Component::SafePointer<juce::Component> themedWindow;
    LyricalPanel panel;
};
