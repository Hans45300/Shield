#pragma once

#include "UI/theme/ShieldThemeColors.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace shield::ui {

class MidiKeyboard : public juce::MidiKeyboardComponent {
public:
    using juce::MidiKeyboardComponent::MidiKeyboardComponent;

    void drawWhiteNote(int midiNoteNumber, juce::Graphics& g, juce::Rectangle<float> area,
                       bool isDown, bool isOver, juce::Colour lineColour, juce::Colour textColour) override {
        if (!isDown && !isOver) {
            juce::MidiKeyboardComponent::drawWhiteNote(midiNoteNumber, g, area, false, false, lineColour, textColour);
            return;
        }

        fillKeyHighlight(g, area, isDown ? 1.0f : 0.35f);
        // Keep JUCE's labels and separators without its solid pressed/hover overlay.
        juce::MidiKeyboardComponent::drawWhiteNote(midiNoteNumber, g, area, false, false, lineColour, textColour);
    }

    void drawBlackNote(int midiNoteNumber, juce::Graphics& g, juce::Rectangle<float> area,
                       bool isDown, bool isOver, juce::Colour noteFillColour) override {
        if (!isDown) {
            juce::MidiKeyboardComponent::drawBlackNote(midiNoteNumber, g, area, false, false, noteFillColour);
            if (isOver) fillKeyHighlight(g, area, 0.35f);
            return;
        }

        fillKeyHighlight(g, area, 1.0f);
        g.setColour(noteFillColour);
        g.drawRect(area);
    }

private:
    void fillKeyHighlight(juce::Graphics& g, juce::Rectangle<float> area, float alpha) const {
        const auto& c = theme::current();
        const bool horizontal = getOrientation() == juce::MidiKeyboardComponent::horizontalKeyboard;
        const bool facingLeft = getOrientation() == juce::MidiKeyboardComponent::verticalKeyboardFacingLeft;
        const auto start = facingLeft ? area.getTopRight() : area.getTopLeft();
        const auto end = horizontal ? area.getBottomLeft()
                                   : (facingLeft ? area.getTopLeft() : area.getTopRight());
        const auto gradient = theme::makeGradient(c.accentCyanDeep.withMultipliedAlpha(alpha), start,
                                                  c.accentCyan.withMultipliedAlpha(alpha), end);
        g.setGradientFill(gradient);
        g.fillRect(area);
    }
};

} // namespace shield::ui
