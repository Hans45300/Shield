#pragma once

#include "parameters/ParameterIds.h"
#include "parameters/ParameterStore.h"
#include <algorithm>
#include <cmath>
#include <juce_audio_processors/juce_audio_processors.h>

namespace shield::app {

class ParameterStoreAudioParameter final : public juce::RangedAudioParameter {
public:
    ParameterStoreAudioParameter(params::ParameterStore& store,
                                 params::ParamId id,
                                 std::size_t index)
        : juce::RangedAudioParameter(
              juce::ParameterID(
                  makeString(store.getMeta(id).stableKey),
                  static_cast<int>(index)),
              makeString(store.getMeta(id).displayName),
              juce::AudioProcessorParameterWithIDAttributes()
                  .withLabel(makeLabel(store.getMeta(id), id))
                  .withCategory(id == params::ParamId::MasterGain
                                    ? juce::AudioProcessorParameter::outputGain
                                    : juce::AudioProcessorParameter::genericParameter)),
          store_(store),
          id_(id),
          range_(makeRange(store_.getMeta(id_))) {}

    float getValue() const override {
        return range_.convertTo0to1(store_.getBaseValue(id_));
    }

    void setValue(float newValue) override {
        store_.setBaseValue(id_, range_.convertFrom0to1(newValue));
    }

    float getDefaultValue() const override {
        return range_.convertTo0to1(store_.getMeta(id_).defaultValue);
    }

    juce::String getName(int maximumStringLength) const override {
        return juce::String(name).substring(0, maximumStringLength);
    }

    const juce::NormalisableRange<float>& getNormalisableRange() const override {
        return range_;
    }

    int getNumSteps() const override {
        const auto& parameterMeta = store_.getMeta(id_);
        if (parameterMeta.displayMode == params::DisplayMode::Choice
            || parameterMeta.displayMode == params::DisplayMode::Toggle) {
            return std::max(2, static_cast<int>(
                std::round(parameterMeta.maxValue - parameterMeta.minValue)) + 1);
        }
        return juce::RangedAudioParameter::getNumSteps();
    }

    bool isDiscrete() const override {
        const auto mode = store_.getMeta(id_).displayMode;
        return mode == params::DisplayMode::Choice
            || mode == params::DisplayMode::Toggle;
    }

    bool isBoolean() const override {
        return store_.getMeta(id_).displayMode == params::DisplayMode::Toggle;
    }

    juce::String getText(float normalisedValue, int maximumStringLength) const override {
        const auto& parameterMeta = store_.getMeta(id_);
        const float value = range_.convertFrom0to1(normalisedValue);
        juce::String text;

        if (parameterMeta.displayMode == params::DisplayMode::Toggle) {
            text = value >= static_cast<float>(0.5) ? "On" : "Off";
        } else if (parameterMeta.displayMode == params::DisplayMode::Choice) {
            text = getChoiceText(id_, static_cast<int>(std::round(value)));
        } else if (parameterMeta.displayMode == params::DisplayMode::Percentage) {
            text = juce::String(value * static_cast<float>(100.0), 1);
        } else if (parameterMeta.displayMode == params::DisplayMode::Decibels) {
            text = juce::String(value, 1);
        } else if (parameterMeta.displayMode == params::DisplayMode::Semitones) {
            text = juce::String(value, 1);
        } else if (parameterMeta.displayMode == params::DisplayMode::Cents) {
            text = juce::String(value, 1);
        } else if (parameterMeta.displayMode == params::DisplayMode::FrequencyHz) {
            text = juce::String(value, 2);
        } else if (id_ == params::ParamId::FxDelayTimeMs
                   || isLfoOutputSlew(id_)) {
            text = juce::String(value, 2);
        } else {
            text = juce::String(value, 3);
        }

        return text.substring(0, maximumStringLength);
    }

