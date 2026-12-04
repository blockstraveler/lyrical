#include "Widgets.h"

namespace lyrical::ui
{
//==============================================================================
LookAndFeel::LookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, colours::section);
    setColour (juce::ComboBox::outlineColourId, colours::outline);
    setColour (juce::ComboBox::textColourId, colours::text);
    setColour (juce::ComboBox::arrowColourId, colours::brass);
    setColour (juce::PopupMenu::backgroundColourId, colours::section);
    setColour (juce::PopupMenu::textColourId, colours::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colours::brass.withAlpha (0.3f));
    setColour (juce::TooltipWindow::backgroundColourId, colours::section);
    setColour (juce::TooltipWindow::textColourId, colours::text);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                    float startAngle, float endAngle, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);
    const bool isTune = s.getProperties().getWithDefault ("tune", false);

    // Scale ticks
    const int ticks = isTune ? 41 : 11;
    for (int i = 0; i < ticks; ++i)
    {
        const float a = startAngle + (float) i / (float) (ticks - 1) * (endAngle - startAngle);
        const bool major = isTune ? (i % 5 == 0) : true;
        const float r1 = radius * (major ? 0.86f : 0.9f), r2 = radius;
        g.setColour (colours::dimText.withAlpha (major ? 0.9f : 0.5f));
        g.drawLine (centre.x + r1 * std::sin (a), centre.y - r1 * std::cos (a),
                    centre.x + r2 * std::sin (a), centre.y - r2 * std::cos (a), major ? 1.2f : 0.8f);
    }

    // Value arc
    const float arcR = radius * 0.8f;
    // Bipolar controls (PAN) draw their arc from the centre.
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float arcFrom = bipolar ? 0.5f * (startAngle + endAngle) : startAngle;
    juce::Path arc;
    arc.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, arcFrom, angle, true);
    g.setColour (colours::brass.withAlpha (0.85f));
    g.strokePath (arc, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Body: skirted knob for TUNE, plain cap otherwise
    const float bodyR = radius * (isTune ? 0.7f : 0.66f);
    if (isTune)
    {
        g.setColour (juce::Colour (0xff8f9296));
        g.fillEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre));
        g.setColour (juce::Colour (0xff5d6064));
        g.drawEllipse (juce::Rectangle<float> (bodyR * 2.0f, bodyR * 2.0f).withCentre (centre), 1.0f);
    }
    const float capR = isTune ? bodyR * 0.72f : bodyR;
    juce::ColourGradient grad (colours::knobBody.brighter (0.25f), centre.x, centre.y - capR,
                               colours::knobBody, centre.x, centre.y + capR, false);
    g.setGradientFill (grad);
    g.fillEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre));
    g.setColour (juce::Colours::black);
    g.drawEllipse (juce::Rectangle<float> (capR * 2.0f, capR * 2.0f).withCentre (centre), 1.0f);

    // Pointer
    const float p1 = capR * 0.25f, p2 = (isTune ? bodyR : capR) * 0.92f;
    g.setColour (colours::cream);
    g.drawLine (centre.x + p1 * std::sin (angle), centre.y - p1 * std::cos (angle),
                centre.x + p2 * std::sin (angle), centre.y - p2 * std::cos (angle), isTune ? 2.5f : 2.0f);
}

//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
            const juce::String& captionText, Style s)
    : caption (captionText), style (s)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::degreesToRadians (-140.0f), juce::degreesToRadians (140.0f), true);
    slider.setWantsKeyboardFocus (false);
    slider.setPopupDisplayEnabled (style != Style::tune, true, nullptr);
    // TUNE is a slow, precise intonation tool: long throw, like a ten-turn dial.
    slider.setMouseDragSensitivity (style == Style::tune ? 2400 : 280);
    slider.getProperties().set ("tune", style == Style::tune);
    addAndMakeVisible (slider);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);

    if (auto* p = state.getParameter (paramId))
    {
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        slider.setTooltip (p->getName (64) + (style == Style::tune
                               ? "\nDrag slowly to tune. Ctrl/Cmd-drag for velocity mode. Double-click resets."
                               : "\nDouble-click resets."));
    }
}

void Knob::refreshReadout()
{
    if (! readout)
        return;
    auto text = readout();
    if (text != readoutText)
    {
        readoutText = text;
        repaint();
    }
}

void Knob::resized()
{
    const int textH = style == Style::tune ? 30 : 14;
    slider.setBounds (getLocalBounds().withTrimmedBottom (textH));
}

