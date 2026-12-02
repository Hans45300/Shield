#include "PluginEditor.h"

namespace shield
{

ShieldAudioProcessorEditor::ShieldAudioProcessorEditor (ShieldAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setSize (900, 600);

#if JUCE_DEBUG
    inspector.setVisible (true);
#endif
}

void ShieldAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff14161a));

    g.setColour (juce::Colours::white);
    g.setFont (24.0f);
    g.drawFittedText ("SHIELD", getLocalBounds(), juce::Justification::centred, 1);
}

void ShieldAudioProcessorEditor::resized()
{
}

} // namespace shield
