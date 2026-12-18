#pragma once

#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "UI/bindings/ModuleBindings.h"
#include "UI/bindings/UiBindingHelpers.h"
#include "UI/items/HoverTooltipOverlay.h"
#include "UI/items/ModulationDragOverlay.h"
#include "UI/items/SilkscreenIcon.h"
#include "UI/theme/ShieldSliderLookAndFeel.h"
#include "UI/theme/ShieldThemeColors.h"
#include <array>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class NoiseColorSlider : public juce::Slider {
public:
    NoiseColorSlider() {
        setSliderStyle(juce::Slider::LinearHorizontal);
        setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        setRange(-1.0, 1.0, 0.001);
        setDoubleClickReturnValue(true, 0.0);
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto bounds = getLocalBounds().toFloat().reduced(0.5f);
        const auto b = bounds.withTrimmedTop(3.0f);

        juce::ColourGradient grad(
            juce::Colour(0xFF7B4B2A), b.getX(), b.getCentreY(),       // Brown (-1.0)
            juce::Colour(0xFF9D4EDD), b.getRight(), b.getCentreY(),   // Ultraviolet (+1.0)
            false);
        grad.addColour(0.25, juce::Colour(0xFFF48FB1));               // Pink (-0.5)
        grad.addColour(0.50, juce::Colour(0xFFF1F5F9));               // White (0.0)
        grad.addColour(0.75, juce::Colour(0xFF38BDF8));               // Blue (+0.5)

        g.setGradientFill(grad);
        g.fillRect(b);

        const float normVal = static_cast<float>((getValue() + 1.0) * 0.5);
        const float modOff  = static_cast<float>(getProperties().getWithDefault("modOffset", 0.0f));
        const float curX    = b.getX() + juce::jlimit(0.0f, 1.0f, normVal) * b.getWidth();

        if (std::abs(modOff) > 0.002f) {
            const float modX = b.getX() + juce::jlimit(0.0f, 1.0f, normVal + modOff) * b.getWidth();
            g.setColour(c.modAmber);
            g.fillRect(juce::jmin(curX, modX), b.getY(), std::abs(modX - curX), b.getHeight());
        }

        g.setColour(juce::Colour(0xFF0F172A));
        g.fillRect(curX - 2.0f, b.getY(), 4.0f, b.getHeight());
        g.setColour(c.accentCyan);
        g.drawLine(curX, b.getY(), curX, b.getBottom(), 1.5f);

        g.setColour(c.borderSubtle);
        g.drawRect(b, 1.0f);
        ShieldSliderLookAndFeel::drawModulationLimitIndicators(g, *this,
            { bounds.getX(), bounds.getY(), 2.0f, 2.0f },
            { bounds.getRight() - 2.0f, bounds.getY(), 2.0f, 2.0f });
    }
};

class NoisePanel : public juce::Component {
public:
    NoisePanel(params::ParameterStore& store, NoiseBinding binding = NoiseBinding::forNoise())
        : store_(store), binding_(binding) {
        colorSlider_.onValueChange = [this] {
            store_.setBaseValueFromUi(binding_.color, static_cast<float>(colorSlider_.getValue()));
        };
        colorSlider_.onDragStart = [this] {
            store_.beginParameterGesture(binding_.color);
        };
        colorSlider_.onDragEnd = [this] {
            store_.endParameterGesture(binding_.color);
        };
        addAndMakeVisible(colorSlider_);

        helpers::setupKnob(*this, store_, rateSlider_,      rateIcon_,      binding_.rate,      { .isLog = true, .interval = 0.1 });
        helpers::setupKnob(*this, store_, densitySlider_,   densityIcon_,   binding_.density);
        helpers::setupKnob(*this, store_, resonanceSlider_, resonanceIcon_, binding_.resonance);
        helpers::setupKnob(*this, store_, driveSlider_,     driveIcon_,     binding_.drive);
        syncFromStore();
    }

    void syncFromStore() {
        colorSlider_.setValue(store_.getBaseValue(binding_.color), juce::dontSendNotification);
        colorSlider_.repaint();
        helpers::syncSliderFromStore(store_, rateSlider_,      binding_.rate);
        helpers::syncSliderFromStore(store_, densitySlider_,   binding_.density);
        helpers::syncSliderFromStore(store_, resonanceSlider_, binding_.resonance);
        helpers::syncSliderFromStore(store_, driveSlider_,     binding_.drive);
    }

