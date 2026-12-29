#pragma once

#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

namespace shield::ui {

struct ControlHelpInfo {
    juce::String title{};
    std::function<juce::String()> valueProvider{};
    juce::String actionsHint{};
    double hoverDelaySeconds{ 0.55 };
    std::function<juce::String()> titleProvider{};
};

class HoverTooltipOverlay : public juce::Component {
public:
    HoverTooltipOverlay() {
        setInterceptsMouseClicks(false, false);
        setAlwaysOnTop(true);
    }

    void registerControl(juce::Component& comp, ControlHelpInfo info) {
        entries_.push_back({ &comp, std::move(info) });
    }

    void clearHoverState() {
        if (currentHovered_ != nullptr || alpha_ > 0.0f) {
            currentHovered_ = nullptr;
            alpha_ = 0.0f;
            repaint();
        }
    }

    void parentHierarchyChanged() override {
        syncBoundsWithParent();
    }

    void parentSizeChanged() override {
        syncBoundsWithParent();
    }

    void updateFromMouse() {
        syncBoundsWithParent();
        if (!isShowing() || getWidth() <= 0 || getHeight() <= 0) {
            return;
        }

        const auto localPos = getMouseXYRelative().toFloat();
        const double nowSec = juce::Time::getMillisecondCounterHiRes() * 0.001;

        const Entry* hovered = nullptr;
        for (const auto& entry : entries_) {
            if (entry.comp != nullptr && entry.comp->isShowing()) {
                const auto compBounds = getLocalArea(entry.comp, entry.comp->getLocalBounds().toFloat()).expanded(3.0f);
                if (compBounds.contains(localPos)) {
                    hovered = &entry;
                    break;
                }
            }
        }

        const double delaySec = (currentHovered_ != nullptr) ? currentHovered_->info.hoverDelaySeconds : 0.55;
        constexpr double kFadeInSeconds = 0.14;

        if (hovered != currentHovered_) {
            currentHovered_ = hovered;
            if (hovered != nullptr) {
                hoverStartSec_ = (alpha_ > 0.2f) ? (nowSec - hovered->info.hoverDelaySeconds) : nowSec;
            }
        }

        float targetAlpha = 0.0f;
        if (currentHovered_ != nullptr) {
            const double elapsed = nowSec - hoverStartSec_;
            if (elapsed >= delaySec) {
                targetAlpha = static_cast<float>(juce::jlimit(0.0, 1.0, (elapsed - delaySec) / kFadeInSeconds));
            }
        }

        if (std::abs(targetAlpha - alpha_) > 0.005f || alpha_ > 0.005f) {
            alpha_ = targetAlpha;
            repaint();
        }
    }

    void paint(juce::Graphics& g) override {
        if (currentHovered_ == nullptr || alpha_ <= 0.005f) {
            return;
        }

        const auto& info = currentHovered_->info;
        const juce::String rawValues = info.valueProvider ? info.valueProvider() : juce::String();
        const auto valueLines = juce::StringArray::fromLines(rawValues);
        const auto hintLines  = juce::StringArray::fromLines(info.actionsHint);

        constexpr float lineH = 15.0f;
        const float boxW = 240.0f;
        const float boxH = 14.0f + 18.0f
                         + static_cast<float>(valueLines.size()) * lineH
                         + static_cast<float>(hintLines.size()) * 13.5f;

        const auto compBounds = getLocalArea(currentHovered_->comp, currentHovered_->comp->getLocalBounds().toFloat());
        // Positionnement intelligent : ne jamais recouvrir le contrôle survolé
        float x = compBounds.getX() - boxW - 10.0f;
        float y = compBounds.getY();

        if (x < 12.0f) {
            // Si le contrôle est en haut (ex: ShapeSelectorBar), afficher l'infobulle juste EN DESSOUS
            x = juce::jlimit(12.0f, static_cast<float>(getWidth()) - boxW - 12.0f, compBounds.getX());
            y = (compBounds.getBottom() + boxH + 10.0f < static_cast<float>(getHeight()))
                ? compBounds.getBottom() + 8.0f
                : compBounds.getY() - boxH - 8.0f;
        }
        y = juce::jlimit(12.0f, static_cast<float>(getHeight()) - boxH - 12.0f, y);

        const juce::Rectangle<float> box(x, y, boxW, boxH);

        // Fond HUD translucide + bordure subtile
        g.setColour(juce::Colour(0xb8242424).withMultipliedAlpha(alpha_));
        g.fillRoundedRectangle(box, 6.0f);
        g.setColour(juce::Colour(0x99888888).withMultipliedAlpha(alpha_));
        g.drawRoundedRectangle(box, 6.0f, 1.0f);

        auto textArea = box.reduced(10.0f, 7.0f);

        // Titre
// Dans src/UI/items/HoverTooltipOverlay.h — dans paint(juce::Graphics& g), remplacer le bloc "// Titre" :
        // Titre
        const juce::String resolvedTitle = info.titleProvider ? info.titleProvider() : info.title;
        g.setColour(juce::Colour(0xffffffff).withMultipliedAlpha(alpha_));
        g.setFont(juce::FontOptions(12.5f, juce::Font::bold));
        g.drawText(resolvedTitle, textArea.removeFromTop(18.0f), juce::Justification::centredLeft, true);

        // Valeurs (1 ligne par paramètre)
        g.setColour(juce::Colour(0xffdddddd).withMultipliedAlpha(alpha_));
        g.setFont(juce::FontOptions(11.5f));
        for (const auto& line : valueLines) {
            if (line.isNotEmpty()) {
                g.drawText(line, textArea.removeFromTop(lineH), juce::Justification::centredLeft, true);
            }
        }

        // Actions souris
        g.setColour(juce::Colour(0xffbbbbbb).withMultipliedAlpha(alpha_));
        g.setFont(juce::FontOptions(10.5f));
        for (const auto& hint : hintLines) {
            if (hint.isNotEmpty()) {
                g.drawText(hint, textArea.removeFromTop(13.5f), juce::Justification::centredLeft, true);
            }
        }
    }

private:
    struct Entry {
        juce::Component* comp{ nullptr };
        ControlHelpInfo info{};
    };

    std::vector<Entry> entries_;
    const Entry* currentHovered_{ nullptr };

    void syncBoundsWithParent() {
        if (auto* parent = getParentComponent()) {
            if (getBounds() != parent->getLocalBounds()) {
                setBounds(parent->getLocalBounds());
            }
            toFront(false);
        }
    }

    double hoverStartSec_{ 0.0 };
    float alpha_{ 0.0f };
    juce::String lastValueText_{};
};

} // namespace shield::ui
