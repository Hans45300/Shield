// Fichier : src/UI/theme/ShieldLookAndFeel.h (remplacement complet, 88 lignes)
#pragma once

#include "UI/theme/ShieldThemeColors.h"
#include "UI/theme/ShieldIconFactory.h"
#include "UI/theme/ShieldSliderLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class ShieldLookAndFeel : public ShieldSliderLookAndFeel {
public:
    ShieldLookAndFeel() {
        applyThemeColours();
    }

    void applyThemeColours() {
        const auto& c = theme::current();
        setColour(juce::ResizableWindow::backgroundColourId, c.windowBg);
        setColour(juce::Label::textColourId, c.textSecondary);
        setColour(juce::ComboBox::backgroundColourId, c.controlBg);
        setColour(juce::ComboBox::textColourId, c.textPrimary);
        setColour(juce::ComboBox::outlineColourId, c.borderMid);
        setColour(juce::TextButton::buttonColourId, c.controlBg);
        setColour(juce::TextButton::textColourOffId, c.textSecondary);
        setColour(juce::TextButton::textColourOnId, c.textPrimary);
        setColour(juce::ToggleButton::textColourId, c.textSecondary);
        setColour(juce::ToggleButton::tickColourId, c.accentCyan);
        setColour(juce::ToggleButton::tickDisabledColourId, c.borderMid);
        setColour(juce::TextEditor::backgroundColourId, c.subPanelBg);
        setColour(juce::TextEditor::textColourId, c.textPrimary);
        setColour(juce::TextEditor::highlightColourId, c.accentCyan.withAlpha(0.30f));
        setColour(juce::TextEditor::highlightedTextColourId, c.textPrimary);
        setColour(juce::TextEditor::outlineColourId, c.borderMid);
        setColour(juce::TextEditor::focusedOutlineColourId, c.accentCyan);
        setColour(juce::ListBox::backgroundColourId, c.subPanelBg);
        setColour(juce::ListBox::outlineColourId, c.borderSubtle);
        setColour(juce::ListBox::textColourId, c.textPrimary);
        setColour(juce::ScrollBar::thumbColourId, c.borderMid);
        setColour(juce::ScrollBar::trackColourId, c.subPanelBg);
        setColour(juce::PopupMenu::backgroundColourId, c.panelBg);
        setColour(juce::PopupMenu::textColourId, c.textSecondary);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, c.controlHover);
        setColour(juce::PopupMenu::highlightedTextColourId, c.accentCyan);
        setColour(juce::AlertWindow::backgroundColourId, c.panelBg);
        setColour(juce::AlertWindow::textColourId, c.textPrimary);
        setColour(juce::AlertWindow::outlineColourId, c.borderMid);
    }

    static juce::Path createIconPath(KnobIconType type) {
        return ShieldIconFactory::createIconPath(type);
    }

    static void drawIconPath(juce::Graphics& g,
                             const juce::Path& path,
                             juce::Rectangle<float> bounds,
                             bool preserveAspect = true,
                             float strokeThickness = 1.0f) {
        ShieldIconFactory::drawIconPath(g, path, bounds, preserveAspect, strokeThickness);
    }

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour&,
                              bool isHighlighted,
                              bool isDown) override {
        const auto& c = theme::current();
        const auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(isDown ? c.controlHover : (isHighlighted ? c.subPanelBg : c.controlBg));
        g.fillRect(bounds);
        g.setColour(isHighlighted || isDown ? c.borderMid : c.borderSubtle);
        g.drawRect(bounds, 1.0f);
    }

    void drawComboBox(juce::Graphics& g,
                      int width, int height,
                      bool isButtonDown,
                      int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox& box) override {
        const auto& c = theme::current();
        const auto bounds = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(0.5f);
        const bool isModulated = static_cast<bool>(box.getProperties().getWithDefault("isModulated", false));

        g.setColour(isButtonDown ? c.controlHover : c.controlBg);
        g.fillRect(bounds);

        g.setColour(isModulated ? c.modAmber : c.borderMid);
        g.drawRect(bounds, isModulated ? 1.5f : 1.0f);

        const float arrowX = static_cast<float>(buttonX) + static_cast<float>(buttonW) * 0.5f;
        const float arrowY = static_cast<float>(buttonY) + static_cast<float>(buttonH) * 0.5f;
        juce::Path arrow;
        arrow.addTriangle(arrowX - 3.5f, arrowY - 2.0f,
                          arrowX + 3.5f, arrowY - 2.0f,
                          arrowX,        arrowY + 2.5f);
        g.setColour(isModulated ? c.modAmber : c.textMuted);
        g.fillPath(arrow);
    }
};

} // namespace shield::ui
