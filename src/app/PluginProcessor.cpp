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
}

void ShieldAudioProcessor::releaseResources() {
    audioEngine_.reset();
}

bool ShieldAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void ShieldAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                        juce::MidiBuffer& midiMessages) noexcept {

    juce::ScopedNoDenormals noDenormals;

    const int totalSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (totalSamples <= 0 || numChannels < 2) {
        return;
    }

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

    // Découpage sample-accurate autour des événements MIDI
    for (const auto metadata : midiMessages) {
        const int eventPos = std::clamp(metadata.samplePosition, 0, totalSamples);

        while (currentSample < eventPos) {
            const std::size_t chunk = std::min<std::size_t>(
                kMaxBlockSize, static_cast<std::size_t>(eventPos - currentSample));

            audioEngine_.processBlock(parameterStore_,
                                      modRoutingTable_,
                                      transport,
                                      snapshotChannel_,
                                      alignedOutL_.data(),
                                      alignedOutR_.data(),
                                      chunk);

            std::memcpy(dawOutL + currentSample, alignedOutL_.data(), chunk * sizeof(float));
            std::memcpy(dawOutR + currentSample, alignedOutR_.data(), chunk * sizeof(float));
            currentSample += static_cast<int>(chunk);
        }

        const auto msg = metadata.getMessage();
        if (msg.isNoteOn()) {
            audioEngine_.noteOn(msg.getNoteNumber(), msg.getFloatVelocity(), parameterStore_);
        } else if (msg.isNoteOff()) {
            audioEngine_.noteOff(msg.getNoteNumber());
        } else if (msg.isAllNotesOff() || msg.isAllSoundOff()) {
            audioEngine_.reset();
        }
        else if (msg.isController() && msg.getControllerNumber() == 1) {
            audioEngine_.setModWheel(static_cast<Sample>(msg.getControllerValue()) / 127.0f);
        }
        else if (msg.isPitchWheel()) {
            // JUCE getPitchWheelValue() renvoie [0 .. 16383], centre = 8192
            const float normBipolar = (static_cast<float>(msg.getPitchWheelValue()) - 8192.0f) / 8192.0f;
            audioEngine_.setPitchWheel(normBipolar);
        } else if (msg.isChannelPressure()) {
            audioEngine_.setChannelAftertouch(static_cast<float>(msg.getChannelPressureValue()) / 127.0f);
        } else if (msg.isAftertouch()) {
            audioEngine_.setPolyAftertouch(msg.getNoteNumber(), static_cast<float>(msg.getAfterTouchValue()) / 127.0f);
        }
    }

    // Traitement du reste du bloc après le dernier événement MIDI
    while (currentSample < totalSamples) {
        const std::size_t chunk = std::min<std::size_t>(
            kMaxBlockSize, static_cast<std::size_t>(totalSamples - currentSample));

        audioEngine_.processBlock(parameterStore_,
                                  modRoutingTable_,
                                  transport,
                                  snapshotChannel_,
                                  alignedOutL_.data(),
                                  alignedOutR_.data(),
                                  chunk);

        std::memcpy(dawOutL + currentSample, alignedOutL_.data(), chunk * sizeof(float));
        std::memcpy(dawOutR + currentSample, alignedOutR_.data(), chunk * sizeof(float));
        currentSample += static_cast<int>(chunk);
    }

    // Nettoie d'éventuels canaux supplémentaires
    for (int ch = 2; ch < numChannels; ++ch) {
        buffer.clear(ch, 0, totalSamples);
    }
}

void ShieldAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    const std::string jsonStr = presets::PresetSerializer::serializeToJson(parameterStore_, currentPreset_, &modRoutingTable_);
    destData.replaceAll(jsonStr.data(), jsonStr.size());
}

void ShieldAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (data == nullptr || sizeInBytes <= 0) {
        return;
    }
    const std::string_view jsonView(static_cast<const char*>(data), static_cast<std::size_t>(sizeInBytes));
    if (auto loaded = presets::PresetSerializer::deserializeFromJson(jsonView, parameterStore_, &modRoutingTable_); loaded.has_value()) {
        currentPreset_ = std::move(loaded.value());
    }
}

juce::AudioProcessorEditor* ShieldAudioProcessor::createEditor() {
    return new ui::ShieldAudioProcessorEditor(*this);
}

} // namespace shield::app

// Point d'entrée requis par JUCE pour instancier le plugin
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new shield::app::ShieldAudioProcessor();
}
