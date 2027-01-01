// Fichier : src/UI/svg/IconNames.h (remplacement complet, lignes 1 à 35)
#pragma once
#include <array>

namespace shield::ui::svg {

inline constexpr auto kIconNames = std::to_array<const char*>({
    "bend", "fold", "fold_offset", "phase", "stretch", "edge_slew", "shape_param", "skew", "rectify",
    "transpose", "tune", "pitch_bend_range", "unison_voices", "unison_detune", "unison_harmonize",
    "cutoff", "resonance", "drive", "width", "theme_dark", "theme_light", "key_track",
    "env_delay", "env_attack", "env_hold", "env_decay", "env_sustain", "env_release",
    "bipolar", "one_shot", "volume", "pan", "formant", "arp", "cathedral", "bloom", "fuzz",
    "bbd_vintage", "diffusion", "punch_fet", "dist_tube", "dist_tape", "dist_diode",
    "dist_hard_clip", "dist_bitcrush", "fx_bias", "spread", "fx_tape_mod",
    "fx_low_cut", "fx_attack", "fx_stereo_link", "analog_drift", "icon_view",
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
    "limiter_transparent", "limiter_punch", "limiter_warm",
    "hertz_sync", "lfo_free", "lfo_retrigger", "lfo_tempo_sync",
    "midi_keyboard",
    "mod_amp", "mod_cross", "mod_linear_fm", "mod_phase", "mod_ring",
    "pitch", "source_osc2", "source_sub",
    "sync_hard", "sync_off", "sync_soft",
    "tempo_sync", "time_dotted", "time_seconds", "time_straight", "time_triplet",
    "unipolar"
});

} // namespace shield::ui::svg