void Knob::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    const float captionH = 14.0f;

    if (style == Style::tune)
    {
        auto bottom = area.removeFromBottom (30.0f);
        g.setColour (colours::text);
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        g.drawText (caption, bottom.removeFromTop (captionH), juce::Justification::centred);
        g.setColour (colours::brass);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (readoutText, bottom, juce::Justification::centred);
    }
    else
    {
        g.setColour (colours::text);
        g.setFont (juce::FontOptions (style == Style::small ? 10.5f : 11.5f, juce::Font::bold));
        g.drawText (caption, area.removeFromBottom (captionH), juce::Justification::centred);
    }
}

//==============================================================================
LeverSwitch::LeverSwitch (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                          std::vector<float> v, std::vector<juce::String> l, const juce::String& c)
    : values (std::move (v)), labels (std::move (l)), caption (c)
{
    jassert (values.size() == 2 || values.size() == 3);
    auto* param = state.getParameter (paramId);
    jassert (param != nullptr);
    attachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float newValue) {
        current = newValue;
        repaint();
    });
    attachment->sendInitialUpdate();
    setTooltip (param->getName (64));
}

int LeverSwitch::positionFor (float value) const
{
    int best = 0;
    for (int i = 1; i < (int) values.size(); ++i)
        if (std::abs (values[(size_t) i] - value) < std::abs (values[(size_t) best] - value))
            best = i;
    return best;
}

juce::Rectangle<float> LeverSwitch::leverArea() const
{
    auto area = getLocalBounds().toFloat();
    if (caption.isNotEmpty())
        area.removeFromBottom (13.0f);
    return area.withSizeKeepingCentre (juce::jmin (area.getWidth(), 22.0f), area.getHeight());
}

void LeverSwitch::setFromY (float y)
{
    const auto area = leverArea();
    const int n = (int) values.size();
    const int slot = juce::jlimit (0, n - 1, (int) ((y - area.getY()) / area.getHeight() * (float) n));
    if (std::abs (values[(size_t) slot] - current) > 1.0e-3f)
        attachment->setValueAsCompleteGesture (values[(size_t) slot]);
}

void LeverSwitch::mouseDown (const juce::MouseEvent& e)
{
    if (values.size() == 2 && ! e.mods.isPopupMenu())
    {
        // A two-way switch flips on any click.
        const int pos = positionFor (current);
        attachment->setValueAsCompleteGesture (values[(size_t) (1 - pos)]);
        return;
    }
    setFromY ((float) e.y);
}

void LeverSwitch::mouseDrag (const juce::MouseEvent& e)
{
    if (values.size() == 3)
        setFromY ((float) e.y);
}

void LeverSwitch::paint (juce::Graphics& g)
{
    auto full = getLocalBounds().toFloat();
    if (caption.isNotEmpty())
    {
        g.setColour (colours::text);
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText (caption, full.removeFromBottom (13.0f), juce::Justification::centred);
    }

    const auto area = leverArea();
    const int n = (int) values.size();
    const int pos = positionFor (current);

    // Labels for each position, to the right of the lever.
    g.setFont (juce::FontOptions (9.5f));
    const float slotH = area.getHeight() / (float) n;
    for (int i = 0; i < n && i < (int) labels.size(); ++i)
    {
        const auto r = juce::Rectangle<float> (area.getRight() + 1.0f, area.getY() + slotH * (float) i,
                                               full.getRight() - area.getRight() - 1.0f, slotH);
        g.setColour (i == pos ? colours::brass : colours::dimText);
        g.drawText (labels[(size_t) i], r, juce::Justification::centredLeft);
    }

    // Hex nut and lever
    const auto c = area.getCentre();
    const float nutR = juce::jmin (area.getWidth(), area.getHeight()) * 0.3f;
    g.setColour (juce::Colour (0xff9a9da2));
    g.fillEllipse (juce::Rectangle<float> (nutR * 2.0f, nutR * 2.0f).withCentre (c));
    g.setColour (juce::Colour (0xff3a3c40));
    g.fillEllipse (juce::Rectangle<float> (nutR, nutR).withCentre (c));

    const float targetY = n == 2 ? (pos == 0 ? area.getY() + 4.0f : area.getBottom() - 4.0f)
                                 : area.getY() + slotH * ((float) pos + 0.5f);
    const juce::Point<float> tip (c.x, juce::jlimit (area.getY() + 4.0f, area.getBottom() - 4.0f, targetY));
    g.setColour (juce::Colour (0xffd9dbde));
    g.drawLine ({ c, tip }, 4.0f);
    g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (tip));
}

