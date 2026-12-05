#include "PluginEditor.h"

using namespace lyrical;
using Style = ui::Knob::Style;

namespace
{
constexpr char kKeys[kNumVoices] { 'a', 's', 'd', 'f', 'j', 'k', 'l', ';' };
constexpr float kKeyPressure = 0.85f;

juce::String noteName (float hz)
{
    if (hz <= 0.0f)
        return {};
    const float midi = 69.0f + 12.0f * std::log2 (hz / 440.0f);
    const int nearest = juce::roundToInt (midi);
    const int cents = juce::roundToInt ((midi - (float) nearest) * 100.0f);
    const auto hzText = hz < 1000.0f ? juce::String (hz, 1) : juce::String (hz, 0);
    return hzText + " Hz  " + juce::MidiMessage::getMidiNoteName (nearest, true, true, 4)
         + (cents >= 0 ? " +" : " ") + juce::String (cents);
}
} // namespace

//==============================================================================
LyricalPanel::LyricalPanel (LyricalProcessor& p) : processor (p)
{
    setLookAndFeel (&lnf);
    setWantsKeyboardFocus (true);

    auto& s = processor.state;
    auto knob = [this, &s] (const juce::String& id, const juce::String& caption, Style style = Style::medium) {
        auto k = std::make_unique<Knob> (s, id, caption, style);
        addAndMakeVisible (*k);
        return k;
    };
    auto lever2 = [this, &s] (const juce::String& id, const juce::String& top, const juce::String& bottom,
                              bool topIsOn, const juce::String& caption = {}) {
        auto l = std::make_unique<Lever> (s, id, std::vector<float> { topIsOn ? 1.0f : 0.0f, topIsOn ? 0.0f : 1.0f },
                                          std::vector<juce::String> { top, bottom }, caption);
        addAndMakeVisible (*l);
        return l;
    };

    // Hyper LFO: AND is up, OR down; LINK up = on.
    lfoA = knob (ids::lfoA, "FREQ A");
    lfoB = knob (ids::lfoB, "FREQ B");
    lfoAnd = lever2 (ids::lfoAnd, "AND", "OR", true);
    lfoLink = lever2 (ids::lfoLink, "LINK", "", true);

    // Mod delay: SELF up / LFO down; square up / triangle down.
    time1 = knob (ids::delayTime (0), "TIME 1");
    time2 = knob (ids::delayTime (1), "TIME 2");
    dmod1 = knob (ids::delayMod (0), "MOD 1", Style::small);
    dmod2 = knob (ids::delayMod (1), "MOD 2", Style::small);
    dfb = knob (ids::delayFb, "FB");
    dmix = knob (ids::delayMix, "MIX");
    dself = lever2 (ids::delaySelf, "SELF", "LFO", true);
    dsquare = lever2 (ids::delaySquare, "SQR", "TRI", true);

    drive = knob (ids::drive, "DRIVE");
    distMix = knob (ids::distMix, "MIX");
    volume = knob (ids::volume, "VOLUME");

    for (int g = 0; g < kNumGroups; ++g)
    {
        hold[(size_t) g] = knob (ids::hold (g), "HOLD");
        pitch[(size_t) g] = knob (ids::pitch (g), "PITCH");
    }
    totalFb = lever2 (ids::totalFb, "ON", "OFF", true, "TOTAL FB");
    vibrato = lever2 (ids::vibrato, "ON", "OFF", true, "VIBRATO");
    ring = lever2 (ids::ring, "34>56 78>12", "LOOPS", true, "FM STRUCTURE");

    for (int pr = 0; pr < kNumPairs; ++pr)
    {
        mod[(size_t) pr] = knob (ids::mod (pr), "MOD", Style::small);
        sharp[(size_t) pr] = knob (ids::sharp (pr), "SHARP", Style::small);
        pan[(size_t) pr] = knob (ids::pan (pr), "PAN", Style::small);

        // Source switch: up = FM from the neighbour pair, centre = off, down = LFO.
        const int partner[kNumPairs] { 1, 0, 3, 2 };
        source[(size_t) pr] = std::make_unique<Lever> (
            s, ids::source (pr), std::vector<float> { 1.0f, 0.0f, 2.0f },
            std::vector<juce::String> { juce::String ("FM ") + ids::kPairNames[partner[pr]], "OFF", "LFO" }, "SOURCE");
        addAndMakeVisible (*source[(size_t) pr]);

        // FAST: down = on, as on the hardware.
        fast[(size_t) pr] = lever2 (ids::fast (pr), "", "ON", false, "FAST");
    }

    for (int v = 0; v < kNumVoices; ++v)
    {
        tune[(size_t) v] = knob (ids::tune (v), "TUNE " + juce::String (v + 1), Style::tune);
        tune[(size_t) v]->readout = [this, v] {
            auto& st = processor.state;
            const float t = st.getRawParameterValue (ids::tune (v))->load();
            const float pt = st.getRawParameterValue (ids::pitch (v / 4))->load();
            return noteName (Engine::tuneToHz (v, t) * Engine::pitchToRatio (pt));
        };

        auto pad = std::make_unique<ui::TouchPad> (v);
        pad->setKeyHint (juce::String::charToString ((juce::juce_wchar) kKeys[v]).toUpperCase());
        pad->onPressure = [this] (int voice, float pressure) {
            padPressure[(size_t) voice] = pressure;
            pushPressure (voice);
        };
        addAndMakeVisible (*pad);
        pads[(size_t) v] = std::move (pad);
    }

    for (int i = 0; i < processor.getNumPrograms(); ++i)
        programBox.addItem (processor.getProgramName (i), i + 1);
    programBox.setTooltip ("Programs (tuning is kept when switching)");
    programBox.onChange = [this] {
        const int index = programBox.getSelectedItemIndex();
        if (index >= 0 && index != processor.getCurrentProgram())
            processor.setCurrentProgram (index);
    };
    programBox.setWantsKeyboardFocus (false);
    addAndMakeVisible (programBox);
    refreshProgramBox();

    // Playing settings. ComboBox items must exist before the attachments.
    auto setupCombo = [this, &s] (juce::ComboBox& box, const juce::String& id, std::unique_ptr<ComboAttachment>& att,
                                  const juce::String& tip) {
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id)))
            box.addItemList (choice->choices, 1);
        box.setTooltip (tip);
        box.setWantsKeyboardFocus (false);
        addAndMakeVisible (box);
        att = std::make_unique<ComboAttachment> (s, id, box);
    };
    setupCombo (keyMapBox, ids::keyMap, keyMapAttachment,
                "Which keys play the eight sensors: eight white keys, or eight consecutive notes "
                "(chromatic suits MPE grids such as LinnStrument).");
    setupCombo (lowestNoteBox, ids::lowestNote, lowestNoteAttachment, "The note that plays sensor 1.");
    setupCombo (pressureModeBox, ids::pressureMode, pressureModeAttachment,
                "MPE pressure: each note's continuous pressure is the finger on its sensor (velocity only until "
                "pressure arrives).\nVelocity + aftertouch: for ordinary keyboards, the note holds its velocity "
                "level and aftertouch pushes above it.\nVelocity only: ignore pressure.");

    sensitivitySlider.setSliderStyle (juce::Slider::LinearHorizontal);
    sensitivitySlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    sensitivitySlider.setColour (juce::Slider::trackColourId, ui::colours::brass);
    sensitivitySlider.setColour (juce::Slider::backgroundColourId, ui::colours::white.withAlpha (0.25f));
    sensitivitySlider.setColour (juce::Slider::thumbColourId, ui::colours::cream);
    sensitivitySlider.setWantsKeyboardFocus (false);
    sensitivitySlider.setTooltip ("Pressure sensitivity: left needs a firm touch, middle is linear, "
                                  "right responds to the lightest touch.");
    addAndMakeVisible (sensitivitySlider);
    sensitivityAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        s, ids::sensitivity, sensitivitySlider);
    sensitivitySlider.setDoubleClickReturnValue (true, 0.5);

    setSize (baseWidth, baseHeight);
    startTimerHz (30);
}

