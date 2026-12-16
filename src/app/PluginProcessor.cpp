#include "app/PluginProcessor.h"
#include "presets/PresetSerializer.h"
#include "UI/editor/PluginEditor.h"
#include <algorithm>
#include <cstring>

namespace shield::app {

ShieldAudioProcessor::ShieldAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
}

void ShieldAudioProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/) {
    audioEngine_.prepare(static_cast<Sample>(sampleRate));
    midiProcessor_.reset(audioEngine_);
}

void ShieldAudioProcessor::releaseResources() {
    midiProcessor_.reset(audioEngine_);
}

bool ShieldAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void ShieldAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                        juce::MidiBuffer& midiMessages) noexcept {
    juce::ScopedNoDenormals noDenormals;

    const int totalSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (totalSamples <= 0 || numChannels < 2) return;

    mod::TransportInfo transport{};
    if (auto* currentPlayHead = getPlayHead()) {
        if (const auto pos = currentPlayHead->getPosition()) {
            if (const auto bpm = pos->getBpm()) transport.bpm = *bpm;
            if (const auto ppq = pos->getPpqPosition()) transport.ppqPosition = *ppq;
            transport.isPlaying = pos->getIsPlaying();
        }
    }
    keyboardState_.processNextMidiBuffer(midiMessages, 0, totalSamples, true);

    float* dawOutL = buffer.getWritePointer(0);
    float* dawOutR = buffer.getWritePointer(1);
    int currentSample = 0;

    for (const auto metadata : midiMessages) {
        const int eventPos = std::clamp(metadata.samplePosition, 0, totalSamples);
        while (currentSample < eventPos) {
            const std::size_t chunk = std::min<std::size_t>(kMaxBlockSize, static_cast<std::size_t>(eventPos - currentSample));
            audioEngine_.processBlock(parameterStore_, modRoutingTable_, transport, snapshotChannel_,
                                      alignedOutL_.data(), alignedOutR_.data(), chunk);
            std::memcpy(dawOutL + currentSample, alignedOutL_.data(), chunk * sizeof(float));
            std::memcpy(dawOutR + currentSample, alignedOutR_.data(), chunk * sizeof(float));
            currentSample += static_cast<int>(chunk);
        }

        midiProcessor_.processMessage(metadata.getMessage(), midiCcMap_, parameterStore_, audioEngine_);
    }

    while (currentSample < totalSamples) {
        const std::size_t chunk = std::min<std::size_t>(kMaxBlockSize, static_cast<std::size_t>(totalSamples - currentSample));
        audioEngine_.processBlock(parameterStore_, modRoutingTable_, transport, snapshotChannel_,
                                  alignedOutL_.data(), alignedOutR_.data(), chunk);
        std::memcpy(dawOutL + currentSample, alignedOutL_.data(), chunk * sizeof(float));
        std::memcpy(dawOutR + currentSample, alignedOutR_.data(), chunk * sizeof(float));
        currentSample += static_cast<int>(chunk);
    }

    for (int ch = 2; ch < numChannels; ++ch) buffer.clear(ch, 0, totalSamples);
}

void ShieldAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    const std::string jsonStr = presets::PresetSerializer::serializeToJson(parameterStore_, currentPreset_, &modRoutingTable_);
    destData.replaceAll(jsonStr.data(), jsonStr.size());
}

void ShieldAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (data == nullptr || sizeInBytes <= 0) return;
    const std::string_view jsonView(static_cast<const char*>(data), static_cast<std::size_t>(sizeInBytes));
    if (auto loaded = presets::PresetSerializer::deserializeFromJson(jsonView, parameterStore_, &modRoutingTable_); loaded.has_value()) {
        currentPreset_ = std::move(loaded.value());
    }
}

juce::AudioProcessorEditor* ShieldAudioProcessor::createEditor() {
    return new ui::ShieldAudioProcessorEditor(*this);
}

} // namespace shield::app

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new shield::app::ShieldAudioProcessor();
}
