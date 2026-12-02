#pragma once

#include "app/PluginProcessor.h"
#include <melatonin_inspector/melatonin_inspector.h>

namespace shield
{

class ShieldAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit ShieldAudioProcessorEditor (ShieldAudioProcessor& processor);
    ~ShieldAudioProcessorEditor() override = default;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    ShieldAudioProcessor& audioProcessor;

#if JUCE_DEBUG
    melatonin::Inspector inspector { *this, false };
#endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShieldAudioProcessorEditor)
};

} // namespace shield
