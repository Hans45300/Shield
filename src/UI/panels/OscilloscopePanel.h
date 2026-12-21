#pragma once

#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "UI/bindings/UiBindingHelpers.h"
#include "UI/items/HoverTooltipOverlay.h"
#include "UI/items/ModulationDragOverlay.h"
#include "UI/items/SilkscreenIcon.h"
#include "UI/theme/ShieldThemeColors.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>

namespace shield::ui {

class OscilloscopePanel : public juce::Component {
public:
    enum class DisplayMode : int {
        Waveform = 0,
        SplitWaveform,
        MidSide,
        Lissajous,
        SpectrumEq,
        Count
    };

    static constexpr std::size_t kEqBands = 28;

    explicit OscilloscopePanel(params::ParameterStore& store)
        : store_(store) {
        helpers::setupKnob(*this, store_, masterGainSlider_, masterGainIcon_, params::ParamId::MasterGain);
        helpers::setupKnob(*this, store_, widthSlider_, widthIcon_, params::ParamId::SpatialWidth);
        helpers::setupKnob(*this, store_, spreadSlider_, spreadIcon_, params::ParamId::SpatialRandomPos);
        syncFromStore();
    }

    void updateFromSnapshot(const params::EngineSnapshots& snap) noexcept {
        waveL_ = snap.waveform.samples;
        waveR_ = snap.waveform.samplesR;
        peakL_ = std::max(snap.waveform.peakL, peakL_ * 0.88f);
        peakR_ = std::max(snap.waveform.peakR, peakR_ * 0.88f);
        if (displayMode_ == DisplayMode::SpectrumEq) {
            computeSpectrumBands();
        }
        repaint();
    }

    void syncFromStore() {
        helpers::syncSliderFromStore(store_, masterGainSlider_, params::ParamId::MasterGain);
        helpers::syncSliderFromStore(store_, widthSlider_, params::ParamId::SpatialWidth);
        helpers::syncSliderFromStore(store_, spreadSlider_, params::ParamId::SpatialRandomPos);
    }

    void updateModArcs(const std::array<Sample, params::kNumParameters>& modValues) {
        helpers::updateSliderModArc(store_, masterGainSlider_, params::ParamId::MasterGain, modValues);
        helpers::updateSliderModArc(store_, widthSlider_, params::ParamId::SpatialWidth, modValues);
        helpers::updateSliderModArc(store_, spreadSlider_, params::ParamId::SpatialRandomPos, modValues);
    }

    void registerModulationTargets(ModulationDragOverlay& dragOverlay) {
        dragOverlay.registerTarget(masterGainSlider_, params::ParamId::MasterGain);
        dragOverlay.registerTarget(widthSlider_, params::ParamId::SpatialWidth);
        dragOverlay.registerTarget(spreadSlider_, params::ParamId::SpatialRandomPos);
    }

    void registerTooltips(HoverTooltipOverlay& overlay, std::function<juce::String(params::ParamId)> fmt) {
        overlay.registerControl(scopeScreen_, ControlHelpInfo{
            .title = "Master Analyzer",
            .valueProvider = [this] {
                switch (displayMode_) {
                    case DisplayMode::SplitWaveform: return "Mode: Split Stereo (Top: L / Bottom: R)";
                    case DisplayMode::MidSide:       return "Mode: Mid / Side (Mid: Cyan / Side: Amber)";
                    case DisplayMode::Lissajous:     return "Mode: Stereo XY (Lissajous)";
                    case DisplayMode::SpectrumEq:    return "Mode: Pitch / Frequency EQ Bands";
                    default:                         return "Mode: Stereo Overlay (L: Cyan / R: Amber)";
                }
            },
            .actionsHint = "Click: Cycle Overlay / Split / Mid-Side / Stereo XY / Spectrum"
        });
        helpers::registerSliderTooltip(store_, overlay, masterGainSlider_, params::ParamId::MasterGain, fmt,
                                       "Drag: Master Output Gain | Double-click: 80%");
        helpers::registerSliderTooltip(store_, overlay, widthSlider_, params::ParamId::SpatialWidth, fmt,
                                       "Drag: Stereo Width | Double-click: 100%");
        helpers::registerSliderTooltip(store_, overlay, spreadSlider_, params::ParamId::SpatialRandomPos, fmt,
                                       "Drag: Per-Voice Random Position | Double-click: 0%");
    }

