#pragma once

#include "UI/theme/ShieldThemeColors.h"
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class PresetBar : public juce::Component {
public:
    PresetBar() {
        auto styleBtn = [this](juce::TextButton& b, const juce::String& text) {
            b.setButtonText(text);
            b.setTriggeredOnMouseDown(false);
            addAndMakeVisible(b);
        };

        styleBtn(prevBtn_, "<");
        styleBtn(nameBtn_, "Init");
        styleBtn(favBtn_,  juce::CharPointer_UTF8("\xe2\x98\x86")); // ☆
        styleBtn(nextBtn_, ">");
        styleBtn(saveBtn_, "Save");

        prevBtn_.onClick = [this] { if (onPrev) onPrev(); };
        nextBtn_.onClick = [this] { if (onNext) onNext(); };
        nameBtn_.onClick = [this] { if (onToggleBrowser) onToggleBrowser(); };
        favBtn_.onClick  = [this] { if (onToggleFavorite) onToggleFavorite(); };
        saveBtn_.onClick = [this] { if (onSave) onSave(); };
    }

    void setPresetInfo(const juce::String& bank, const juce::String& name, bool isFavorite) {
        const juce::String label = (bank.isNotEmpty() ? (bank + " / " + name) : name)
                                 + juce::String(juce::CharPointer_UTF8("  \xe2\x96\xbe")); // ▾
        nameBtn_.setButtonText(label);
        favBtn_.setButtonText(isFavorite
            ? juce::CharPointer_UTF8("\xe2\x98\x85")   // ★
            : juce::CharPointer_UTF8("\xe2\x98\x86")); // ☆
        favBtn_.setColour(juce::TextButton::textColourOffId,
                          isFavorite ? theme::current().modAmber : theme::current().textMuted);
        repaint();
    }

    void resized() override {
        auto area = getLocalBounds();
        const int h = area.getHeight();
        const int navW  = juce::jlimit(22, 32, h);
        const int favW  = juce::jlimit(24, 34, h);
        const int saveW = juce::jlimit(42, 58, static_cast<int>(h * 1.7f));
        const int gap   = 2;

        prevBtn_.setBounds(area.removeFromLeft(navW));
        area.removeFromLeft(gap);
        saveBtn_.setBounds(area.removeFromRight(saveW));
        area.removeFromRight(gap);
        nextBtn_.setBounds(area.removeFromRight(navW));
        area.removeFromRight(gap);
        favBtn_.setBounds(area.removeFromRight(favW));
        area.removeFromRight(gap);
        nameBtn_.setBounds(area);
    }

    std::function<void()> onPrev;
    std::function<void()> onNext;
    std::function<void()> onToggleBrowser;
    std::function<void()> onToggleFavorite;
    std::function<void()> onSave;

private:
    juce::TextButton prevBtn_, nameBtn_, favBtn_, nextBtn_, saveBtn_;
};

} // namespace shield::ui