//==============================================================================
TouchPad::TouchPad (int voiceIndex) : voice (voiceIndex)
{
    setTooltip ("Sensor " + juce::String (voiceIndex + 1)
                + ": press and drag down for more pressure (touch screens and pens use real pressure).");
}

void TouchPad::setLevel (float newLevel)
{
    if (std::abs (newLevel - level) > 0.004f)
    {
        level = newLevel;
        repaint();
    }
}

void TouchPad::setMidiPressure (float pressure)
{
    if (std::abs (pressure - midiPressure) > 0.004f)
    {
        midiPressure = pressure;
        repaint();
    }
}

float TouchPad::pressureFrom (const juce::MouseEvent& e) const
{
    if (e.isPressureValid() && e.pressure > 0.0f)
        return e.pressure;
    const float y = (float) e.y / (float) juce::jmax (1, getHeight());
    return juce::jlimit (0.05f, 1.0f, juce::jmap (y, 0.0f, 1.0f, 0.15f, 1.0f));
}

void TouchPad::mouseDown (const juce::MouseEvent& e)
{
    touchPressure = pressureFrom (e);
    if (onPressure) onPressure (voice, touchPressure);
    repaint();
}

void TouchPad::mouseDrag (const juce::MouseEvent& e)
{
    touchPressure = pressureFrom (e);
    if (onPressure) onPressure (voice, touchPressure);
    repaint();
}

void TouchPad::mouseUp (const juce::MouseEvent&)
{
    touchPressure = 0.0f;
    if (onPressure) onPressure (voice, 0.0f);
    repaint();
}

void TouchPad::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat().reduced (2.0f);

    // Glow behind the plate follows the voice's actual amplitude.
    if (level > 0.01f)
    {
        g.setColour (colours::glow.withAlpha (juce::jlimit (0.0f, 0.55f, level * 0.6f)));
        g.fillRoundedRectangle (area, 10.0f);
    }

    auto plate = area.reduced (5.0f);
    g.setColour (juce::Colour (0xff0d0e10));
    g.fillRoundedRectangle (plate, 8.0f);

    // Two metal contacts, like the sensor's upper and lower plates.
    const float contactR = juce::jmin (plate.getWidth() * 0.26f, plate.getHeight() * 0.14f);
    for (int i = 0; i < 2; ++i)
    {
        const auto c = juce::Point<float> (plate.getCentreX(), plate.getY() + plate.getHeight() * (i == 0 ? 0.33f : 0.66f));
        juce::ColourGradient metal (juce::Colour (0xffd5d7da), c.x - contactR, c.y - contactR,
                                    juce::Colour (0xff6c6f74), c.x + contactR, c.y + contactR, false);
        g.setGradientFill (metal);
        g.fillEllipse (juce::Rectangle<float> (contactR * 2.0f, contactR * 2.0f).withCentre (c));
    }

    const float shown = juce::jmax (touchPressure, midiPressure);
    if (shown > 0.0f)
    {
        g.setColour (colours::cream.withAlpha (0.25f + 0.5f * shown));
        g.drawRoundedRectangle (plate, 8.0f, 1.0f + 3.0f * shown);
    }

    // Pressure meter along the right edge.
    if (midiPressure > 0.0f)
    {
        auto meter = plate.withTrimmedLeft (plate.getWidth() - 5.0f).reduced (0.0f, 8.0f);
        g.setColour (colours::glow);
        g.fillRoundedRectangle (meter.withTrimmedTop (meter.getHeight() * (1.0f - midiPressure)), 2.0f);
    }

    g.setColour (colours::cream);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText (juce::String (voice + 1), plate.removeFromBottom (18.0f), juce::Justification::centred);
    if (keyHint.isNotEmpty())
    {
        g.setColour (colours::dimText);
        g.setFont (juce::FontOptions (9.5f));
        g.drawText (keyHint, plate.removeFromTop (14.0f), juce::Justification::centred);
    }
}

//==============================================================================
void drawSection (juce::Graphics& g, juce::Rectangle<float> area, const juce::String& title)
{
    g.setColour (colours::section);
    g.fillRoundedRectangle (area, 8.0f);
    g.setColour (colours::outline);
    g.drawRoundedRectangle (area, 8.0f, 1.0f);

    if (title.isNotEmpty())
    {
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), title) + 14.0f;
        auto tag = juce::Rectangle<float> (area.getX() + 10.0f, area.getY() - 7.0f, w, 14.0f);
        g.setColour (colours::brass);
        g.fillRoundedRectangle (tag, 3.0f);
        g.setColour (colours::panel);
        g.drawText (title, tag, juce::Justification::centred);
    }
}

} // namespace lyrical::ui
