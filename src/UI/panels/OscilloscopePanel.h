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
#include <juce_dsp/juce_dsp.h>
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
        FftCurve,
        SplitFftCurve,
        Spectrogram,
        SplitSpectrogram,
        Count
    };

    static constexpr std::size_t kEqBands = 28;
    static constexpr std::size_t kFftCurvePoints = 128;
    static constexpr int kFftOrder = 10; // 2^10 = 1024 points
    static constexpr std::size_t kFftSize = 1u << kFftOrder;
    static constexpr int kSpectrogramWidth = 240;
    static constexpr int kSpectrogramHeight = 112;

    explicit OscilloscopePanel(params::ParameterStore& store)
        : store_(store) {
        helpers::setupKnob(*this, store_, masterGainSlider_, masterGainIcon_, params::ParamId::MasterGain);
        helpers::setupKnob(*this, store_, widthSlider_, widthIcon_, params::ParamId::SpatialWidth);
        helpers::setupKnob(*this, store_, spreadSlider_, spreadIcon_, params::ParamId::SpatialRandomPos);
        syncFromStore();
    }

    void updateFromSnapshot(const params::EngineSnapshots& snap) {
        waveL_ = snap.waveform.samples;
        waveR_ = snap.waveform.samplesR;
        peakL_ = std::max(snap.waveform.peakL, peakL_ * 0.88f);
        peakR_ = std::max(snap.waveform.peakR, peakR_ * 0.88f);
        if (isSpectralMode()) {
            computeSpectrumBands();
            if (isSpectrogramMode()) {
                pushSpectrogramColumn();
            }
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
                    case DisplayMode::SplitWaveform:    return "Mode: Split Stereo (Top: L / Bottom: R)";
                    case DisplayMode::MidSide:          return "Mode: Mid / Side (Mid: Cyan / Side: Amber)";
                    case DisplayMode::Lissajous:        return "Mode: Stereo XY (Lissajous)";
                    case DisplayMode::SpectrumEq:       return "Mode: Pitch / Frequency EQ Bands";
                    case DisplayMode::FftCurve:         return "Mode: Continuous Stereo FFT Analyzer (L: Cyan / R: Amber)";
                    case DisplayMode::SplitFftCurve:    return "Mode: Split Stereo FFT Analyzer (Top: L / Bottom: R)";
                    case DisplayMode::Spectrogram:      return "Mode: Stereo Spectrogram Overlay (L: Cyan / R: Amber)";
                    case DisplayMode::SplitSpectrogram: return "Mode: Split Spectrogram (Top: L / Bottom: R)";
                    default:                            return "Mode: Stereo Overlay (L: Cyan / R: Amber)";
                }
            },
            .actionsHint = "Click: Cycle Scope / Split / M-S / XY / EQ / FFT / Spectrogram"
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
            if (isSpectralMode()) {
                computeSpectrumBands();
                if (isSpectrogramMode()) {
                    resetSpectrogramBuffer();
                    pushSpectrogramColumn();
                }
            }
            repaint();
        }
    }

    void lookAndFeelChanged() override {
        if (isSpectrogramMode()) {
            resetSpectrogramBuffer();
        }
        repaint();
    }

    void paint(juce::Graphics& g) override {
        const auto& c = theme::current();
        const auto b = getLocalBounds().toFloat();
        g.setColour(c.panelBg);
        g.fillRoundedRectangle(b, 1.0f);
        g.setColour(c.borderSubtle);
        g.drawRoundedRectangle(b, 1.0f, 1.0f);

        const float titleFont = juce::jlimit(10.0f, 20.0f, static_cast<float>(getHeight()) * 0.048f);
        const int headerH = juce::jmax(16, getHeight() / 12);
        g.setColour(c.accentCyan);
        g.setFont(juce::FontOptions(titleFont, juce::Font::bold));

        const char* titleTxt = (displayMode_ == DisplayMode::SplitWaveform)    ? "SCOPE SPLIT"
                             : (displayMode_ == DisplayMode::MidSide)          ? "MID / SIDE"
                             : (displayMode_ == DisplayMode::Lissajous)        ? "SCOPE XY"
                             : (displayMode_ == DisplayMode::SpectrumEq)       ? "SPECTRUM"
                             : (displayMode_ == DisplayMode::FftCurve)         ? "FFT ANALYZER"
                             : (displayMode_ == DisplayMode::SplitFftCurve)    ? "FFT SPLIT"
                             : (displayMode_ == DisplayMode::Spectrogram)      ? "SONOGRAM"
                             : (displayMode_ == DisplayMode::SplitSpectrogram) ? "SONO SPLIT"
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

            constexpr std::size_t kWaveOffset = params::kSnapshotWaveformPoints - params::kScopeDisplayPoints;
            juce::Path xyPath;
            for (std::size_t i = 0; i < params::kScopeDisplayPoints; ++i) {
                const float l = waveL_[kWaveOffset + i];
                const float r = waveR_[kWaveOffset + i];
                const float px = cx + juce::jlimit(-1.0f, 1.0f, (r - l) * 0.707f) * rx;
                const float py = cy - juce::jlimit(-1.0f, 1.0f, (l + r) * 0.707f) * ry;
                if (i == 0) xyPath.startNewSubPath(px, py);
                else        xyPath.lineTo(px, py);
            }
            g.setColour(c.accentCyan);
            g.strokePath(xyPath, juce::PathStrokeType(1.6f));
        } else if (displayMode_ == DisplayMode::SpectrumEq) {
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
        } else if (displayMode_ == DisplayMode::FftCurve || displayMode_ == DisplayMode::SplitFftCurve) {
            const bool isSplit = (displayMode_ == DisplayMode::SplitFftCurve);
            juce::Path pathL, pathR, fillL, fillR;
            pathL.preallocateSpace(static_cast<int>(kFftCurvePoints) * 3);
            pathR.preallocateSpace(static_cast<int>(kFftCurvePoints) * 3);

            const float stepX = plot.getWidth() / static_cast<float>(kFftCurvePoints - 1);

            if (isSplit) {
                const float midY  = plot.getCentreY();
                const float halfH = plot.getHeight() * 0.46f;
                const float topBase = midY - 2.0f;
                const float botBase = plot.getBottom();

                g.setColour(c.borderSubtle.withAlpha(0.65f));
                g.drawHorizontalLine(scopeBounds_.getCentreY(), sb.getX() + 3.0f, sb.getRight() - 3.0f);

                for (std::size_t i = 0; i < kFftCurvePoints; ++i) {
                    const float x  = plot.getX() + static_cast<float>(i) * stepX;
                    const float yL = topBase - fftSmoothL_[i] * halfH;
                    const float yR = botBase - fftSmoothR_[i] * halfH;
                    if (i == 0) {
                        pathL.startNewSubPath(x, yL); fillL.startNewSubPath(x, topBase); fillL.lineTo(x, yL);
                        pathR.startNewSubPath(x, yR); fillR.startNewSubPath(x, botBase); fillR.lineTo(x, yR);
                    } else {
                        pathL.lineTo(x, yL); fillL.lineTo(x, yL);
                        pathR.lineTo(x, yR); fillR.lineTo(x, yR);
                    }
                    if (i == kFftCurvePoints - 1) {
                        fillL.lineTo(x, topBase); fillL.closeSubPath();
                        fillR.lineTo(x, botBase); fillR.closeSubPath();
                    }
                }

                g.setColour(c.accentCyanFillTop.withAlpha(0.24f));
                g.fillPath(fillL);
                g.setColour(c.modAmberFill.withAlpha(0.24f));
                g.fillPath(fillR);
                g.setColour(c.accentCyan);
                g.strokePath(pathL, juce::PathStrokeType(1.6f));
                g.setColour(c.modAmber);
                g.strokePath(pathR, juce::PathStrokeType(1.6f));
            } else {
                g.setColour(c.borderSubtle.withAlpha(0.45f));
                for (int r = 1; r <= 3; ++r) {
                    const int gy = static_cast<int>(plot.getY() + plot.getHeight() * (static_cast<float>(r) * 0.25f));
                    g.drawHorizontalLine(gy, plot.getX(), plot.getRight());
                }

                for (std::size_t i = 0; i < kFftCurvePoints; ++i) {
                    const float x  = plot.getX() + static_cast<float>(i) * stepX;
                    const float yL = plot.getBottom() - fftSmoothL_[i] * plot.getHeight();
                    const float yR = plot.getBottom() - fftSmoothR_[i] * plot.getHeight();
                    if (i == 0) {
                        pathL.startNewSubPath(x, yL); pathR.startNewSubPath(x, yR);
                        fillL.startNewSubPath(x, plot.getBottom()); fillL.lineTo(x, yL);
                    } else {
                        pathL.lineTo(x, yL); pathR.lineTo(x, yR); fillL.lineTo(x, yL);
                    }
                    if (i == kFftCurvePoints - 1) {
                        fillL.lineTo(x, plot.getBottom()); fillL.closeSubPath();
                    }
                }

                g.setColour(c.accentCyanFillTop.withAlpha(0.22f));
                g.fillPath(fillL);
                g.setColour(c.modAmber.withAlpha(0.90f));
                g.strokePath(pathR, juce::PathStrokeType(1.45f));
                g.setColour(c.accentCyan);
                g.strokePath(pathL, juce::PathStrokeType(1.65f));
            }
        } else if (isSpectrogramMode()) {
            ensureSpectrogramImage();
            g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
            g.drawImage(spectrogramImage_, plot);

            if (displayMode_ == DisplayMode::SplitSpectrogram) {
                g.setColour(c.borderSubtle.withAlpha(0.75f));
                g.drawHorizontalLine(scopeBounds_.getCentreY(), sb.getX() + 3.0f, sb.getRight() - 3.0f);
            }
        } else {
            constexpr std::size_t kWaveOffset = params::kSnapshotWaveformPoints - params::kScopeDisplayPoints;
            const std::size_t triggerIdx = kWaveOffset + findZeroCrossingTrigger();
            const std::size_t drawCount = params::kSnapshotWaveformPoints - triggerIdx;
            const float stepX = plot.getWidth() / static_cast<float>(std::max<std::size_t>(1, drawCount - 1));

            juce::Path pathA, pathB;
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

        const int rightW = juce::jmax(44, static_cast<int>(area.getWidth() * 0.22f));
        auto rightCol = area.removeFromRight(rightW);
        area.removeFromRight(pad);

        const int meterW = juce::jlimit(8, 14, static_cast<int>(area.getWidth() * 0.05f));
        meterBounds_ = area.removeFromRight(meterW);
        area.removeFromRight(pad);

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
        constexpr std::size_t kWaveOffset = params::kSnapshotWaveformPoints - params::kScopeDisplayPoints;
        constexpr std::size_t kSearchEnd = params::kScopeDisplayPoints / 2;
        for (std::size_t i = 1; i < kSearchEnd; ++i) {
            const float prev = (waveL_[kWaveOffset + i - 1] + waveR_[kWaveOffset + i - 1]) * 0.5f;
            const float curr = (waveL_[kWaveOffset + i] + waveR_[kWaveOffset + i]) * 0.5f;
            if (prev <= 0.0f && curr > 0.0f) {
                return i;
            }
        }
        return 0;
    }

    void computeSpectrumBands() {
        constexpr std::size_t N = kFftSize;
        constexpr std::size_t kHalfN = N / 2;
        constexpr float kTwoPi = 6.28318530718f;
        constexpr float kMinBin = 1.0f;
        constexpr float kMaxBin = 384.0f;

        if (!hannInitialized_) {
            for (std::size_t n = 0; n < N; ++n) {
                hannWindow_[n] = 0.5f * (1.0f - std::cos(kTwoPi * static_cast<float>(n) / static_cast<float>(N - 1)));
            }
            hannInitialized_ = true;
        }

        auto runChannelFft = [&](const std::array<Sample, params::kSnapshotWaveformPoints>& src,
                                 std::array<float, kHalfN>& outBins,
                                 std::array<float, kEqBands>& dstBands,
                                 std::array<float, kFftCurvePoints>& dstCurve) {
            fftBuffer_.fill(0.0f);
            for (std::size_t n = 0; n < N; ++n) {
                fftBuffer_[n] = src[n] * hannWindow_[n];
            }

            fft_.performFrequencyOnlyForwardTransform(fftBuffer_.data());

            for (std::size_t k = 0; k < kHalfN; ++k) {
                outBins[k] = fftBuffer_[k] * (2.0f / static_cast<float>(N));
            }

            const float logRatio = std::log(kMaxBin / kMinBin);
            for (std::size_t b = 0; b < kEqBands; ++b) {
                const float norm = static_cast<float>(b) / static_cast<float>(kEqBands - 1);
                const float target = sampleFftLinearDb(outBins, norm, logRatio);
                dstBands[b] = (target > dstBands[b]) ? target : (dstBands[b] * 0.80f + target * 0.20f);
            }

            if (displayMode_ == DisplayMode::FftCurve || displayMode_ == DisplayMode::SplitFftCurve) {
                for (std::size_t i = 0; i < kFftCurvePoints; ++i) {
                    const float norm = static_cast<float>(i) / static_cast<float>(kFftCurvePoints - 1);
                    const float target = sampleFftLinearDb(outBins, norm, logRatio);
                    dstCurve[i] = (target > dstCurve[i]) ? target : (dstCurve[i] * 0.78f + target * 0.22f);
                }
            }
        };

        runChannelFft(waveL_, fftMagL_, eqBandsL_, fftSmoothL_);
        runChannelFft(waveR_, fftMagR_, eqBandsR_, fftSmoothR_);
    }

    static float sampleFftLinearDb(const std::array<float, kFftSize / 2>& bins,
                                   float norm, float logRatio) noexcept {
        constexpr std::size_t kHalfN = kFftSize / 2;
        constexpr float kMinBin = 1.0f;
        const float exactBin = kMinBin * std::exp(norm * logRatio);
        const std::size_t bin0 = std::min(kHalfN - 1, static_cast<std::size_t>(exactBin));
        const std::size_t bin1 = std::min(kHalfN - 1, bin0 + 1);
        const float frac = exactBin - static_cast<float>(bin0);
        const float mag = bins[bin0] * (1.0f - frac) + bins[bin1] * frac;
        const float db = 20.0f * std::log10(mag + 1e-5f) + norm * 12.0f;
        return juce::jlimit(0.0f, 1.0f, (db + 58.0f) / 58.0f);
    }
    bool isSpectralMode() const noexcept {
        return displayMode_ == DisplayMode::SpectrumEq
            || displayMode_ == DisplayMode::FftCurve
            || displayMode_ == DisplayMode::SplitFftCurve
            || displayMode_ == DisplayMode::Spectrogram
            || displayMode_ == DisplayMode::SplitSpectrogram;
    }

    bool isSpectrogramMode() const noexcept {
        return displayMode_ == DisplayMode::Spectrogram
            || displayMode_ == DisplayMode::SplitSpectrogram;
    }

    void ensureSpectrogramImage() {
        if (!spectrogramImage_.isValid()) {
            spectrogramImage_ = juce::Image(juce::Image::ARGB, kSpectrogramWidth, kSpectrogramHeight, false);
            resetSpectrogramBuffer();
        }
    }

    void resetSpectrogramBuffer() {
        if (spectrogramImage_.isValid()) {
            spectrogramImage_.clear(spectrogramImage_.getBounds(), theme::current().subPanelBg);
        }
    }

    void pushSpectrogramColumn() {
        ensureSpectrogramImage();
        const auto& c = theme::current();
        const int w = spectrogramImage_.getWidth();
        const int h = spectrogramImage_.getHeight();

        spectrogramImage_.moveImageSection(0, 0, 1, 0, w - 1, h);

        juce::Image::BitmapData bitmap(spectrogramImage_, w - 1, 0, 1, h, juce::Image::BitmapData::writeOnly);
        const bool isSplit = (displayMode_ == DisplayMode::SplitSpectrogram);
        const int halfH = h / 2;
        const float logRatio = std::log(384.0f / 1.0f);

        for (int y = 0; y < h; ++y) {
            juce::Colour px = c.subPanelBg;
            if (isSplit) {
                const bool top = (y < halfH);
                const int localY = top ? y : (y - halfH);
                const float normY = 1.0f - (static_cast<float>(localY) / static_cast<float>(halfH - 1));
                const float val = std::pow(sampleFftLinearDb(top ? fftMagL_ : fftMagR_, normY, logRatio), 1.35f);
                const juce::Colour col = top ? c.accentCyan : c.modAmber;
                px = c.subPanelBg.interpolatedWith(col, val);
            } else {
                const float normY = 1.0f - (static_cast<float>(y) / static_cast<float>(h - 1));
                const float vL = std::pow(sampleFftLinearDb(fftMagL_, normY, logRatio), 1.35f);
                const float vR = std::pow(sampleFftLinearDb(fftMagR_, normY, logRatio), 1.35f);
                px = c.subPanelBg.interpolatedWith(c.accentCyan, vL);
                px = px.interpolatedWith(c.modAmber, vR * 0.85f);
            }
            bitmap.setPixelColour(0, y, px);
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

    juce::dsp::FFT fft_{ kFftOrder };
    std::array<float, kFftSize * 2> fftBuffer_{};
    std::array<float, kFftSize> hannWindow_{};
    std::array<float, kFftSize / 2> fftMagL_{};
    std::array<float, kFftSize / 2> fftMagR_{};
    std::array<float, kFftCurvePoints> fftSmoothL_{};
    std::array<float, kFftCurvePoints> fftSmoothR_{};
    bool hannInitialized_{ false };
    juce::Image spectrogramImage_;
};

} // namespace shield::ui