    void mouseUp(const juce::MouseEvent& e) override {
        if (scopeBounds_.contains(e.getPosition())) {
            const int next = (static_cast<int>(displayMode_) + 1) % static_cast<int>(DisplayMode::Count);
            displayMode_ = static_cast<DisplayMode>(next);
            if (displayMode_ == DisplayMode::SpectrumEq) {
                computeSpectrumBands();
            }
            repaint();
        }
    }

    void lookAndFeelChanged() override { repaint(); }
    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto b = getLocalBounds().toFloat();
        g.setColour(c.panelBg);
        g.fillRoundedRectangle(b, 8.0f);
        g.setColour(c.borderSubtle);
        g.drawRoundedRectangle(b, 8.0f, 1.0f);

        const float titleFont = juce::jlimit(10.0f, 20.0f, static_cast<float>(getHeight()) * 0.048f);
        const int headerH = juce::jmax(16, getHeight() / 12);
        g.setColour(c.accentCyan);
        g.setFont(juce::FontOptions(titleFont, juce::Font::bold));

        const char* titleTxt = (displayMode_ == DisplayMode::SplitWaveform) ? "SCOPE SPLIT"
                             : (displayMode_ == DisplayMode::MidSide)       ? "MID / SIDE"
                             : (displayMode_ == DisplayMode::Lissajous)     ? "SCOPE XY"
                             : (displayMode_ == DisplayMode::SpectrumEq)    ? "SPECTRUM"
                                                                            : "SCOPE";
        g.drawText(titleTxt, 10, 4, 104, headerH, juce::Justification::centredLeft);

        if (displayMode_ != DisplayMode::Lissajous) {
            const float legFont = juce::jlimit(8.5f, 13.0f, titleFont * 0.72f);
            g.setFont(juce::FontOptions(legFont, juce::Font::bold));
            const bool isMs = (displayMode_ == DisplayMode::MidSide);
            g.setColour(c.accentCyan);
            g.drawText(isMs ? "M" : "L", 112, 4, 14, headerH, juce::Justification::centred);
            g.setColour(c.modAmber);
            g.drawText(isMs ? "S" : "R", 126, 4, 14, headerH, juce::Justification::centred);
        }

        if (scopeBounds_.isEmpty()) return;

        const auto sb = scopeBounds_.toFloat();
        g.setColour(c.subPanelBg);
        g.fillRect(sb);
        g.setColour(c.borderSubtle);
        g.drawRect(sb, 1.0f);

        const auto plot = sb.reduced(4.0f, 4.0f);
        if (plot.getWidth() <= 4.0f || plot.getHeight() <= 4.0f) return;