LyricalPanel::~LyricalPanel()
{
    for (int v = 0; v < kNumVoices; ++v)
        processor.setGuiPressure (v, 0.0f);
    setLookAndFeel (nullptr);
}

void LyricalPanel::refreshProgramBox()
{
    programBox.setSelectedItemIndex (processor.getCurrentProgram(), juce::dontSendNotification);
}

void LyricalPanel::pushPressure (int voice)
{
    processor.setGuiPressure (voice, juce::jmax (padPressure[(size_t) voice], keyPressure[(size_t) voice]));
}

bool LyricalPanel::keyStateChanged (bool)
{
    bool handled = false;
    for (int v = 0; v < kNumVoices; ++v)
    {
        const bool down = juce::KeyPress::isKeyCurrentlyDown (kKeys[v]);
        const bool wasDown = keyPressure[(size_t) v] > 0.0f;
        if (down != wasDown)
        {
            keyPressure[(size_t) v] = down ? kKeyPressure : 0.0f;
            pushPressure (v);
        }
        handled = handled || down;
    }
    return handled;
}

void LyricalPanel::timerCallback()
{
    for (int v = 0; v < kNumVoices; ++v)
    {
        pads[(size_t) v]->setLevel (processor.getVoiceLevel (v));
        pads[(size_t) v]->setMidiPressure (processor.getMidiPressure (v));
        tune[(size_t) v]->refreshReadout();
    }
    if (programBox.getSelectedItemIndex() != processor.getCurrentProgram())
        refreshProgramBox();
}

