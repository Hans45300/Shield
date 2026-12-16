#pragma once

#include "common/Types.h"
#include "dsp/filters/CombFilter.h"
#include "dsp/filters/DiodeFilter.h"
#include "dsp/filters/FilterTypes.h"
#include "dsp/filters/LadderFilter.h"
#include "dsp/filters/SteinerParkerFilter.h"
#include "dsp/filters/SvfFilter.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>

namespace shield::dsp {

class MultiModeFilter {
public:
    void prepare(Sample sampleRate) noexcept {
        sampleRate_ = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        svf_.prepare(sampleRate_);
        ladder_.prepare(sampleRate_);
        diode_.prepare(sampleRate_);
        comb_.prepare(sampleRate_);
    }

    void reset() noexcept {
        svf_.reset();
        ladder_.reset();
        diode_.reset();
        comb_.reset();
    }

    void processBlock(FilterType type, Sample baseCutoffHz, Sample resonance, Sample drive,
                      const Sample* cutoffModHz, Sample* alignedBuffer, std::size_t numSamples,
                      FilterSlope slope = FilterSlope::Slope12dB,
                      Sample baseMorph = 0.0f, const Sample* morphMod = nullptr) noexcept {
        if (type != activeType_) {
            reset();
            activeType_ = type;
        }
        switch (type) {
            case FilterType::Ladder:
                ladder_.processBlock(baseCutoffHz, resonance, drive, cutoffModHz, alignedBuffer, numSamples, slope);
                break;
            case FilterType::Diode:
                diode_.processBlock(baseCutoffHz, resonance, drive, cutoffModHz, alignedBuffer, numSamples);
                break;
            case FilterType::SteinerParker:
                steiner_.processBlock(baseCutoffHz, resonance, drive, cutoffModHz, alignedBuffer, numSamples, baseMorph, morphMod);
                break;
            case FilterType::Comb:
                comb_.processBlock(baseCutoffHz, resonance, drive, cutoffModHz, alignedBuffer, numSamples, baseMorph, morphMod);
                break;
            case FilterType::SvfMorph:
            case FilterType::SvfNotch:
            default:
                svf_.processBlock(type, baseCutoffHz, resonance, drive, cutoffModHz, alignedBuffer, numSamples, slope, baseMorph, morphMod);
                break;
        }
    }

    static Sample evaluateSingleMagnitudeDb(FilterType type, FilterSlope slope, Sample cutoffHz,
                                            Sample resonance, Sample morph, Sample freqHz, Sample sr = 48000.0f) noexcept {
        Sample mag = 1.0f;
        if (type == FilterType::Ladder)             mag = LadderFilter::magnitudeAt(cutoffHz, resonance, slope, freqHz, sr);
        else if (type == FilterType::Diode)         mag = DiodeFilter::magnitudeAt(cutoffHz, resonance, freqHz, sr);
        else if (type == FilterType::SteinerParker) mag = SteinerParkerFilter::magnitudeAt(cutoffHz, resonance, morph, freqHz, sr);
        else if (type == FilterType::Comb)          mag = CombFilter::magnitudeAt(cutoffHz, resonance, morph, freqHz, sr);
        else                                        mag = SvfFilter::magnitudeAt(type, slope, cutoffHz, resonance, morph, freqHz, sr);
        return 20.0f * std::log10(std::max(1e-4f, mag));
    }

    static void evaluateMagnitudeResponse(FilterType type, Sample cutoffHz, Sample resonance,
                                          Sample sampleRate, std::span<Sample> outMagnitudes,
                                          FilterSlope slope = FilterSlope::Slope12dB, Sample morph = 0.0f) noexcept {
        const std::size_t count = outMagnitudes.size();
        if (count == 0) return;

        const Sample sr = (sampleRate > 0.0f) ? sampleRate : 48000.0f;
        const Sample logRatio = std::log2(20000.0f / 20.0f);
        for (std::size_t i = 0; i < count; ++i) {
            const Sample norm = (count > 1) ? static_cast<Sample>(i) / static_cast<Sample>(count - 1) : 0.0f;
            const Sample freq = 20.0f * std::exp2(norm * logRatio);
            const Sample db = evaluateSingleMagnitudeDb(type, slope, cutoffHz, resonance, morph, freq, sr);
            outMagnitudes[i] = std::pow(10.0f, db / 20.0f);
        }
    }

private:
    Sample sampleRate_{ 48000.0f };
    FilterType activeType_{ FilterType::SvfMorph };
    SteinerParkerFilter steiner_;
    SvfFilter svf_{};
    LadderFilter ladder_{};
    DiodeFilter diode_{};
    CombFilter comb_{};
};

} // namespace shield::dsp
