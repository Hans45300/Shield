#pragma once
#include "UI/theme/ShieldIconFactory.h"
#include <array>

namespace shield::ui::svg {

inline constexpr auto kIconNames = std::to_array<const char*>({
    "bend", "fold", "fold_offset", "phase", "stretch", "slew", "shape_param", "skew", "rectify",
    "transpose", "tune", "pitch_bend", "unison_voices", "unison_detune", "unison_harmonize",
    "cutoff", "resonance", "drive", "width", "theme_dark", "theme_light", "key_track",
    "env_delay", "env_attack", "env_hold", "env_decay", "env_sustain", "env_release",
    "bipolar", "one_shot", "level", "pan", "formant", "arp", "cathedral", "bloom", "fuzz",
    "bbd_vintage", "diffusion", "punch_fet", "dist_tube", "dist_tape", "dist_diode",
    "dist_hard_clip", "dist_bitcrush", "fx_bias", "fx_stereo_spread", "fx_tape_mod",
    "fx_low_cut", "fx_attack", "fx_stereo_link", "osc_drift", "icon_view",
    "filter_routing_serial", "filter_routing_parallel", "filter_routing_split",
    "filter_slope_12", "filter_slope_18", "filter_slope_24", "filter_slope_36",
    "filter_type_morph", "filter_type_notch", "filter_type_ladder", "filter_type_diode",
    "filter_type_steiner", "filter_type_comb", "lfo_sample_and_hold", "lfo_sample_and_glide",
    "lfo_smooth_random", "lfo_random_walk", "lfo_chaos", "lfo_bernoulli_gate",
    "chorus_two_voice", "chorus_ensemble", "chorus_flanger", "chorus_phaser",
    "chorus_dimension", "chorus_vibrato",
    "delay_stereo", "delay_ping_pong", "delay_tape", "delay_dual", "delay_golden",
    "reverb_hall", "reverb_plate", "reverb_shimmer", "reverb_freeze",
    "comp_vca", "comp_opto", "comp_console",
    "limiter_transparent", "limiter_punch", "limiter_warm"
});
static_assert(kIconNames.size() == static_cast<std::size_t>(KnobIconType::LfoBernoulliGate) + 1);

} // namespace shield::ui::svg