#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace shield
{

/**
 * Main audio processor for the Shield synthesizer.
 * Strictly separates real-time audio processing from UI and state management.
 */
class ShieldAudioProcessor final : public juce::AudioProcessor
{
public:
    ShieldAudioProcessor();
    ~ShieldAudioProcessor() override = default;

    // Lifecycle & Audio Configuration
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    // Real-Time Audio Callback (Never allocate or lock here)
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    // UI Creation
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    // Plugin Metadata
    const juce::String getName() const override { return "Shield"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    // Programs (Handled via JSON presets later)
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    // Host State Save/Restore
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShieldAudioProcessor)
};

} // namespace shield