        if (displayMode_ == DisplayMode::Lissajous) {
            g.setColour(c.borderSubtle.withAlpha(0.5f));
            g.drawHorizontalLine(scopeBounds_.getCentreY(), sb.getX() + 3.0f, sb.getRight() - 3.0f);
            g.drawVerticalLine(scopeBounds_.getCentreX(), sb.getY() + 3.0f, sb.getBottom() - 3.0f);

            const float cx = plot.getCentreX();
            const float cy = plot.getCentreY();
            const float rx = plot.getWidth() * 0.46f;
            const float ry = plot.getHeight() * 0.46f;

            juce::Path xyPath;
            for (std::size_t i = 0; i < params::kSnapshotWaveformPoints; ++i) {
                const float l = waveL_[i];
                const float r = waveR_[i];
                const float px = cx + juce::jlimit(-1.0f, 1.0f, (r - l) * 0.707f) * rx;
                const float py = cy - juce::jlimit(-1.0f, 1.0f, (l + r) * 0.707f) * ry;
                if (i == 0) xyPath.startNewSubPath(px, py);
                else        xyPath.lineTo(px, py);
            }
            g.setColour(c.accentCyan);
            g.strokePath(xyPath, juce::PathStrokeType(1.6f));
        } else if (displayMode_ == DisplayMode::SpectrumEq) {
            // Grille horizontale dB discrète
            g.setColour(c.borderSubtle.withAlpha(0.45f));
            for (int r = 1; r <= 3; ++r) {
                const int gy = static_cast<int>(plot.getY() + plot.getHeight() * (static_cast<float>(r) * 0.25f));
                g.drawHorizontalLine(gy, plot.getX(), plot.getRight());
            }

            const float bandSlotW = plot.getWidth() / static_cast<float>(kEqBands);
            const float subBarW   = std::max(1.5f, (bandSlotW - 2.0f) * 0.5f);

            for (std::size_t bIdx = 0; bIdx < kEqBands; ++bIdx) {
                const float x0 = plot.getX() + static_cast<float>(bIdx) * bandSlotW + 0.5f;
                const float hL = juce::jlimit(0.0f, 1.0f, eqBandsL_[bIdx]) * plot.getHeight();
                const float hR = juce::jlimit(0.0f, 1.0f, eqBandsR_[bIdx]) * plot.getHeight();

                if (hL > 1.0f) {
                    g.setColour(c.accentCyan);
                    g.fillRoundedRectangle(x0, plot.getBottom() - hL, subBarW, hL, 1.0f);
                }
                if (hR > 1.0f) {
                    g.setColour(c.modAmber);
                    g.fillRoundedRectangle(x0 + subBarW, plot.getBottom() - hR, subBarW, hR, 1.0f);
                }
            }
        } else {
            const std::size_t triggerIdx = findZeroCrossingTrigger();
            const std::size_t drawCount = params::kSnapshotWaveformPoints - triggerIdx;
            const float stepX = plot.getWidth() / static_cast<float>(std::max<std::size_t>(1, drawCount - 1));

            juce::Path pathA, pathB; // A = L ou Mid (Cyan) | B = R ou Side (Ambre)
            pathA.preallocateSpace(static_cast<int>(drawCount) * 3);
            pathB.preallocateSpace(static_cast<int>(drawCount) * 3);

            if (displayMode_ == DisplayMode::SplitWaveform) {
                const float topCy = plot.getY() + plot.getHeight() * 0.25f;
                const float botCy = plot.getY() + plot.getHeight() * 0.75f;
                const float halfH = plot.getHeight() * 0.22f;

                g.setColour(c.borderSubtle.withAlpha(0.55f));
                g.drawHorizontalLine(scopeBounds_.getCentreY(), sb.getX() + 3.0f, sb.getRight() - 3.0f);
                g.setColour(c.borderSubtle.withAlpha(0.28f));
                g.drawHorizontalLine(static_cast<int>(topCy), sb.getX() + 3.0f, sb.getRight() - 3.0f);
                g.drawHorizontalLine(static_cast<int>(botCy), sb.getX() + 3.0f, sb.getRight() - 3.0f);

                for (std::size_t i = 0; i < drawCount; ++i) {
                    const float x = plot.getX() + static_cast<float>(i) * stepX;
                    const float yL = topCy - juce::jlimit(-1.0f, 1.0f, waveL_[triggerIdx + i]) * halfH;
                    const float yR = botCy - juce::jlimit(-1.0f, 1.0f, waveR_[triggerIdx + i]) * halfH;
                    if (i == 0) { pathA.startNewSubPath(x, yL); pathB.startNewSubPath(x, yR); }
                    else        { pathA.lineTo(x, yL);        pathB.lineTo(x, yR); }
                }
            } else {
                const float cy = plot.getCentreY();
                const float halfH = plot.getHeight() * 0.46f;
                g.setColour(c.borderSubtle.withAlpha(0.5f));
                g.drawHorizontalLine(scopeBounds_.getCentreY(), sb.getX() + 3.0f, sb.getRight() - 3.0f);

                const bool isMs = (displayMode_ == DisplayMode::MidSide);
                for (std::size_t i = 0; i < drawCount; ++i) {
                    const float x = plot.getX() + static_cast<float>(i) * stepX;
                    const float l = waveL_[triggerIdx + i];
                    const float r = waveR_[triggerIdx + i];
                    const float sigA = isMs ? (l + r) * 0.5f : l;
                    const float sigB = isMs ? (l - r) * 0.5f : r;
                    const float yA = cy - juce::jlimit(-1.0f, 1.0f, sigA) * halfH;
                    const float yB = cy - juce::jlimit(-1.0f, 1.0f, sigB) * halfH;
                    if (i == 0) { pathA.startNewSubPath(x, yA); pathB.startNewSubPath(x, yB); }
                    else        { pathA.lineTo(x, yA);        pathB.lineTo(x, yB); }
                }
            }

            g.setColour(c.modAmber.withAlpha(0.90f));
            g.strokePath(pathB, juce::PathStrokeType(1.7f));
            g.setColour(c.accentCyan);
            g.strokePath(pathA, juce::PathStrokeType(1.8f));
        }
        // Crête-mètres stéréo L (Cyan) / R (Ambre)
        if (!meterBounds_.isEmpty()) {
            const int barW = std::max(2, (meterBounds_.getWidth() - 2) / 2);
            auto drawMeter = [&](int x, float peak, juce::Colour col) {
                const float h = static_cast<float>(meterBounds_.getHeight());
                const float fillH = juce::jlimit(0.0f, 1.0f, peak) * h;
                g.setColour(c.subPanelBg);
                g.fillRect(x, meterBounds_.getY(), barW, meterBounds_.getHeight());
                g.setColour(peak > 0.98f ? juce::Colours::orangered : col);
                g.fillRect(x, meterBounds_.getBottom() - static_cast<int>(fillH), barW, static_cast<int>(fillH));
            };
            drawMeter(meterBounds_.getX(), peakL_, c.accentCyan);
            drawMeter(meterBounds_.getRight() - barW, peakR_, c.modAmber);
        }
    }