    void updateModArcs(const std::array<Sample, params::kNumParameters>& modValues) {
        helpers::updateSliderModArc(store_, colorSlider_,     binding_.color,     modValues);
        helpers::updateSliderModArc(store_, rateSlider_,      binding_.rate,      modValues);
        helpers::updateSliderModArc(store_, densitySlider_,   binding_.density,   modValues);
        helpers::updateSliderModArc(store_, resonanceSlider_, binding_.resonance, modValues);
        helpers::updateSliderModArc(store_, driveSlider_,     binding_.drive,     modValues);
    }

    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        dragOverlay.registerTarget(colorSlider_,     binding_.color);
        dragOverlay.registerTarget(rateSlider_,      binding_.rate);
        dragOverlay.registerTarget(densitySlider_,   binding_.density);
        dragOverlay.registerTarget(resonanceSlider_, binding_.resonance);
        dragOverlay.registerTarget(driveSlider_,     binding_.drive);
    }

    void registerTooltips(HoverTooltipOverlay& overlay, std::function<juce::String(params::ParamId)> fmt) {
        helpers::registerSliderTooltip(store_, overlay, colorSlider_,     binding_.color,     fmt, "Drag: Spectrum (Brown -> Pink -> White -> Blue -> Violet) | Double-click: White");
        helpers::registerSliderTooltip(store_, overlay, rateSlider_,      binding_.rate,      fmt, "Drag: Sample & Hold / Filter Rate (Hz) | Double-click: Max");
        helpers::registerSliderTooltip(store_, overlay, densitySlider_,   binding_.density,   fmt, "Drag: Grain Density | Double-click: 100%");
        helpers::registerSliderTooltip(store_, overlay, resonanceSlider_, binding_.resonance, fmt, "Drag: Filter Resonance | Double-click: 0%");
        helpers::registerSliderTooltip(store_, overlay, driveSlider_,     binding_.drive,     fmt, "Drag: Filter Drive | Double-click: 1.0x");
    }

    void lookAndFeelChanged() override { repaint(); }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto b = getLocalBounds().toFloat();
        g.setColour(c.panelBg);
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(c.borderSubtle);
        g.drawRoundedRectangle(b, 8.0f, 1.0f);

        const float titleFont = juce::jlimit(10.0f, 18.0f, static_cast<float>(getHeight()) * 0.048f);
        g.setColour(c.accentCyan);
        g.setFont(juce::FontOptions(titleFont, juce::Font::bold));
        g.drawText(binding_.title, 8, 4, 80, juce::jmax(16, getHeight() / 12), juce::Justification::centredLeft);
    }

    void resized() override {
        const int pad = juce::jmax(4, getHeight() / 36);
        auto area = getLocalBounds().reduced(pad);
        area.removeFromTop(juce::jmax(16, getHeight() / 12));

        const int barH = juce::jmax(16, area.getHeight() / 7);
        colorSlider_.setBounds(area.removeFromTop(barH));
        area.removeFromTop(pad);

        auto placeCell = [](juce::Rectangle<int> cell, juce::Slider& s, SilkscreenIcon& icon) {
            icon.setBounds(cell.removeFromTop(juce::jmax(11, cell.getHeight() / 4)));
            const int sz = helpers::knobDiameter(s);
            s.setBounds(cell.withSizeKeepingCentre(sz, sz));
        };

        const int quarterW = area.getWidth() / 4;
        placeCell(area.removeFromLeft(quarterW), rateSlider_,      rateIcon_);
        placeCell(area.removeFromLeft(quarterW), densitySlider_,   densityIcon_);
        placeCell(area.removeFromLeft(quarterW), resonanceSlider_, resonanceIcon_);
        placeCell(area,                          driveSlider_,     driveIcon_);
    }

private:
    params::ParameterStore& store_;
    NoiseBinding binding_;
    NoiseColorSlider colorSlider_;
    juce::Slider rateSlider_, densitySlider_, resonanceSlider_, driveSlider_;
    SilkscreenIcon rateIcon_{ KnobIconType::Cutoff };
    SilkscreenIcon densityIcon_{ KnobIconType::UnisonVoices };
    SilkscreenIcon resonanceIcon_{ KnobIconType::Resonance };
    SilkscreenIcon driveIcon_{ KnobIconType::Drive };
};

} // namespace shield::ui
