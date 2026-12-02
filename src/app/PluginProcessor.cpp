#include "PluginProcessor.h"
#include "ui/editor/PluginEditor.h"

namespace shield
{

ShieldAudioProcessor::ShieldAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

void ShieldAudioProcessor::prepareToPlay (double /*sampleRate*/, int /*samplesPerBlock*/)
{
    // Pre-allocate DSP resources and initialize Shape Engine here.
}

void ShieldAudioProcessor::releaseResources()
{
}

bool ShieldAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Support mono or stereo output only.
    const auto& mainOutput = layouts.getMainOutputChannelSet();
    return mainOutput == juce::AudioChannelSet::mono()
        || mainOutput == juce::AudioChannelSet::stereo();
}

void ShieldAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                         juce::MidiBuffer& /*midiMessages*/)
{
    // Prevent CPU spikes caused by subnormal floating-point numbers.
    juce::ScopedNoDenormals noDenormals;

    // Clear output buffer cleanly until DSP engine is wired.
    buffer.clear();
}

juce::AudioProcessorEditor* ShieldAudioProcessor::createEditor()
{
    return new ShieldAudioProcessorEditor (*this);
}

void ShieldAudioProcessor::getStateInformation (juce::MemoryBlock& /*destData*/)
{
}

void ShieldAudioProcessor::setStateInformation (const void* /*data*/, int /*sizeInBytes*/)
{
}

} // namespace shield

// JUCE plugin entry point (must remain in the global namespace)
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new shield::ShieldAudioProcessor();
}
