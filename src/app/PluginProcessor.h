#pragma once

#include "audio/AudioEngine.h"
#include "common/Simd.h"
#include "common/Types.h"
#include "modulation/ModulationTypes.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "presets/PresetData.h"
#include "presets/PresetManager.h"
#include <array>
#include <juce_audio_processors/juce_audio_processors.h>

namespace shield::app {

class ShieldAudioProcessor : public juce::AudioProcessor {
public:
    ShieldAudioProcessor();
    ~ShieldAudioProcessor() override = default;

    // --- Cycle de vie AudioProcessor JUCE ---
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) noexcept override;

    // --- Interface Graphique ---
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    // --- Identité Plugin ---
    const juce::String getName() const override { return "Shield"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    // --- Programmes & Persistance DAW (via PresetSerializer JSON) ---
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return currentPreset_.meta.name; }
    void changeProgramName(int, const juce::String& newName) override {
        currentPreset_.meta.name = newName.toStdString();
    }

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // --- Accès exposés à l'UI (Strictement Lock-Free / Snapshots) ---
    params::ParameterStore& parameterStore() noexcept { return parameterStore_; }
    const params::ParameterStore& parameterStore() const noexcept { return parameterStore_; }
    params::SnapshotChannel& snapshotChannel() noexcept { return snapshotChannel_; }
    juce::MidiKeyboardState& keyboardState() noexcept { return keyboardState_; }
    mod::ModulationRoutingTable& modulationTable() noexcept { return modRoutingTable_; }

    presets::PresetManager& presetManager() noexcept { return presetManager_; }
    presets::PresetDocument& currentPreset() noexcept { return currentPreset_; }
    const presets::PresetDocument& currentPreset() const noexcept { return currentPreset_; }


private:
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> alignedOutL_{};
    alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> alignedOutR_{};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

    params::ParameterStore parameterStore_{};
    params::SnapshotChannel snapshotChannel_{};
    audio::AudioEngine audioEngine_{};
    presets::PresetDocument currentPreset_{};
    juce::MidiKeyboardState keyboardState_{};
    mod::ModulationRoutingTable modRoutingTable_{};
    presets::PresetManager presetManager_{};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShieldAudioProcessor)
};

} // namespace shield::app
