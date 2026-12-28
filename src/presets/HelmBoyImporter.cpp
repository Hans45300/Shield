#include "presets/HelmBoyImporter.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>

namespace shield::presets {

using json = nlohmann::ordered_json;

namespace {

int compareVersionStrings(std::string_view a, std::string_view b) {
    while (!a.empty() || !b.empty()) {
        const auto dotA = a.find('.');
        const auto dotB = b.find('.');
        const auto partA = a.substr(0, dotA);
        const auto partB = b.substr(0, dotB);
        int valA = 0, valB = 0;
        for (char c : partA) {
            if (c >= '0' && c <= '9') valA = valA * 10 + (c - '0');
            else { valA = 0; break; }
        }
        for (char c : partB) {
            if (c >= '0' && c <= '9') valB = valB * 10 + (c - '0');
            else { valB = 0; break; }
        }
        if (valA != valB) return (valA > valB) ? 1 : -1;
        a = (dotA == std::string_view::npos) ? std::string_view{} : a.substr(dotA + 1);
        b = (dotB == std::string_view::npos) ? std::string_view{} : b.substr(dotB + 1);
    }
    return 0;
}

PresetMetadata extractHelmBoyMetadata(const json& root) {
    PresetMetadata meta{};
    meta.name = root.value("patch_name", std::string("Imported HelmBoy"));
    if (meta.name.empty()) meta.name = "Imported HelmBoy";
    meta.author = root.value("author", std::string("HelmBoy"));
    meta.category = root.value("folder_name", std::string("Imported"));
    if (meta.category.empty()) meta.category = "Imported";
    meta.version = kEngineVersion;
    meta.build = kEngineBuild;
    meta.schemaVersion = kCurrentSchemaVersion;

    const json* hbMeta = nullptr;
    if (root.contains("metadata") && root["metadata"].is_object()
        && root["metadata"].contains("helmboy") && root["metadata"]["helmboy"].is_object()) {
        hbMeta = &root["metadata"]["helmboy"];
    } else if (root.contains("helmboy_metadata") && root["helmboy_metadata"].is_object()) {
        hbMeta = &root["helmboy_metadata"];
    }

    if (hbMeta != nullptr) {
        if (hbMeta->contains("tags") && (*hbMeta)["tags"].is_array()) {
            for (const auto& t : (*hbMeta)["tags"]) {
                if (t.is_string() && !t.get<std::string>().empty()) {
                    meta.tags.push_back(t.get<std::string>());
                }
            }
        }
        if (hbMeta->contains("comment") && (*hbMeta)["comment"].is_string()) {
            meta.notes = (*hbMeta)["comment"].get<std::string>();
        }
    }
    const bool hasHelmBoyTag = std::any_of(meta.tags.begin(), meta.tags.end(),
        [](const std::string& t) { return t == "helmboy" || t == "HelmBoy"; });
    if (!hasHelmBoyTag) {
        meta.tags.emplace_back("helmboy");
    }
    return meta;
}
enum class ValueTransform : std::uint8_t {
    Direct = 0,
    MidiSemitoneToHz,
    Exp2Hz,
    Exp2PeriodToMs,
    DegreesToNormPhase,
    HelmStretchToShield,
    HelmFoldToShield,
    PercentToNorm,
    DbToGain10,
    DbToGain20,
    InvertToneToHz,
    MsToSec,
    FormantResToNorm,
    UnipolarToBipolar,
    NoiseRateToHz,
    NoiseDriveToGain,
    ReverbFbToSize,
    OscWaveChoice,
    LfoWaveChoice,
    LfoSyncChoice,
    LfoTempoChoice,
    ArpPatternChoice,
    ArpTempoChoice,
    DistTypeChoice,
    DelayTypeChoice,
    ReverbTypeChoice,
    SquareGain,
    AbsFeedback,
    ClampEnvTime
};

struct ParamMapEntry {
    std::string_view helmKey;
    params::ParamId shieldId;
    ValueTransform transform;
    double helmSpan;
};
Sample applyTransform(ValueTransform t, double v) noexcept {
    switch (t) {
        case ValueTransform::MidiSemitoneToHz:
            return static_cast<Sample>(440.0 * std::exp2((v - 69.0) / 12.0));
        case ValueTransform::Exp2Hz:
            return static_cast<Sample>(std::exp2(v));
        case ValueTransform::Exp2PeriodToMs:
            return static_cast<Sample>(1000.0 / std::max(1e-4, std::exp2(v)));
        case ValueTransform::DegreesToNormPhase: {
            double norm = std::fmod(v / 360.0, 1.0);
            return static_cast<Sample>(norm < 0.0 ? norm + 1.0 : norm);
        }
        case ValueTransform::HelmStretchToShield:
            return (v <= 0.5)
                ? static_cast<Sample>(0.1 + (v / 0.5) * 0.9)
                : static_cast<Sample>(1.0 + ((v - 0.5) / 0.5) * 7.0);
        case ValueTransform::HelmFoldToShield:
            return static_cast<Sample>(1.0 + std::clamp(v, 0.0, 1.0) * 11.0);
        case ValueTransform::PercentToNorm:
            return static_cast<Sample>(v * 0.01);
        case ValueTransform::DbToGain10:
            return static_cast<Sample>(std::clamp(std::pow(10.0, std::max(0.0, v) / 20.0), 1.0, 10.0));
        case ValueTransform::DbToGain20:
            return static_cast<Sample>(std::clamp(std::pow(10.0, std::max(0.0, v) / 20.0), 1.0, 20.0));
        case ValueTransform::InvertToneToHz:
            return static_cast<Sample>(200.0 * std::pow(90.0, std::clamp(v, 0.0, 1.0)));
        case ValueTransform::MsToSec:
            return static_cast<Sample>(v * 0.001);
        case ValueTransform::FormantResToNorm:
            return static_cast<Sample>((v - 0.5) / 1.5);
        case ValueTransform::UnipolarToBipolar:
            return static_cast<Sample>(v * 2.0 - 1.0);
        case ValueTransform::NoiseRateToHz:
            return static_cast<Sample>(10.0 * std::pow(2400.0, std::clamp(v, 0.0, 1.0)));
        case ValueTransform::NoiseDriveToGain:
            return static_cast<Sample>(1.0 + std::clamp(v, 0.0, 1.0) * 9.0);
        case ValueTransform::ReverbFbToSize:
            return static_cast<Sample>(0.05 + std::clamp((v + 1.0) * 0.5, 0.0, 1.0) * 0.95);
        case ValueTransform::OscWaveChoice: {
            constexpr std::array<int, 12> kMap = { 0, 1, 3, 2, 2, 9, 9, 9, 1, 1, 1, 5 };
            return static_cast<Sample>(kMap[static_cast<std::size_t>(std::clamp(static_cast<int>(std::llround(v)), 0, 11))]);
        }
        case ValueTransform::LfoWaveChoice: {
            constexpr std::array<int, 14> kMap = { 0, 1, 3, 2, 2, 9, 9, 9, 1, 1, 1, 9, 9, 0 };
            return static_cast<Sample>(kMap[static_cast<std::size_t>(std::clamp(static_cast<int>(std::llround(v)), 0, 13))]);
        }
        case ValueTransform::LfoSyncChoice:
            return (std::llround(v) == 0) ? 0.0f : 1.0f;
        case ValueTransform::LfoTempoChoice:
            return static_cast<Sample>(std::clamp(static_cast<int>(std::llround(v)), 0, 13));
        case ValueTransform::ArpPatternChoice: {
            constexpr std::array<int, 5> kMap = { 0, 1, 2, 7, 6 };
            return static_cast<Sample>(kMap[static_cast<std::size_t>(std::clamp(static_cast<int>(std::llround(v)), 0, 4))]);
        }
        case ValueTransform::ArpTempoChoice: {
            constexpr std::array<int, 12> kMap = { 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8 };
            return static_cast<Sample>(kMap[static_cast<std::size_t>(std::clamp(static_cast<int>(std::llround(v)), 0, 11))]);
        }
        case ValueTransform::DistTypeChoice: {
            constexpr std::array<int, 9> kMap = { 1, 3, 4, 4, 0, 0, 7, 5, 5 };
            return static_cast<Sample>(kMap[static_cast<std::size_t>(std::clamp(static_cast<int>(std::llround(v)), 0, 8))]);
        }
        case ValueTransform::DelayTypeChoice: {
            constexpr std::array<int, 4> kMap = { 0, 2, 5, 0 };
            return static_cast<Sample>(kMap[static_cast<std::size_t>(std::clamp(static_cast<int>(std::llround(v)), 0, 3))]);
        }
        case ValueTransform::ReverbTypeChoice: {
            constexpr std::array<int, 4> kMap = { 0, 1, 0, 2 };
            return static_cast<Sample>(kMap[static_cast<std::size_t>(std::clamp(static_cast<int>(std::llround(v)), 0, 3))]);
        }
        case ValueTransform::SquareGain:
            return static_cast<Sample>(v * v);
        case ValueTransform::AbsFeedback:
            return static_cast<Sample>(std::min(0.95, std::abs(v)));
        case ValueTransform::ClampEnvTime:
            return static_cast<Sample>(std::max(0.001, v));
        case ValueTransform::Direct:
        default:
            return static_cast<Sample>(v);
    }
}
using PId = params::ParamId;
using VT  = ValueTransform;

inline constexpr ParamMapEntry kParamMap[] = {
    { "osc_1_waveform",          PId::Osc1Shape,            VT::OscWaveChoice,       11.0 },
    { "osc_1_transpose",         PId::Osc1PitchSemis,       VT::Direct,              96.0 },
    { "osc_1_tune",              PId::Osc1PitchCents,       VT::Direct,              2.0 },
    { "osc_1_phase_offset",      PId::Osc1PhaseOffset,      VT::DegreesToNormPhase,  360.0 },
    { "osc_1_phase_stretch",     PId::Osc1PhaseStretch,     VT::HelmStretchToShield, 0.98 },
    { "osc_1_bend",              PId::Osc1Bend,             VT::Direct,              2.0 },
    { "osc_1_fold_amount",       PId::Osc1Fold,             VT::HelmFoldToShield,    1.0 },
    { "osc_1_fold_threshold",    PId::Osc1FoldOffset,       VT::Direct,              0.95 },
    { "osc_1_volume",            PId::Osc1Level,            VT::SquareGain,          1.0 },
    { "osc_1_unison_voices",     PId::Osc1UnisonVoices,     VT::Direct,              14.0 },
    { "osc_1_unison_detune",     PId::Osc1UnisonDetune,     VT::PercentToNorm,       100.0 },
    { "unison_1_harmonize",      PId::Osc1UnisonHarmonize,  VT::Direct,              1.0 },
    { "osc_feedback_amount",     PId::Osc1FeedbackAmount,   VT::Direct,              2.0 },
    { "osc_feedback_transpose",  PId::Osc1FeedbackTranspose,VT::Direct,              48.0 },
    { "osc_feedback_tune",       PId::Osc1FeedbackTune,     VT::Direct,              2.0 },

    { "osc_2_waveform",          PId::Osc2Shape,            VT::OscWaveChoice,       11.0 },
    { "osc_2_transpose",         PId::Osc2PitchSemis,       VT::Direct,              96.0 },
    { "osc_2_tune",              PId::Osc2PitchCents,       VT::Direct,              2.0 },
    { "osc_2_phase_offset",      PId::Osc2PhaseOffset,      VT::DegreesToNormPhase,  360.0 },
    { "osc_2_phase_stretch",     PId::Osc2PhaseStretch,     VT::HelmStretchToShield, 0.98 },
    { "osc_2_bend",              PId::Osc2Bend,             VT::Direct,              2.0 },
    { "osc_2_fold_amount",       PId::Osc2Fold,             VT::HelmFoldToShield,    1.0 },
    { "osc_2_fold_threshold",    PId::Osc2FoldOffset,       VT::Direct,              0.95 },
    { "osc_2_volume",            PId::Osc2Level,            VT::SquareGain,          1.0 },
    { "osc_2_unison_voices",     PId::Osc2UnisonVoices,     VT::Direct,              14.0 },
    { "osc_2_unison_detune",     PId::Osc2UnisonDetune,     VT::PercentToNorm,       100.0 },
    { "unison_2_harmonize",      PId::Osc2UnisonHarmonize,  VT::Direct,              1.0 },
    { "osc_2_feedback_amount",   PId::Osc2FeedbackAmount,   VT::Direct,              2.0 },
    { "osc_2_feedback_transpose",PId::Osc2FeedbackTranspose,VT::Direct,              48.0 },
    { "osc_2_feedback_tune",     PId::Osc2FeedbackTune,     VT::Direct,              2.0 },

    { "sub_waveform",            PId::SubShape,             VT::OscWaveChoice,       11.0 },
    { "sub_phase_offset",        PId::SubPhaseOffset,       VT::DegreesToNormPhase,  360.0 },
    { "sub_phase_stretch",       PId::SubPhaseStretch,      VT::HelmStretchToShield, 0.98 },
    { "sub_bend",                PId::SubBend,              VT::Direct,              2.0 },
    { "sub_fold_amount",         PId::SubFold,              VT::HelmFoldToShield,    1.0 },
    { "sub_fold_threshold",      PId::SubFoldOffset,        VT::Direct,              0.95 },
    { "sub_octave",              PId::SubOctaveDown,        VT::Direct,              1.0 },
    { "sub_volume",              PId::SubLevel,             VT::SquareGain,          1.0 },
    { "sub_noise_feedback_amount",    PId::SubFeedbackAmount,    VT::Direct,         2.0 },
    { "sub_noise_feedback_transpose", PId::SubFeedbackTranspose, VT::Direct,         48.0 },
    { "sub_noise_feedback_tune",      PId::SubFeedbackTune,      VT::Direct,         2.0 },

    { "noise_color",             PId::NoiseColor,           VT::UnipolarToBipolar,   1.0 },
    { "noise_rate",              PId::NoiseRate,            VT::NoiseRateToHz,       1.0 },
    { "noise_density",           PId::NoiseDensity,         VT::Direct,              1.0 },
    { "noise_resonance",         PId::NoiseResonance,       VT::Direct,              1.0 },
    { "noise_drive",             PId::NoiseDrive,           VT::NoiseDriveToGain,    1.0 },
    { "noise_volume",            PId::NoiseLevel,           VT::SquareGain,          1.0 },

    { "FM_amount",               PId::OscModFmDepth,        VT::Direct,              1.0 },
    { "ring_modulation",         PId::OscModAmpMix,         VT::Direct,              1.0 },

    { "filter_on",               PId::Filter1Enabled,       VT::Direct,              1.0 },
    { "cutoff",                  PId::Filter1Cutoff,        VT::MidiSemitoneToHz,    99.0 },
    { "resonance",               PId::Filter1Resonance,     VT::Direct,              1.0 },
    { "filter_drive",            PId::Filter1Drive,         VT::DbToGain10,          32.0 },
    { "filter_blend",            PId::Filter1Morph,         VT::Direct,              2.0 },
    { "keytrack",                PId::Filter1KeyTrack,      VT::Direct,              2.0 },
    { "fil_env_depth",           PId::Filter1EnvAmount,     VT::Direct,              256.0 },

    { "formant_on",              PId::FormantEnabled,       VT::Direct,              1.0 },
    { "formant_x",               PId::FormantX,             VT::Direct,              1.0 },
    { "formant_y",               PId::FormantY,             VT::Direct,              1.0 },
    { "formant_shift",           PId::FormantShift,         VT::Direct,              24.0 },
    { "formant_resonance",       PId::FormantResonance,     VT::FormantResToNorm,    1.5 },
    { "amp_attack",              PId::Env1Attack,           VT::ClampEnvTime,        4.0 },
    { "amp_hold",                PId::Env1Hold,             VT::Direct,              4.0 },
    { "amp_decay",               PId::Env1Decay,            VT::ClampEnvTime,        4.0 },
    { "amp_sustain",             PId::Env1Sustain,          VT::Direct,              1.0 },
    { "amp_release",             PId::Env1Release,          VT::ClampEnvTime,        4.0 },

    { "fil_attack",              PId::Env2Attack,           VT::ClampEnvTime,        4.0 },
    { "fil_hold",                PId::Env2Hold,             VT::Direct,              4.0 },
    { "fil_decay",               PId::Env2Decay,            VT::ClampEnvTime,        4.0 },
    { "fil_sustain",             PId::Env2Sustain,          VT::Direct,              1.0 },
    { "fil_release",             PId::Env2Release,          VT::ClampEnvTime,        4.0 },

    { "mod_delay",               PId::Env3Delay,            VT::Direct,              4.0 },
    { "mod_attack",              PId::Env3Attack,           VT::ClampEnvTime,        4.0 },
    { "mod_hold",                PId::Env3Hold,             VT::Direct,              4.0 },
    { "mod_decay",               PId::Env3Decay,            VT::ClampEnvTime,        4.0 },
    { "mod_sustain",             PId::Env3Sustain,          VT::Direct,              1.0 },
    { "mod_release",             PId::Env3Release,          VT::ClampEnvTime,        4.0 },

    { "mod_2_delay",             PId::Env4Delay,            VT::Direct,              4.0 },
    { "mod_2_attack",            PId::Env4Attack,           VT::ClampEnvTime,        4.0 },
    { "mod_2_hold",              PId::Env4Hold,             VT::Direct,              4.0 },
    { "mod_2_decay",             PId::Env4Decay,            VT::ClampEnvTime,        4.0 },
    { "mod_2_sustain",           PId::Env4Sustain,          VT::Direct,              1.0 },
    { "mod_2_release",           PId::Env4Release,          VT::ClampEnvTime,        4.0 },

    { "mod_3_delay",             PId::Env5Delay,            VT::Direct,              4.0 },
    { "mod_3_attack",            PId::Env5Attack,           VT::ClampEnvTime,        4.0 },
    { "mod_3_hold",              PId::Env5Hold,             VT::Direct,              4.0 },
    { "mod_3_decay",             PId::Env5Decay,            VT::ClampEnvTime,        4.0 },
    { "mod_3_sustain",           PId::Env5Sustain,          VT::Direct,              1.0 },
    { "mod_3_release",           PId::Env5Release,          VT::ClampEnvTime,        4.0 },

    { "mod_4_delay",             PId::Env6Delay,            VT::Direct,              4.0 },
    { "mod_4_attack",            PId::Env6Attack,           VT::ClampEnvTime,        4.0 },
    { "mod_4_hold",              PId::Env6Hold,             VT::Direct,              4.0 },
    { "mod_4_decay",             PId::Env6Decay,            VT::ClampEnvTime,        4.0 },
    { "mod_4_sustain",           PId::Env6Sustain,          VT::Direct,              1.0 },
    { "mod_4_release",           PId::Env6Release,          VT::ClampEnvTime,        4.0 },

    { "stereo_width",            PId::SpatialWidth,         VT::Direct,              1.0 },
    { "volume",                  PId::MasterGain,           VT::SquareGain,          1.4143 },
    { "arp_on",                  PId::ArpEnabled,           VT::Direct,              1.0 },
    { "arp_pattern",             PId::ArpPattern,           VT::ArpPatternChoice,    4.0 },
    { "arp_tempo",               PId::ArpDivision,          VT::ArpTempoChoice,      11.0 },
    { "arp_octaves",             PId::ArpOctaves,           VT::Direct,              3.0 },
    { "arp_gate",                PId::ArpGate,              VT::Direct,              1.0 },

    { "distortion_on",           PId::FxDistEnabled,        VT::Direct,              1.0 },
    { "distortion_type",         PId::FxDistMode,           VT::DistTypeChoice,      8.0 },
    { "distortion_drive",        PId::FxDistDrive,          VT::DbToGain20,          60.0 },
    { "distortion_tone",         PId::FxDistTone,           VT::InvertToneToHz,      1.0 },
    { "distortion_mix",          PId::FxDistMix,            VT::Direct,              1.0 },

    { "chorus_on",               PId::FxChorusEnabled,      VT::Direct,              1.0 },
    { "chorus_rate",             PId::FxChorusRate,         VT::Direct,              9.95 },
    { "chorus_depth",            PId::FxChorusDepth,        VT::Direct,              1.0 },
    { "chorus_feedback",         PId::FxChorusFeedback,     VT::Direct,              1.9 },
    { "chorus_mix",              PId::FxChorusMix,          VT::Direct,              1.0 },
    { "chorus_stereo_width",     PId::FxChorusSpread,       VT::Direct,              1.0 },

    { "delay_on",                PId::FxDelayEnabled,       VT::Direct,              1.0 },
    { "delay_type",              PId::FxDelayMode,          VT::DelayTypeChoice,     3.0 },
    { "delay_frequency",         PId::FxDelayTimeMs,        VT::Exp2PeriodToMs,      7.0 },
    { "delay_feedback",          PId::FxDelayFeedback,      VT::AbsFeedback,         2.0 },
    { "delay_lp_cutoff",         PId::FxDelayTone,          VT::Exp2Hz,              9.9658 },
    { "delay_dry_wet",           PId::FxDelayMix,           VT::Direct,              1.0 },

    { "reverb_on",               PId::FxReverbEnabled,      VT::Direct,              1.0 },
    { "reverb_type",             PId::FxReverbMode,         VT::ReverbTypeChoice,    3.0 },
    { "reverb_feedback",         PId::FxReverbSize,         VT::ReverbFbToSize,      2.0 },
    { "reverb_damping",          PId::FxReverbDamping,      VT::Direct,              1.0 },
    { "reverb_stereo_width",     PId::FxReverbWidth,        VT::Direct,              1.0 },
    { "reverb_dry_wet",          PId::FxReverbMix,          VT::Direct,              1.0 },

    { "limiter_on",              PId::FxLimiterEnabled,     VT::Direct,              1.0 },
    { "limiter_ceiling",         PId::FxLimiterCeiling,     VT::Direct,              12.0 },
    { "limiter_release",         PId::FxLimiterRelease,     VT::MsToSec,             495.0 }
};

struct LfoFieldMap {
    std::string_view suffix;
    params::LfoField field;
    ValueTransform transform;
    double span;
};

inline constexpr std::array<LfoFieldMap, 11> kLfoFieldMap = {{
    { "_waveform",      params::LfoField::Shape,        VT::LfoWaveChoice,       13.0 },
    { "_frequency",     params::LfoField::Rate,         VT::Exp2Hz,              13.0 },
    { "_amplitude",     params::LfoField::Depth,        VT::Direct,              2.0 },
    { "_phase_offset",  params::LfoField::PhaseOffset,  VT::DegreesToNormPhase,  360.0 },
    { "_phase_stretch", params::LfoField::PhaseStretch, VT::HelmStretchToShield, 0.98 },
    { "_bend",          params::LfoField::Bend,         VT::Direct,              2.0 },
    { "_fold_amount",   params::LfoField::Fold,         VT::HelmFoldToShield,    1.0 },
    { "_fold_threshold",params::LfoField::FoldOffset,   VT::Direct,              0.95 },
    { "_sync",          params::LfoField::RateMode,     VT::LfoSyncChoice,       3.0 },
    { "_tempo",         params::LfoField::Division,     VT::LfoTempoChoice,      13.0 },
    { "_retrigger",     params::LfoField::TriggerMode,  VT::Direct,              2.0 }
}};

struct ModSourceAlias {
    std::string_view helmSource;
    mod::ModSource shieldSource;
    std::string_view shieldKey;
};

inline constexpr std::array<ModSourceAlias, 22> kModSourceAliases = {{
    { "amp_envelope",       mod::ModSource::Env1,              "env1" },
    { "fil_envelope",       mod::ModSource::Env2,              "env2" },
    { "mod_envelope",       mod::ModSource::Env3,              "env3" },
    { "mod_envelope_2",     mod::ModSource::Env4,              "env4" },
    { "mod_envelope_3",     mod::ModSource::Env5,              "env5" },
    { "mod_envelope_4",     mod::ModSource::Env6,              "env6" },
    { "mono_lfo_1",         mod::ModSource::Lfo1,              "lfo1" },
    { "mono_lfo_2",         mod::ModSource::Lfo2,              "lfo2" },
    { "mono_lfo_3",         mod::ModSource::Lfo3,              "lfo3" },
    { "mono_lfo_4",         mod::ModSource::Lfo4,              "lfo4" },
    { "mono_lfo_5",         mod::ModSource::Lfo5,              "lfo5" },
    { "mono_lfo_6",         mod::ModSource::Lfo6,              "lfo6" },
    { "poly_lfo",           mod::ModSource::PolyLfo1,          "plfo1" },
    { "poly_lfo_1",         mod::ModSource::PolyLfo1,          "plfo1" },
    { "poly_lfo_2",         mod::ModSource::PolyLfo2,          "plfo2" },
    { "velocity",           mod::ModSource::Velocity,          "velocity" },
    { "mod_wheel",          mod::ModSource::ModWheel,          "mod_wheel" },
    { "pitch_wheel",        mod::ModSource::PitchWheel,        "pitch_wheel" },
    { "aftertouch",         mod::ModSource::ChannelAftertouch, "channel_aftertouch" },
    { "channel_aftertouch", mod::ModSource::ChannelAftertouch, "channel_aftertouch" },
    { "poly_aftertouch",    mod::ModSource::PolyAftertouch,    "poly_aftertouch" },
    { "note",               mod::ModSource::Note,              "note" }
}};

const ModSourceAlias* resolveModSource(std::string_view helmSrc) noexcept {
    for (const auto& entry : kModSourceAliases) {
        if (entry.helmSource == helmSrc) return &entry;
    }
    return nullptr;
}

std::string normalizeLegacyControlKey(std::string_view key) {
    if (key.rfind("poly_lfo_", 0) == 0
        && key.rfind("poly_lfo_1_", 0) != 0
        && key.rfind("poly_lfo_2_", 0) != 0) {
        return std::string("poly_lfo_1_") + std::string(key.substr(9));
    }
    return std::string(key);
}

} // namespace

std::optional<PresetMetadata> HelmBoyImporter::readMetadataOnly(std::string_view jsonText) {
    const json root = json::parse(jsonText, nullptr, false);
    if (root.is_discarded() || !root.is_object()) return std::nullopt;
    if (!root.contains("settings") && !root.contains("synth_version")) return std::nullopt;
    return extractHelmBoyMetadata(root);
}
std::optional<HelmBoyImportResult> HelmBoyImporter::importFromJson(
    std::string_view jsonText,
    params::ParameterStore& store,
    mod::ModulationRoutingTable* modTable) {

    const json root = json::parse(jsonText, nullptr, false);
    if (root.is_discarded() || !root.is_object()) return std::nullopt;

    HelmBoyImportResult result{};
    result.document.meta = extractHelmBoyMetadata(root);
    const std::string version = root.value("synth_version", std::string("0.4.1"));
    result.report.sourceVersion = version;

    const json* settings = nullptr;
    if (compareVersionStrings(version, "0.4.1") <= 0) {
        settings = &root;
    } else if (root.contains("settings") && root["settings"].is_object()) {
        settings = &root["settings"];
    } else {
        return std::nullopt;
    }

    auto stagedValues = store.defaultValues();
    stagedValues[static_cast<std::size_t>(PId::UiTheme)] = store.getBaseValue(PId::UiTheme);
    stagedValues[static_cast<std::size_t>(PId::MasterBpm)] = store.getBaseValue(PId::MasterBpm);

    std::unordered_map<std::string, const ParamMapEntry*> lookup;
    lookup.reserve(std::size(kParamMap) + 80);
    for (const auto& entry : kParamMap) {
        lookup.emplace(std::string(entry.helmKey), &entry);
    }

    std::vector<ParamMapEntry> dynamicLfoEntries;
    dynamicLfoEntries.reserve(8 * kLfoFieldMap.size());
    static constexpr std::array<std::string_view, 8> kHelmLfoPrefixes = {
        "mono_lfo_1", "mono_lfo_2", "mono_lfo_3", "mono_lfo_4",
        "mono_lfo_5", "mono_lfo_6", "poly_lfo_1", "poly_lfo_2"
    };
    for (std::size_t lfoIdx = 0; lfoIdx < 8; ++lfoIdx) {
        for (const auto& f : kLfoFieldMap) {
            std::string fullKey(kHelmLfoPrefixes[lfoIdx]);
            fullKey += f.suffix;
            dynamicLfoEntries.push_back(ParamMapEntry{
                fullKey, params::lfoParamId(lfoIdx, f.field), f.transform, f.span
            });
            lookup.emplace(std::move(fullKey), &dynamicLfoEntries.back());
        }
    }

    const int lfoTempoVer = settings->value("lfo_tempo_index_version", 0);
    for (const auto& [rawKey, val] : settings->items()) {
        if (!val.is_number()) continue;
        const std::string key = normalizeLegacyControlKey(rawKey);
        double num = val.get<double>();
        if (!std::isfinite(num)) continue;

        if (lfoTempoVer < 2 && key.ends_with("_tempo")
            && (key.starts_with("mono_lfo_") || key.starts_with("poly_lfo_"))) {
            num = std::clamp(num, 0.0, 11.0) + 1.0;
        }

        const auto it = lookup.find(key);
        if (it == lookup.end()) continue;

        const auto* entry = it->second;
        const auto idx = static_cast<std::size_t>(entry->shieldId);
        const auto& meta = store.getMeta(entry->shieldId);
        const Sample converted = applyTransform(entry->transform, num);
        stagedValues[idx] = std::isfinite(converted)
            ? std::clamp(converted, meta.minValue, meta.maxValue)
            : meta.defaultValue;
        ++result.report.mappedParameters;
    }
    if (settings->contains("filter_style") && (*settings)["filter_style"].is_number()) {
        const int style = static_cast<int>(std::llround((*settings)["filter_style"].get<double>()));
        if (style == 1)      stagedValues[static_cast<std::size_t>(PId::Filter1Slope)] = 2.0f;
        else if (style == 3) stagedValues[static_cast<std::size_t>(PId::Filter1Type)] = 1.0f;
        else if (style == 4) stagedValues[static_cast<std::size_t>(PId::Filter1Type)] = 5.0f;
    }

    const int arpSync = static_cast<int>(std::llround(settings->value("arp_sync", 1.0)));
    if (arpSync == 2)      stagedValues[static_cast<std::size_t>(PId::ArpModifier)] = 1.0f; // Dotted
    else if (arpSync == 3) stagedValues[static_cast<std::size_t>(PId::ArpModifier)] = 2.0f; // Triplet

    const int delaySync = static_cast<int>(std::llround(settings->value("delay_sync", 1.0)));
    stagedValues[static_cast<std::size_t>(PId::FxDelaySync)] = (delaySync >= 1) ? 1.0f : 0.0f;
    if (delaySync >= 1 && settings->contains("delay_tempo") && (*settings)["delay_tempo"].is_number()) {
        // helmBoy: 32/1(0)..1/64(11) -> Shield DelayDivision: 4beats(0), 2(1), 1.5(2), 1(3), 0.75(4), 0.5(5), 0.33(6), 0.25(7), 0.125(8)
        constexpr std::array<int, 12> kDelayDivStraight = { 0, 0, 0, 0, 1, 3, 5, 7, 8, 8, 8, 8 };
        constexpr std::array<int, 12> kDelayDivDotted   = { 0, 0, 0, 0, 0, 2, 4, 7, 8, 8, 8, 8 };
        constexpr std::array<int, 12> kDelayDivTriplet  = { 0, 0, 0, 0, 1, 3, 6, 7, 8, 8, 8, 8 };
        const int tIdx = std::clamp(static_cast<int>(std::llround((*settings)["delay_tempo"].get<double>())), 0, 11);
        const int div = (delaySync == 2) ? kDelayDivDotted[tIdx]
                      : (delaySync == 3) ? kDelayDivTriplet[tIdx]
                                         : kDelayDivStraight[tIdx];
        stagedValues[static_cast<std::size_t>(PId::FxDelayDivision)] = static_cast<float>(div);
    }

    if (settings->value("delay_ping_pong", 0.0) >= 0.5) {
        stagedValues[static_cast<std::size_t>(PId::FxDelayMode)] = 1.0f;
    }
    if (settings->value("reverb_freeze_mode", 0.0) >= 0.5) {
        stagedValues[static_cast<std::size_t>(PId::FxReverbMode)] = 3.0f;
    }
    if (settings->value("osc_hard_sync", 0.0) >= 0.5) {
        stagedValues[static_cast<std::size_t>(PId::OscModSyncMode)] = 1.0f;
    }
    if (settings->value("legato", 0.0) >= 0.5) {
        stagedValues[static_cast<std::size_t>(PId::VoiceMode)] = 1.0f;
    }

    if (settings->contains("pitch_bend_range") && (*settings)["pitch_bend_range"].is_number()) {
        const double pb = (*settings)["pitch_bend_range"].get<double>();
        if (std::isfinite(pb)) {
            const Sample clampedPb = std::clamp(static_cast<Sample>(pb), -24.0f, 24.0f);
            stagedValues[static_cast<std::size_t>(PId::Osc1PitchBendRange)] = clampedPb;
            stagedValues[static_cast<std::size_t>(PId::Osc2PitchBendRange)] = clampedPb;
            stagedValues[static_cast<std::size_t>(PId::SubPitchBendRange)]  = clampedPb;
            ++result.report.mappedParameters;
        }
    }

    if (settings->contains("cross_modulation") && (*settings)["cross_modulation"].is_number()) {
        const double xmod = (*settings)["cross_modulation"].get<double>();
        if (std::isfinite(xmod) && xmod > 1e-5) {
            const Sample fmDepth = stagedValues[static_cast<std::size_t>(PId::OscModFmDepth)];
            const Sample xDepth = std::clamp(static_cast<Sample>(xmod * 2.0), 0.0f, 1.0f);
            if (xDepth >= fmDepth) {
                stagedValues[static_cast<std::size_t>(PId::OscModFmMode)]  = 2.0f; // Cross Mod
                stagedValues[static_cast<std::size_t>(PId::OscModFmDepth)] = xDepth;
            }
            ++result.report.mappedParameters;
        }
    }

    std::array<mod::ModSlotState, mod::kMaxModulationSlots> stagedSlots{};
    std::size_t slotCount = 0;
    if (settings->contains("modulations") && (*settings)["modulations"].is_array()) {
        for (const auto& m : (*settings)["modulations"]) {
            if (!m.is_object()) continue;
            const std::string srcRaw = m.value("source", std::string{});
            const std::string dstRaw = normalizeLegacyControlKey(m.value("destination", std::string{}));
            const double rawAmount = m.value("amount", 0.0);
            if (!std::isfinite(rawAmount)) continue;

            const auto* srcAlias = resolveModSource(srcRaw);
            const auto dstIt = lookup.find(dstRaw);
            if (srcAlias == nullptr || dstIt == lookup.end()) {
                result.report.warnings.push_back("Ignored route: " + srcRaw + " -> " + dstRaw);
                continue;
            }

            double effectiveSpan = std::max(1e-6, dstIt->second->helmSpan);
            if (dstIt->second->shieldId == PId::Filter1Cutoff) {
                effectiveSpan = mod::isEnvSource(srcAlias->shieldSource)
                    ? static_cast<double>(mod::kFilterEnvelopeOctaves) * 12.0
                    : std::log2(20000.0 / 20.0) * 12.0;
            }

            const Sample normDepth = std::clamp(
                static_cast<Sample>(rawAmount / effectiveSpan),
                static_cast<Sample>(-1.0),
                static_cast<Sample>(1.0));

            const std::string dstStableKey(params::getStableKey(dstIt->second->shieldId));
            result.document.modulations.push_back(SerializedModRoute{
                std::string(srcAlias->shieldKey), dstStableKey, normDepth, true
            });

            if (slotCount < mod::kMaxModulationSlots) {
                stagedSlots[slotCount++] = mod::ModSlotState{
                    .source = srcAlias->shieldSource,
                    .destination = dstIt->second->shieldId,
                    .depth = normDepth,
                    .enabled = true
                };
            }
            ++result.report.mappedModulations;
        }
    }

    store.commitValues(stagedValues);
    if (modTable != nullptr) {
        modTable->clearAll();
        for (std::size_t i = 0; i < slotCount; ++i) {
            modTable->setSlot(i, stagedSlots[i]);
        }
    }

    return result;
}

} // namespace shield::presets
