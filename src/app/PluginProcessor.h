#pragma once

#include "audio/AudioEngine.h"
#include "app/ParameterStoreAudioParameter.h"
#include "common/Simd.h"
#include "common/Types.h"
#include "midi/MidiCcMap.h"
#include "midi/MidiProcessor.h"
#include "modulation/ModulationTypes.h"
#include "parameters/ParameterStore.h"
#include "parameters/Snapshots.h"
#include "presets/PresetData.h"
#include "presets/PresetManager.h"
#include <array>
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>

namespace shield::app {

class ShieldAudioProcessor : public juce::AudioProcessor,
                             private params::ParameterStoreUiListener {
public:
    ShieldAudioProcessor();
    ~ShieldAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) noexcept override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Shield"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return currentPreset_.meta.name; }
    void changeProgramName(int, const juce::String& newName) override { currentPreset_.meta.name = newName.toStdString(); }

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    params::ParameterStore& parameterStore() noexcept { return parameterStore_; }
    const params::ParameterStore& parameterStore() const noexcept { return parameterStore_; }
    params::SnapshotChannel& snapshotChannel() noexcept { return snapshotChannel_; }
    juce::MidiKeyboardState& keyboardState() noexcept { return keyboardState_; }
    mod::ModulationRoutingTable& modulationTable() noexcept { return modRoutingTable_; }
    midi::MidiCcMap& midiCcMap() noexcept { return midiCcMap_; }
    bool isMpeAvailable() const noexcept { return midi::MidiProcessor::isMpeAvailable(parameterStore_); }
    void setMpeEnabled(bool enabled) noexcept { midiProcessor_.setMpeEnabled(enabled && isMpeAvailable()); }
    bool isMpeEnabled() const noexcept { return midiProcessor_.isMpeEnabled(); }

    presets::PresetManager& presetManager() noexcept { return presetManager_; }
    presets::PresetDocument& currentPreset() noexcept { return currentPreset_; }
    const presets::PresetDocument& currentPreset() const noexcept { return currentPreset_; }

    void notifyHostOfParameterStoreChange();
    bool hasHostTempo() const noexcept { return hasHostTempo_.load(std::memory_order_acquire); }

    void saveGlobalMidiMappings() const;
    void loadGlobalMidiMappings();

    bool useTextLabels() const noexcept { return useTextLabels_; }
    void setUseTextLabels(bool enabled) noexcept { useTextLabels_ = enabled; }
    bool showMidiKeyboard() const noexcept { return showMidiKeyboard_; }
    void setShowMidiKeyboard(bool visible) noexcept { showMidiKeyboard_ = visible; }
    int windowWidth() const noexcept { return windowWidth_; }
    int windowHeight() const noexcept { return windowHeight_; }
    void setWindowSize(int width, int height) noexcept {
        windowWidth_ = width;
        windowHeight_ = height;
    }
    void saveGlobalUiPreferences() const;
    void loadGlobalUiPreferences();

private:
    void parameterChangedFromUi(params::ParamId id) override;
    void parameterGestureStarted(params::ParamId id) override;
    void parameterGestureEnded(params::ParamId id) override;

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
    std::array<juce::AudioProcessorParameter*, params::kNumParameters> hostParameters_{};
    params::SnapshotChannel snapshotChannel_{};
    audio::AudioEngine audioEngine_{};
    presets::PresetDocument currentPreset_{};
    juce::MidiKeyboardState keyboardState_{};
    mod::ModulationRoutingTable modRoutingTable_{};
    midi::MidiCcMap midiCcMap_{};
    midi::MidiProcessor midiProcessor_{};
    presets::PresetManager presetManager_{};
    std::atomic<bool> hasHostTempo_{ false };
    bool useTextLabels_{ false };
    bool showMidiKeyboard_{ true };
    int windowWidth_{ 1800 };
    int windowHeight_{ 975 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ShieldAudioProcessor)
};

} // namespace shield::app