    float getValueForText(const juce::String& text) const override {
        const auto& parameterMeta = store_.getMeta(id_);
        if (parameterMeta.displayMode == params::DisplayMode::Toggle) {
            const bool enabled = text.compareIgnoreCase("on") == 0
                              || text.compareIgnoreCase("true") == 0
                              || text.getIntValue() != 0;
            return range_.convertTo0to1(enabled ? static_cast<float>(1.0)
                                               : static_cast<float>(0.0));
        }
        if (parameterMeta.displayMode == params::DisplayMode::Choice) {
            const auto values = getAllValueStrings();
            for (int i = 0; i < values.size(); ++i) {
                if (values[i].compareIgnoreCase(text.trim()) == 0) {
                    return range_.convertTo0to1(
                        static_cast<float>(i) + parameterMeta.minValue);
                }
            }
        }

        float value = text.trim().getFloatValue();
        if (parameterMeta.displayMode == params::DisplayMode::Percentage) {
            value *= static_cast<float>(0.01);
        }
        return range_.convertTo0to1(value);
    }

    juce::StringArray getAllValueStrings() const override {
        const auto& parameterMeta = store_.getMeta(id_);
        juce::StringArray values;
        if (parameterMeta.displayMode == params::DisplayMode::Toggle) {
            values.add("Off");
            values.add("On");
            return values;
        }
        if (parameterMeta.displayMode != params::DisplayMode::Choice) {
            return values;
        }

        const int count = static_cast<int>(std::round(
                              parameterMeta.maxValue - parameterMeta.minValue)) + 1;
        for (int i = 0; i < count; ++i) {
            values.add(getChoiceText(
                id_, i + static_cast<int>(parameterMeta.minValue)));
        }
        return values;
    }

private:
    static juce::String makeString(std::string_view value) {
        return juce::String(value.data(), static_cast<int>(value.size()));
    }

    static juce::String makeLabel(const params::ParameterMeta& parameterMeta,
                                  params::ParamId id) {
        if (isLfoOutputSlew(id)) {
            return "ms";
        }
        switch (parameterMeta.displayMode) {
            case params::DisplayMode::Percentage:  return "%";
            case params::DisplayMode::FrequencyHz: return "Hz";
            case params::DisplayMode::TimeMs:
                return id == params::ParamId::FxDelayTimeMs ? "ms" : "s";
            case params::DisplayMode::TimeSec:     return "s";
            case params::DisplayMode::Semitones:   return "st";
            case params::DisplayMode::Cents:       return "ct";
            case params::DisplayMode::Decibels:    return "dB";
            default:                               return {};
        }
    }

    static bool isLfoOutputSlew(params::ParamId id) noexcept {
        return isLfoField(id, params::LfoField::OutputSlew);
    }

    static bool isLfoField(params::ParamId id, params::LfoField field) noexcept {
        const auto raw = static_cast<std::uint16_t>(id);
        const auto begin = static_cast<std::uint16_t>(params::ParamId::Lfo1Shape);
        const auto end = static_cast<std::uint16_t>(params::ParamId::PolyLfo2OutputSlew);
        if (raw < begin || raw > end) {
            return false;
        }
        const auto offset = static_cast<std::uint16_t>(
            raw - static_cast<std::uint16_t>(params::ParamId::Lfo1Shape));
        return (offset % params::kParamsPerLfo)
            == static_cast<std::uint16_t>(field);
    }

