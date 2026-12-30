#pragma once

#include "UI/panels/FxPanelBase.h"

namespace shield::ui {

class DistortionPanel : public FxPanelBase {
public:
    explicit DistortionPanel(params::ParameterStore& store)
        : FxPanelBase(store, { "DISTORT", KnobIconType::Drive, params::ParamId::FxDistEnabled, params::ParamId::FxDistMode,
            "Click: Toggle Distortion", "Distortion Mode",
            "Click: Tube / Tape / Diode / Hard Clip / Wavefold / Bitcrush / Fuzz / Rectify", {
                { "Tube Saturation",  ShieldIconFactory::createIconPath(KnobIconType::DistTube),     false },
                { "Tape Saturation",  ShieldIconFactory::createIconPath(KnobIconType::DistTape),     false },
                { "Diode Asymmetric", ShieldIconFactory::createIconPath(KnobIconType::DistDiode),    false },
                { "Hard Clip",        ShieldIconFactory::createIconPath(KnobIconType::DistHardClip), false },
                { "Wavefold",         ShieldIconFactory::createIconPath(KnobIconType::Fold),         false },
                { "Bitcrush",         ShieldIconFactory::createIconPath(KnobIconType::DistBitcrush), false },
                { "Fuzz",             ShieldIconFactory::createIconPath(KnobIconType::Fuzz),         false },
                { "Rectify",          ShieldIconFactory::createIconPath(KnobIconType::Rectify),      false }
            } }) {
        initKnobs({
            { &biasSlider_,  &biasIcon_,  params::ParamId::FxDistBias,  "Drag: Asymmetric Harmonic Bias" },
            { &driveSlider_, &driveIcon_, params::ParamId::FxDistDrive, "Drag: Drive Amount" },
            { &toneSlider_,  &toneIcon_,  params::ParamId::FxDistTone,  "Drag: Post Low-Pass Tone", { .isLog = true } },
            { &mixSlider_,   &mixIcon_,   params::ParamId::FxDistMix,   "Drag: Dry/Wet Mix" }
        });
    }

private:
    juce::Slider biasSlider_, driveSlider_, toneSlider_, mixSlider_;
    SilkscreenIcon biasIcon_{ KnobIconType::FxBias }, driveIcon_{ KnobIconType::Drive }, toneIcon_{ KnobIconType::Cutoff }, mixIcon_{ KnobIconType::Level };
};

class ChorusPanel : public FxPanelBase {
public:
    explicit ChorusPanel(params::ParameterStore& store)
        : FxPanelBase(store, { "CHORUS", KnobIconType::UnisonDetune, params::ParamId::FxChorusEnabled, params::ParamId::FxChorusMode,
            "Click: Toggle Chorus", "Chorus Mode",
            "Click: 2-Voice / Ensemble / Flanger / Phaser / Dimension / Vibrato / BBD Vintage", {
                { "Classic 2-Voice",   ShieldIconFactory::createIconPath(KnobIconType::ChorusTwoVoice), true },
                { "Ensemble 4-Voice",  ShieldIconFactory::createIconPath(KnobIconType::ChorusEnsemble), true },
                { "Flanger",           ShieldIconFactory::createIconPath(KnobIconType::ChorusFlanger),        true },
                { "Phaser 6-Stage",    ShieldIconFactory::createIconPath(KnobIconType::ChorusPhaser),    true },
                { "Dimension Widener", ShieldIconFactory::createIconPath(KnobIconType::ChorusDimension),        true },
                { "Vibrato",           ShieldIconFactory::createIconPath(KnobIconType::ChorusVibrato),         true },
                { "BBD Vintage",       ShieldIconFactory::createIconPath(KnobIconType::BbdVintage),   true }
            } }) {
        initKnobs({
            { &rateSlider_,   &rateIcon_,   params::ParamId::FxChorusRate,     "Drag: LFO Rate", { .isLog = true } },
            { &depthSlider_,  &depthIcon_,  params::ParamId::FxChorusDepth,    "Drag: Modulation Depth" },
            { &fbSlider_,     &fbIcon_,     params::ParamId::FxChorusFeedback, "Drag: Feedback (+/-)", { .bipolar = true } },
            { &spreadSlider_, &spreadIcon_, params::ParamId::FxChorusSpread,   "Drag: Stereo LFO Phase Spread" },
            { &mixSlider_,    &mixIcon_,    params::ParamId::FxChorusMix,      "Drag: Dry/Wet Mix" }
        });
    }

private:
    juce::Slider rateSlider_, depthSlider_, fbSlider_, spreadSlider_, mixSlider_;
    SilkscreenIcon rateIcon_{ KnobIconType::Stretch }, depthIcon_{ KnobIconType::Fold },
                   fbIcon_{ KnobIconType::Resonance }, spreadIcon_{ KnobIconType::FxStereoSpread }, mixIcon_{ KnobIconType::Level };
};

class DelayPanel : public FxPanelBase {
public:
    explicit DelayPanel(params::ParameterStore& store)
        : FxPanelBase(store, { "DELAY", KnobIconType::EnvDelay, params::ParamId::FxDelayEnabled, params::ParamId::FxDelayMode,
            "Click: Toggle Delay", "Delay Mode",
            "Click: Stereo / Ping-Pong / Tape / Dual 3:4 / Golden Ratio / Diffusion", {
                { "Stereo Delay",         ShieldIconFactory::createIconPath(KnobIconType::DelayStereo),     true },
                { "Ping-Pong Delay",      ShieldIconFactory::createIconPath(KnobIconType::DelayPingPong),       true },
                { "Tape (Wow/Flutter)",   ShieldIconFactory::createIconPath(KnobIconType::DelayTape),      true },
                { "Dual 3:4 Polyrhythm",  ShieldIconFactory::createIconPath(KnobIconType::DelayDual),      true },
                { "Golden Ratio Ambient", ShieldIconFactory::createIconPath(KnobIconType::DelayGolden),   true },
                { "Diffusion Cloud",      ShieldIconFactory::createIconPath(KnobIconType::Diffusion), true }
            }, 0, false, { &syncBtn_, params::ParamId::FxDelaySync, "Click: Toggle Free ms / DAW Tempo Sync" } }) {
        initKnobs({
            { &divSlider_,  &divIcon_,  params::ParamId::FxDelayDivision, "Drag: Beat Division (1/1 .. 1/32)", { .interval = 1.0 },
              &timeSlider_, &timeIcon_, params::ParamId::FxDelayTimeMs,   "Drag: Delay Time (ms)", { .isLog = true } },
            { &fbSlider_,   &fbIcon_,   params::ParamId::FxDelayFeedback, "Drag: Feedback" },
            { &toneSlider_, &toneIcon_, params::ParamId::FxDelayTone,     "Drag: Feedback Low-Pass Damping", { .isLog = true } },
            { &modSlider_,  &modIcon_,  params::ParamId::FxDelayMod,      "Drag: Pitch Wow & Flutter Modulation" },
            { &mixSlider_,  &mixIcon_,  params::ParamId::FxDelayMix,      "Drag: Dry/Wet Mix" }
        });
    }

private:
    IconToggleButton syncBtn_{ KnobIconType::Stretch };
    juce::Slider timeSlider_, divSlider_, fbSlider_, toneSlider_, modSlider_, mixSlider_;
    SilkscreenIcon modIcon_{ KnobIconType::FxTapeMod }, timeIcon_{ KnobIconType::EnvDelay }, divIcon_{ KnobIconType::Stretch },
                   fbIcon_{ KnobIconType::Resonance }, toneIcon_{ KnobIconType::Cutoff }, mixIcon_{ KnobIconType::Level };
};
class ReverbPanel : public FxPanelBase {
public:
    explicit ReverbPanel(params::ParameterStore& store)
        : FxPanelBase(store, { "REVERB", KnobIconType::Width, params::ParamId::FxReverbEnabled, params::ParamId::FxReverbMode,
            "Click: Toggle FDN Reverb", "Reverb Mode",
            "Click: Hall / Plate / Shimmer / Freeze / Cathedral / Bloom", {
                { "Hall",      ShieldIconFactory::createIconPath(KnobIconType::ReverbHall),        true },
                { "Plate",     ShieldIconFactory::createIconPath(KnobIconType::ReverbPlate),      true },
                { "Shimmer",   ShieldIconFactory::createIconPath(KnobIconType::ReverbShimmer), true },
                { "Freeze",    ShieldIconFactory::createIconPath(KnobIconType::ReverbFreeze),      true },
                { "Cathedral", ShieldIconFactory::createIconPath(KnobIconType::Cathedral),    true },
                { "Bloom",     ShieldIconFactory::createIconPath(KnobIconType::Bloom),        true }
            } }) {
        initKnobs({
            { &sizeSlider_,   &sizeIcon_,   params::ParamId::FxReverbSize,     "Drag: Room Size / Decay" },
            { &preSlider_,    &preIcon_,    params::ParamId::FxReverbPreDelay, "Drag: Pre-Delay" },
            { &dampSlider_,   &dampIcon_,   params::ParamId::FxReverbDamping,  "Drag: High-Frequency Damping" },
            { &lowCutSlider_, &lowCutIcon_, params::ParamId::FxReverbLowCut,   "Drag: Tank High-Pass Low-Cut", { .isLog = true } },
            { &widthSlider_,  &widthIcon_,  params::ParamId::FxReverbWidth,    "Drag: Stereo Spread" },
            { &mixSlider_,    &mixIcon_,    params::ParamId::FxReverbMix,      "Drag: Dry/Wet Mix" }
        });
    }

private:
    juce::Slider sizeSlider_, preSlider_, dampSlider_, lowCutSlider_, widthSlider_, mixSlider_;
    SilkscreenIcon sizeIcon_{ KnobIconType::EnvRelease }, preIcon_{ KnobIconType::EnvDelay }, lowCutIcon_{ KnobIconType::FxLowCut },
                   dampIcon_{ KnobIconType::Cutoff }, widthIcon_{ KnobIconType::Width }, mixIcon_{ KnobIconType::Level };
};

class BusCompressorPanel : public FxPanelBase {
public:
    explicit BusCompressorPanel(params::ParameterStore& store)
        : FxPanelBase(store, { "COMP", KnobIconType::Fold, params::ParamId::FxCompEnabled, params::ParamId::FxCompMode,
            "Click: Toggle Bus Compressor", "Compressor Mode",
            "Click: VCA Glue / Opto Smooth / Console Color / Punch FET", {
                { "VCA Glue",      ShieldIconFactory::createIconPath(KnobIconType::CompVca),     true },
                { "Opto Smooth",   ShieldIconFactory::createIconPath(KnobIconType::CompOpto),     true },
                { "Console Color", ShieldIconFactory::createIconPath(KnobIconType::CompConsole),    true },
                { "Punch FET",     ShieldIconFactory::createIconPath(KnobIconType::PunchFet), true }
            }, 10, true }) {
        initKnobs({
            { &threshSlider_, &threshIcon_, params::ParamId::FxCompThreshold, "Drag: Threshold (dB)" },
            { &attackSlider_, &attackIcon_, params::ParamId::FxCompAttack,    "Drag: Envelope Attack Time", { .isLog = true } },
            { &ratioSlider_,  &ratioIcon_,  params::ParamId::FxCompRatio,     "Drag: Compression Ratio" },
            { &makeupSlider_, &makeupIcon_, params::ParamId::FxCompMakeup,    "Drag: Makeup Gain (dB)" },
            { &mixSlider_,    &mixIcon_,    params::ParamId::FxCompMix,       "Drag: Parallel Dry/Wet Mix" }
        });
    }

private:
    juce::Slider threshSlider_, attackSlider_, ratioSlider_, makeupSlider_, mixSlider_;
    SilkscreenIcon threshIcon_{ KnobIconType::Bend }, ratioIcon_{ KnobIconType::Resonance }, attackIcon_{ KnobIconType::FxAttack },
                   makeupIcon_{ KnobIconType::Drive }, mixIcon_{ KnobIconType::Level };
};

class LimiterPanel : public FxPanelBase {
public:
    explicit LimiterPanel(params::ParameterStore& store)
        : FxPanelBase(store, { "LIMITER", KnobIconType::Level, params::ParamId::FxLimiterEnabled, params::ParamId::FxLimiterMode,
            "Click: Toggle Brickwall Limiter", "Limiter Mode",
            "Click: Transparent / Punch / Warm Clip", {
                { "Transparent Mastering", ShieldIconFactory::createIconPath(KnobIconType::LimiterTransparent), true },
                { "Punch Glue",            ShieldIconFactory::createIconPath(KnobIconType::LimiterPunch),  true },
                { "Warm Analog Clip",      ShieldIconFactory::createIconPath(KnobIconType::LimiterWarm), true }
            }, 10, true }) {
        initKnobs({
            { &threshSlider_, &threshIcon_, params::ParamId::FxLimiterThreshold,  "Drag: Limiter Threshold (dB)" },
            { &ceilSlider_,   &ceilIcon_,   params::ParamId::FxLimiterCeiling,    "Drag: Output Ceiling (dB)" },
            { &relSlider_,    &relIcon_,    params::ParamId::FxLimiterRelease,    "Drag: Release Time", { .isLog = true } },
            { &linkSlider_,   &linkIcon_,   params::ParamId::FxLimiterStereoLink, "Drag: Stereo Channel Link (0% Dual-Mono .. 100% Linked)" }
        });
    }

private:
    juce::Slider threshSlider_, ceilSlider_, relSlider_, linkSlider_;
    SilkscreenIcon threshIcon_{ KnobIconType::Bend }, ceilIcon_{ KnobIconType::Level },
                   linkIcon_{ KnobIconType::FxStereoLink }, relIcon_{ KnobIconType::EnvRelease };
};

} // namespace shield::ui