//==============================================================================
void LyricalPanel::resized()
{
    using R = juce::Rectangle<int>;
    sections.clear();
    auto section = [this] (R r, const juce::String& title) { sections.push_back ({ r, title }); return r; };

    programBox.setBounds (baseWidth - 16 - 200, 16, 200, 26);
    keyMapBox.setBounds (190, 16, 130, 26);
    lowestNoteBox.setBounds (328, 16, 70, 26);
    pressureModeBox.setBounds (412, 16, 200, 26);
    sensitivitySlider.setBounds (626, 16, 150, 26);

    //--- Row 1: Hyper LFO | Mod Delay | Distortion ------------------------------
    const int r1y = 62, r1h = 178;
    {
        auto a = section ({ 16, r1y, 250, r1h }, "HYPER LFO").reduced (14, 16);
        auto top = a.removeFromTop (56);
        lfoAnd->setBounds (top.removeFromLeft (110).withSizeKeepingCentre (70, 52));
        lfoLink->setBounds (top.withSizeKeepingCentre (70, 52));
        lfoA->setBounds (a.removeFromLeft (a.getWidth() / 2).withSizeKeepingCentre (86, 92));
        lfoB->setBounds (a.withSizeKeepingCentre (86, 92));
    }
    {
        auto a = section ({ 280, r1y, 540, r1h }, "MOD DELAY").reduced (14, 16);
        const int col = a.getWidth() / 4;
        auto top = a.removeFromTop (62);
        dmod1->setBounds (top.removeFromLeft (col).withSizeKeepingCentre (64, 62));
        dmod2->setBounds (top.removeFromLeft (col).withSizeKeepingCentre (64, 62));
        dself->setBounds (top.removeFromLeft (col).withSizeKeepingCentre (72, 52));
        dsquare->setBounds (top.withSizeKeepingCentre (72, 52));
        time1->setBounds (a.removeFromLeft (col).withSizeKeepingCentre (86, 92));
        time2->setBounds (a.removeFromLeft (col).withSizeKeepingCentre (86, 92));
        dfb->setBounds (a.removeFromLeft (col).withSizeKeepingCentre (86, 92));
        dmix->setBounds (a.withSizeKeepingCentre (86, 92));
    }
    {
        auto a = section ({ 834, r1y, 330, r1h }, "DISTORTION").reduced (14, 16);
        const int col = a.getWidth() / 3;
        a.removeFromTop (40);
        drive->setBounds (a.removeFromLeft (col).withSizeKeepingCentre (86, 92));
        distMix->setBounds (a.removeFromLeft (col).withSizeKeepingCentre (86, 92));
        volume->setBounds (a.withSizeKeepingCentre (86, 92));
    }

    //--- Row 2: group 1234 | global | group 5678 --------------------------------
    const int r2y = 258, r2h = 112;
    for (int g = 0; g < kNumGroups; ++g)
    {
        const int x = g == 0 ? 16 : 834;
        auto a = section ({ x, r2y, 330, r2h }, g == 0 ? "VOICES 1-4" : "VOICES 5-8").reduced (14, 12);
        hold[(size_t) g]->setBounds (a.removeFromLeft (a.getWidth() / 2).withSizeKeepingCentre (80, 86));
        pitch[(size_t) g]->setBounds (a.withSizeKeepingCentre (80, 86));
    }
    {
        auto a = section ({ 360, r2y, 460, r2h }, "ALL VOICES").reduced (14, 14);
        const int col = a.getWidth() / 3;
        totalFb->setBounds (a.removeFromLeft (col).withSizeKeepingCentre (90, 70));
        vibrato->setBounds (a.removeFromLeft (col).withSizeKeepingCentre (90, 70));
        ring->setBounds (a.withSizeKeepingCentre (130, 70));
    }

    //--- Row 3: four voice pairs ------------------------------------------------
    const int r3y = 388, r3h = baseHeight - r3y - 14;
    const int pairW = (baseWidth - 32 - 3 * 12) / 4;
    for (int pr = 0; pr < kNumPairs; ++pr)
    {
        const juce::String title = "VOICES " + juce::String (pr * 2 + 1) + " + " + juce::String (pr * 2 + 2);
        auto a = section ({ 16 + pr * (pairW + 12), r3y, pairW, r3h }, title).reduced (10, 16);

        auto top = a.removeFromTop (78);
        source[(size_t) pr]->setBounds (top.removeFromLeft (76).withSizeKeepingCentre (76, 74));
        fast[(size_t) pr]->setBounds (top.removeFromRight (58).withSizeKeepingCentre (58, 60));
        mod[(size_t) pr]->setBounds (top.removeFromLeft (top.getWidth() / 2).withSizeKeepingCentre (64, 70));
        sharp[(size_t) pr]->setBounds (top.withSizeKeepingCentre (64, 70));

        a.removeFromTop (4);
        auto tunes = a.removeFromTop (140);
        const int v0 = pr * 2, v1 = pr * 2 + 1;
        tune[(size_t) v0]->setBounds (tunes.removeFromLeft (tunes.getWidth() / 2).withSizeKeepingCentre (124, 138));
        tune[(size_t) v1]->setBounds (tunes.withSizeKeepingCentre (124, 138));

        a.removeFromTop (6);
        const int padW = (a.getWidth() - 64) / 2;
        pads[(size_t) v0]->setBounds (a.removeFromLeft (padW).reduced (4, 0));
        pads[(size_t) v1]->setBounds (a.removeFromRight (padW).reduced (4, 0));
        pan[(size_t) pr]->setBounds (a.withSizeKeepingCentre (64, 70));
    }
}