    void resized() override {
        const int pad = juce::jmax(4, getHeight() / 36);
        auto area = getLocalBounds().reduced(pad);
        area.removeFromTop(juce::jmax(16, getHeight() / 12));

        // 1. Colonne des 3 potentiomètres tout à droite
        const int rightW = juce::jmax(44, static_cast<int>(area.getWidth() * 0.22f));
        auto rightCol = area.removeFromRight(rightW);
        area.removeFromRight(pad);

        // 2. Vu-mètres stéréo sur toute la hauteur, juste à gauche des potentiomètres
        const int meterW = juce::jlimit(8, 14, static_cast<int>(area.getWidth() * 0.05f));
        meterBounds_ = area.removeFromRight(meterW);
        area.removeFromRight(pad);

        // 3. Écran de l'oscilloscope à gauche
        scopeBounds_ = helpers::fitAspectRatio(area, 1.5f);
        scopeScreen_.setBounds(scopeBounds_);

        const int cellH = rightCol.getHeight() / 3;
        auto placeControl = [&](juce::Slider& slider, SilkscreenIcon& icon) {
            auto cell = rightCol.removeFromTop(cellH);
            const int iconH = juce::jmax(10, cell.getHeight() / 4);
            icon.setBounds(cell.removeFromTop(iconH));
            const int knobSz = juce::jmin(helpers::knobDiameter(slider), cell.getWidth(), cell.getHeight());
            slider.setBounds(cell.withSizeKeepingCentre(knobSz, knobSz));
        };
        placeControl(widthSlider_, widthIcon_);
        placeControl(spreadSlider_, spreadIcon_);
        placeControl(masterGainSlider_, masterGainIcon_);
    }


private:

std::size_t findZeroCrossingTrigger() const noexcept {
    constexpr std::size_t kSearchEnd = params::kSnapshotWaveformPoints / 2;
    for (std::size_t i = 1; i < kSearchEnd; ++i) {
        const float prev = (waveL_[i - 1] + waveR_[i - 1]) * 0.5f;
        const float curr = (waveL_[i] + waveR_[i]) * 0.5f;
        if (prev <= 0.0f && curr > 0.0f) {
            return i;
        }
    }
    return 0;
}


void computeSpectrumBands() noexcept {
        constexpr std::size_t N = params::kSnapshotWaveformPoints;
        constexpr float kTwoPi = 6.28318530718f;
        constexpr float kMinBin = 1.0f;   // Graves (~180 Hz sur fenêtre 256)
        constexpr float kMaxBin = 96.0f;  // Aigus (~18 kHz)

        std::array<float, N> winL{}, winR{};
        for (std::size_t n = 0; n < N; ++n) {
            const float w = 0.5f * (1.0f - std::cos(kTwoPi * static_cast<float>(n) / static_cast<float>(N - 1)));
            winL[n] = waveL_[n] * w;
            winR[n] = waveR_[n] * w;
        }

        const float logRatio = std::log(kMaxBin / kMinBin);
        for (std::size_t b = 0; b < kEqBands; ++b) {
            const float norm = static_cast<float>(b) / static_cast<float>(kEqBands - 1);
            const float k = kMinBin * std::exp(norm * logRatio);
            const float omega = kTwoPi * k / static_cast<float>(N);
            const float coeff = 2.0f * std::cos(omega);

            auto goertzelMag = [&](const std::array<float, N>& buf) noexcept -> float {
                float s1 = 0.0f, s2 = 0.0f;
                for (std::size_t n = 0; n < N; ++n) {
                    const float s0 = buf[n] + coeff * s1 - s2;
                    s2 = s1;
                    s1 = s0;
                }
                const float power = std::max(0.0f, s1 * s1 + s2 * s2 - coeff * s1 * s2);
                const float mag = std::sqrt(power) * (2.0f / static_cast<float>(N));
                // Échelle logarithmique dB (-54 dB .. 0 dB) + légère compensation tilt +3 dB/oct façon EQ
                const float db = 20.0f * std::log10(mag + 1e-5f) + norm * 12.0f;
                return juce::jlimit(0.0f, 1.0f, (db + 54.0f) / 54.0f);
            };

            const float targetL = goertzelMag(winL);
            const float targetR = goertzelMag(winR);
            eqBandsL_[b] = (targetL > eqBandsL_[b]) ? targetL : (eqBandsL_[b] * 0.82f + targetL * 0.18f);
            eqBandsR_[b] = (targetR > eqBandsR_[b]) ? targetR : (eqBandsR_[b] * 0.82f + targetR * 0.18f);
        }
    }

    params::ParameterStore& store_;
    juce::Component scopeScreen_;

    juce::Slider masterGainSlider_;
    juce::Slider widthSlider_;
    juce::Slider spreadSlider_;
    SilkscreenIcon masterGainIcon_{ KnobIconType::Level };
    SilkscreenIcon widthIcon_{ KnobIconType::Width };
    SilkscreenIcon spreadIcon_{ KnobIconType::Pan };

    std::array<Sample, params::kSnapshotWaveformPoints> waveL_{};
    std::array<Sample, params::kSnapshotWaveformPoints> waveR_{};
    std::array<float, kEqBands> eqBandsL_{};
    std::array<float, kEqBands> eqBandsR_{};
    float peakL_{ 0.0f };
    float peakR_{ 0.0f };
    DisplayMode displayMode_{ DisplayMode::Waveform };

    juce::Rectangle<int> scopeBounds_;
    juce::Rectangle<int> meterBounds_;
};

} // namespace shield::ui
