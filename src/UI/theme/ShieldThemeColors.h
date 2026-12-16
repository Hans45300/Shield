#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui::theme {

enum class ThemeMode {
    Dark = 0,
    Light
};

struct ThemePalette {
    juce::Colour windowBg;
    juce::Colour panelBg;
    juce::Colour subPanelBg;
    juce::Colour plotBg;
    juce::Colour plotGrid;
    juce::Colour controlBg;
    juce::Colour controlHover;
    juce::Colour trackBg;
    juce::Colour borderSubtle;
    juce::Colour borderMid;

    juce::Colour accentCyan;
    juce::Colour accentCyanDeep;
    juce::Colour accentCyanFill;
    juce::Colour accentCyanFillTop;
    juce::Colour modAmber;
    juce::Colour modAmberDeep;
    juce::Colour modAmberFill;

    juce::Colour textPrimary;
    juce::Colour textSecondary;
    juce::Colour textMuted;
};

inline ThemePalette makeDarkPalette() noexcept {
    return {
        .windowBg       = juce::Colour(0xff0d1015),
        .panelBg        = juce::Colour(0xff11151c),
        .subPanelBg     = juce::Colour(0xff151a23),
        .plotBg         = juce::Colour(0xff14181f),
        .plotGrid       = juce::Colour(0x22ffffff),
        .controlBg      = juce::Colour(0xff161b24),
        .controlHover   = juce::Colour(0xff232b38),
        .trackBg        = juce::Colour(0xff262e3a),
        .borderSubtle   = juce::Colour(0xff232a35),
        .borderMid      = juce::Colour(0xff2d3748),

        .accentCyan        = juce::Colour(0xff38bdf8),
        .accentCyanDeep    = juce::Colour(0xff0284c7),
        .accentCyanFill    = juce::Colour(0x0a38bdf8),
        .accentCyanFillTop = juce::Colour(0x5238bdf8),
        .modAmber          = juce::Colour(0xfff59e0b),
        .modAmberDeep      = juce::Colour(0xffb45309),
        .modAmberFill      = juce::Colour(0x38f59e0b),

        .textPrimary    = juce::Colour(0xfff8fafc),
        .textSecondary  = juce::Colour(0xffe2e8f0),
        .textMuted      = juce::Colour(0xff94a3b8)
    };
}

inline ThemePalette makeLightPalette() noexcept {
    return {
        .windowBg       = juce::Colour(0xffe2e8f0),
        .panelBg        = juce::Colour(0xfff8fafc),
        .subPanelBg     = juce::Colour(0xfff1f5f9),
        .plotBg         = juce::Colour(0xffeef2f6),
        .plotGrid       = juce::Colour(0x1f0f172a),
        .controlBg      = juce::Colour(0xffe2e8f0),
        .controlHover   = juce::Colour(0xffcbd5e1),
        .trackBg        = juce::Colour(0xffcbd5e1),
        .borderSubtle   = juce::Colour(0xffcbd5e1),
        .borderMid      = juce::Colour(0xff94a3b8),

        .accentCyan        = juce::Colour(0xff0284c7),
        .accentCyanDeep    = juce::Colour(0xff0369a1),
        .accentCyanFill    = juce::Colour(0x0c0284c7),
        .accentCyanFillTop = juce::Colour(0x480284c7),
        .modAmber          = juce::Colour(0xffd97706),
        .modAmberDeep      = juce::Colour(0xff92400e),
        .modAmberFill      = juce::Colour(0x34d97706),

        .textPrimary    = juce::Colour(0xff0f172a),
        .textSecondary  = juce::Colour(0xff1e293b),
        .textMuted      = juce::Colour(0xff475569)
    };
}

class ThemeState {
public:
    static ThemeMode mode() noexcept { return currentMode_; }
    static const ThemePalette& palette() noexcept { return currentPalette_; }

    static void setMode(ThemeMode m) noexcept {
        currentMode_ = m;
        currentPalette_ = (m == ThemeMode::Light) ? makeLightPalette() : makeDarkPalette();
    }

private:
    static inline ThemeMode currentMode_{ ThemeMode::Dark };
    static inline ThemePalette currentPalette_{ makeDarkPalette() };
};

inline const ThemePalette& current() noexcept {
    return ThemeState::palette();
}

} // namespace shield::ui::theme