    static juce::String getChoiceText(params::ParamId id, int index) {
        static constexpr const char* shapeNames[] = {
            "Sine", "Triangle", "Saw", "Square", "Saw-Triangle",
            "Supersaw", "Half-Sine", "Trapezoid", "Sharkfin", "Stepped",
            "Pulse-Triangle", "Octave Sine", "Formant Sync"
        };
        static constexpr const char* filterTypes[] = {
            "SVF Morph", "SVF Notch", "Ladder", "Diode",
            "Comb", "Steiner-Parker"
        };
        static constexpr const char* filterSlopes[] = {
            "12 dB/oct", "18 dB/oct", "24 dB/oct", "36 dB/oct"
        };
        static constexpr const char* lfoCategories[] = {
            "Wave", "Sample & Hold", "Sample & Glide",
            "Smooth Random", "Random Walk"
        };
        static constexpr const char* lfoTriggers[] = {
            "Free", "Retrigger", "Sync to Playhead"
        };
        static constexpr const char* rateModes[] = {
            "Hz", "Seconds", "Tempo Sync"
        };
        static constexpr const char* divisions[] = {
            "16 Bars", "8 Bars", "4 Bars", "2 Bars", "Whole", "Half",
            "Quarter", "8th", "16th", "32nd", "64th", "128th",
            "256th", "512th"
        };
        static constexpr const char* modifiers[] = {
            "Straight", "Dotted", "Triplet"
        };

        auto fromArray = [](const auto& values, int value) {
            const int count = static_cast<int>(
                sizeof(values) / sizeof(values[0]));
            return (value >= 0 && value < count)
                ? juce::String(values[static_cast<std::size_t>(value)])
                : juce::String(value);
        };

        if (id == params::ParamId::Osc1Shape
            || id == params::ParamId::Osc2Shape
            || id == params::ParamId::SubShape
            || isLfoField(id, params::LfoField::Shape)) {
            return fromArray(shapeNames, index);
        }
        if (id == params::ParamId::Osc1UnisonVoices
            || id == params::ParamId::Osc2UnisonVoices
            || id == params::ParamId::SubUnisonVoices) {
            return juce::String(index);
        }
        if (id == params::ParamId::Filter1Type) return fromArray(filterTypes, index);
        if (id == params::ParamId::Filter1Slope) return fromArray(filterSlopes, index);
        if (id == params::ParamId::VoiceMode) {
            static constexpr const char* modes[] = { "Poly", "Mono", "Legato" };
            return fromArray(modes, index);
        }
        if (id == params::ParamId::OscModSource) {
            static constexpr const char* sources[] = { "Osc 2", "Sub" };
            return fromArray(sources, index);
        }
        if (id == params::ParamId::OscModFmMode) {
            static constexpr const char* modes[] = { "Phase Mod", "Linear FM", "Cross Mod" };
            return fromArray(modes, index);
        }
        if (id == params::ParamId::OscModWarpMode) {
            static constexpr const char* modes[] = { "Bend", "Fold" };
            return fromArray(modes, index);
        }
        if (id == params::ParamId::OscModAmpMode) {
            static constexpr const char* modes[] = { "Ring", "AM" };
            return fromArray(modes, index);
        }
        if (id == params::ParamId::OscModSyncMode) {
            static constexpr const char* modes[] = { "Off", "Hard Sync", "Soft Sync" };
            return fromArray(modes, index);
        }
        if (id == params::ParamId::ArpPattern) {
            static constexpr const char* patterns[] = {
                "Up", "Down", "Up-Down", "Down-Up", "Converge", "Diverge", "Random", "As Played", "Chord"
            };
            return fromArray(patterns, index);
        }
        if (id == params::ParamId::ArpDivision) {
            static constexpr const char* arpDivs[] = {
                "4 Bars", "2 Bars", "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64"
            };
            return fromArray(arpDivs, index);
        }
        if (id == params::ParamId::ArpModifier) {
            return fromArray(modifiers, index);
        }
        if (id == params::ParamId::ArpVelocityMode) {
            static constexpr const char* velModes[] = {
                "As Played", "Accent", "Ramp Up", "Ramp Down"
            };
            return fromArray(velModes, index);
        }
        if (id == params::ParamId::FxDistMode) {
            static constexpr const char* modes[] = {
                "Tube", "Tape", "Diode", "Hard Clip", "Wavefold", "Bitcrush"
            };
            return fromArray(modes, index);
        }
        if (id == params::ParamId::FxChorusMode) {
            static constexpr const char* modes[] = {
                "2-Voice", "Ensemble 4-Voice", "Flanger", "Phaser 6-Stage", "Dimension", "Vibrato"
            };
            return fromArray(modes, index);
        }
        if (id == params::ParamId::FxDelayMode) {
            static constexpr const char* modes[] = {
                "Stereo", "Ping-Pong", "Tape", "Dual Poly 3:4", "Golden Ratio"
            };
            return fromArray(modes, index);
        }
        if (id == params::ParamId::FxDelayDivision) {
            static constexpr const char* delayDivs[] = {
                "1/1", "1/2", "1/4.", "1/4", "1/8.", "1/8", "1/8T", "1/16", "1/32"
            };
            return fromArray(delayDivs, index);
        }
        if (id == params::ParamId::FxReverbMode) {
            static constexpr const char* modes[] = {
                "Hall", "Plate", "Shimmer", "Freeze"
            };
            return fromArray(modes, index);
        }
        if (id == params::ParamId::FxCompMode) {
            static constexpr const char* modes[] = {
                "VCA Glue", "Opto Smooth", "Console Color"
            };
            return fromArray(modes, index);
        }
        if (id == params::ParamId::FxLimiterMode) {
            static constexpr const char* modes[] = {
                "Transparent", "Punch", "Warm Clip"
            };
            return fromArray(modes, index);
        }
        if (id == params::ParamId::FxRoutingOrder) {
            static constexpr const char* fxNames[] = { "Dist", "Chor", "Dly", "Rev", "Comp" };
            constexpr int kFact[] = { 24, 6, 2, 1, 1 };
            int pool[] = { 0, 1, 2, 3, 4 };
            int rem = (index >= 0 && index <= 119) ? index : 0;
            juce::String orderText;
            for (int i = 0; i < 5; ++i) {
                const int pick = rem / kFact[i];
                rem %= kFact[i];
                if (i > 0) orderText += " > ";
                orderText += fxNames[pool[pick]];
                for (int j = pick; j + 1 < 5 - i; ++j) pool[j] = pool[j + 1];
            }
            return orderText;
        }
        if (isLfoField(id, params::LfoField::Category)) return fromArray(lfoCategories, index);
        if (isLfoField(id, params::LfoField::TriggerMode)) return fromArray(lfoTriggers, index);
        if (isLfoField(id, params::LfoField::RateMode)) return fromArray(rateModes, index);
        if (isLfoField(id, params::LfoField::Division)) return fromArray(divisions, index);
        if (isLfoField(id, params::LfoField::Modifier)) return fromArray(modifiers, index);
        return juce::String(index);
    }