void LyricalPanel::paint (juce::Graphics& g)
{
    g.fillAll (ui::colours::panel);

    // Header
    g.setColour (ui::colours::cream);
    g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
    g.drawText ("LYRICAL", 18, 12, 160, 32, juce::Justification::centredLeft);
    // Captions above the playing settings
    g.setColour (ui::colours::dimText);
    g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
    g.drawText ("KEYS", 190, 3, 130, 12, juce::Justification::centredLeft);
    g.drawText ("SENSOR 1", 328, 3, 70, 12, juce::Justification::centredLeft);
    g.drawText ("PRESSURE SOURCE", 412, 3, 200, 12, juce::Justification::centredLeft);
    g.drawText ("SENSITIVITY", 626, 3, 150, 12, juce::Justification::centredLeft);
    g.drawText ("PROGRAM", baseWidth - 16 - 200, 3, 200, 12, juce::Justification::centredLeft);
    g.setFont (juce::FontOptions (10.5f));
    g.drawText ("computer keys: A S D F J K L ;", 790, 16, 160, 26, juce::Justification::centredLeft);

    for (const auto& s : sections)
        ui::drawSection (g, s.area.toFloat(), s.title);
}

//==============================================================================
LyricalEditor::LyricalEditor (LyricalProcessor& p) : AudioProcessorEditor (&p), panel (p)
{
    addAndMakeVisible (panel);
    setResizable (true, true);
    setResizeLimits (LyricalPanel::baseWidth / 2, LyricalPanel::baseHeight / 2,
                     LyricalPanel::baseWidth * 2, LyricalPanel::baseHeight * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) LyricalPanel::baseWidth / LyricalPanel::baseHeight);
    setSize (LyricalPanel::baseWidth * 9 / 10, LyricalPanel::baseHeight * 9 / 10);
}

LyricalEditor::~LyricalEditor()
{
    if (auto* window = themedWindow.getComponent())
        window->setLookAndFeel (nullptr);
}

void LyricalEditor::parentHierarchyChanged()
{
    if (processor.wrapperType != juce::AudioProcessor::wrapperType_Standalone)
        return;

    // Defer until the standalone window has finished building and sizing itself:
    // restyling it mid-construction disturbs its initial layout.
    juce::Component::SafePointer<LyricalEditor> self (this);
    juce::MessageManager::callAsync ([self] {
        if (self == nullptr)
            return;

        auto* top = self->getTopLevelComponent();
        if (top == self.getComponent() || top == self->themedWindow.getComponent())
            return;

        if (auto* old = self->themedWindow.getComponent())
            old->setLookAndFeel (nullptr);

        const auto bounds = top->getBounds();
        top->setLookAndFeel (&self->chromeLnf);
        if (auto* window = dynamic_cast<juce::ResizableWindow*> (top))
            window->setBackgroundColour (ui::colours::black);
        top->setBounds (bounds);
        self->themedWindow = top;
    });
}

void LyricalEditor::resized()
{
    const float scale = (float) getWidth() / (float) LyricalPanel::baseWidth;
    panel.setBounds (0, 0, LyricalPanel::baseWidth, LyricalPanel::baseHeight);
    panel.setTransform (juce::AffineTransform::scale (scale));
}
