#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <utility>

namespace shield::ui::theme {

enum class ThemeMode {
    Dark = 0,
    Light
};

enum class ControlLabelMode {
    Icons = 0,
    Labels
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
        .windowBg       = juce::Colour(0xff141414),
        .panelBg        = juce::Colour(0xff1d1d1d),
        .subPanelBg     = juce::Colour(0xff252525),
        .plotBg         = juce::Colour(0xff181818),
        .plotGrid       = juce::Colour(0x22ffffff),
        .controlBg      = juce::Colour(0xff292929),
        .controlHover   = juce::Colour(0xff353535),
        .trackBg        = juce::Colour(0xff3a3a3a),
        .borderSubtle   = juce::Colour(0xff343434),
        .borderMid      = juce::Colour(0xff484848),

        .accentCyan        = juce::Colour(0xff8bd7ff),
        .accentCyanDeep    = juce::Colour(0xff3030b4),
        .accentCyanFill    = juce::Colour(0x0a8bd7ff),
        .accentCyanFillTop = juce::Colour(0x528bd7ff),
        .modAmber          = juce::Colour(0xffffffd4),
        .modAmberDeep      = juce::Colour(0xfff0d54e),
        .modAmberFill      = juce::Colour(0x38ffffd4),

        .textPrimary    = juce::Colour(0xfff8fafc),
        .textSecondary  = juce::Colour(0xffe2e8f0),
        .textMuted      = juce::Colour(0xff94a3b8)
    };
}

inline ThemePalette makeLightPalette() noexcept {
    return {
        .windowBg       = juce::Colour(0xffcccccc),
        .panelBg        = juce::Colour(0xffdedede),
        .subPanelBg     = juce::Colour(0xffd4d4d4),
        .plotBg         = juce::Colour(0xffd0d0d0),
        .plotGrid       = juce::Colour(0x1f171717),
        .controlBg      = juce::Colour(0xffc8c8c8),
        .controlHover   = juce::Colour(0xffbcbcbc),
        .trackBg        = juce::Colour(0xffb8b8b8),
        .borderSubtle   = juce::Colour(0xffb4b4b4),
        .borderMid      = juce::Colour(0xff949494),

        .accentCyan        = juce::Colour(0xff68b8ed),
        .accentCyanDeep    = juce::Colour(0xff29299a),
        .accentCyanFill    = juce::Colour(0x0c68b8ed),
        .accentCyanFillTop = juce::Colour(0x4868b8ed),
        .modAmber          = juce::Colour(0xffd97706),
        .modAmberDeep      = juce::Colour(0xffb45309),
        .modAmberFill      = juce::Colour(0x38d97706),

        .textPrimary    = juce::Colour(0xff0f172a),
        .textSecondary  = juce::Colour(0xff1e293b),
        .textMuted      = juce::Colour(0xff475569)
    };
}

class ThemeState {
public:
    static ThemeMode mode() noexcept { return currentMode_; }
    static const ThemePalette& palette() noexcept { return currentPalette_; }
    static ControlLabelMode labelMode() noexcept { return currentLabelMode_; }

    static void setMode(ThemeMode m) noexcept {
        currentMode_ = m;
        currentPalette_ = (m == ThemeMode::Light) ? makeLightPalette() : makeDarkPalette();
    }

    static void setLabelMode(ControlLabelMode mode) noexcept {
        currentLabelMode_ = mode;
    }

private:
    static inline ThemeMode currentMode_{ ThemeMode::Dark };
    static inline ThemePalette currentPalette_{ makeDarkPalette() };
    static inline ControlLabelMode currentLabelMode_{ ControlLabelMode::Icons };
};

inline const ThemePalette& current() noexcept {
    return ThemeState::palette();
}

inline bool isLabelMode() noexcept {
    return ThemeState::labelMode() == ControlLabelMode::Labels;
}

// Reverse colours and opacity in the light theme, including symmetric waveform fills.
inline juce::ColourGradient makeGradient(juce::Colour startColour, juce::Point<float> start,
                                         juce::Colour endColour, juce::Point<float> end,
                                         bool symmetric = false) {
    if (ThemeState::mode() == ThemeMode::Light) {
        std::swap(startColour, endColour);
    }

    juce::ColourGradient gradient(startColour, start, endColour, end, false);
    if (symmetric) {
        gradient.addColour(0.5, endColour);
        gradient.addColour(1.0, startColour);
    }
    return gradient;
}

} // namespace shield::ui::theme