    static float intervalFor(const params::ParameterMeta& parameterMeta) {
        if (parameterMeta.displayMode == params::DisplayMode::Choice
            || parameterMeta.displayMode == params::DisplayMode::Toggle
            || parameterMeta.displayMode == params::DisplayMode::Semitones) {
            return static_cast<float>(1.0);
        }
        if (parameterMeta.displayMode == params::DisplayMode::Cents) {
            return static_cast<float>(0.5);
        }
        return static_cast<float>(0.0);
    }

    static juce::NormalisableRange<float> makeRange(
        const params::ParameterMeta& parameterMeta) {
        const float interval = intervalFor(parameterMeta);
        if (parameterMeta.curve != params::ParameterCurve::Logarithmic) {
            if (interval > static_cast<float>(0.0)) {
                return { parameterMeta.minValue, parameterMeta.maxValue, interval };
            }
            return { parameterMeta.minValue, parameterMeta.maxValue };
        }

        const float minimum = std::max(parameterMeta.minValue, static_cast<float>(1e-6));
        const float logMin = std::log(minimum);
        const float logRange = std::log(parameterMeta.maxValue) - logMin;

        return {
            parameterMeta.minValue,
            parameterMeta.maxValue,
            [logMin, logRange](float start, float end, float normalised) {
                const float value = std::exp(logMin + normalised * logRange);
                return std::clamp(value, start, end);
            },
            [logMin, logRange](float start, float end, float value) {
                const float clamped = std::clamp(value, start, end);
                return (std::log(clamped) - logMin) / logRange;
            },
            [interval](float start, float end, float value) {
                if (interval > static_cast<float>(0.0)) {
                    value = start + std::round(
                        (value - start) / interval) * interval;
                }
                return std::clamp(value, start, end);
            }
        };
    }

    params::ParameterStore& store_;
    params::ParamId id_;
    juce::NormalisableRange<float> range_;
};

} // namespace shield::app
