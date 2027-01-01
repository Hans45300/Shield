#include "app/PluginProcessor.h"
#include "presets/MidiMapSerializer.h"
#include "presets/PresetSerializer.h"
#include "presets/UiPreferencesSerializer.h"
#include "UI/editor/PluginEditor.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace shield::app {

ShieldAudioProcessor::ShieldAudioProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
    parameterStore_.setUiListener(this);

    for (std::size_t i = 0; i < params::kNumParameters; ++i) {
        const auto id = static_cast<params::ParamId>(i);
        if (id == params::ParamId::UiTheme || id == params::ParamId::MasterBpm) {
            continue;
        }

        auto* parameter = new ParameterStoreAudioParameter(parameterStore_, id, i);
        addParameter(parameter);
        hostParameters_[i] = parameter;
        loadGlobalUiPreferences();
    }
}

ShieldAudioProcessor::~ShieldAudioProcessor() {
    parameterStore_.setUiListener(nullptr);
}

void ShieldAudioProcessor::parameterChangedFromUi(params::ParamId id) {
    if (auto* parameter = hostParameters_[static_cast<std::size_t>(id)]) {
        parameter->setValueNotifyingHost(
            parameterStore_.getNormalizedValue(id));
    }
}

void ShieldAudioProcessor::parameterGestureStarted(params::ParamId id) {
    if (auto* parameter = hostParameters_[static_cast<std::size_t>(id)]) {
        parameter->beginChangeGesture();
    }
}

void ShieldAudioProcessor::parameterGestureEnded(params::ParamId id) {
    if (auto* parameter = hostParameters_[static_cast<std::size_t>(id)]) {
        parameter->endChangeGesture();
    }
}

void ShieldAudioProcessor::notifyHostOfParameterStoreChange() {
    for (std::size_t i = 0; i < hostParameters_.size(); ++i) {
        if (auto* parameter = hostParameters_[i]) {
            parameter->setValueNotifyingHost(parameter->getValue());
        }
    }
}

void ShieldAudioProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/) {
    audioEngine_.prepare(static_cast<Sample>(sampleRate));
    setLatencySamples(audioEngine_.latencySamples());
    midiProcessor_.reset(audioEngine_);
}

void ShieldAudioProcessor::releaseResources() {
    midiProcessor_.reset(audioEngine_);
}

bool ShieldAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

double ShieldAudioProcessor::getTailLengthSeconds() const {
    double tailSeconds = std::max(
        0.0, static_cast<double>(
            parameterStore_.getBaseValue(params::ParamId::Env1Release)));

    if (parameterStore_.getBaseValue(params::ParamId::FxDelayEnabled) >= 0.5f) {
        tailSeconds += 4.0;
    }
    if (parameterStore_.getBaseValue(params::ParamId::FxChorusEnabled) >= 0.5f) {
        tailSeconds += 0.1;
    }
    if (parameterStore_.getBaseValue(params::ParamId::FxReverbEnabled) >= 0.5f) {
        tailSeconds += 8.0;
    }
    return tailSeconds;
}

void ShieldAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                        juce::MidiBuffer& midiMessages) noexcept {
    juce::ScopedNoDenormals noDenormals;

    const int totalSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (totalSamples <= 0 || numChannels < 2) return;

    mod::TransportInfo transport{};
    bool hostHasTempo = false;
    if (wrapperType != wrapperType_Standalone) {
        if (auto* currentPlayHead = getPlayHead()) {
            if (const auto pos = currentPlayHead->getPosition()) {
                if (const auto bpm = pos->getBpm(); bpm && *bpm > 0.0) {
                    transport.bpm = *bpm;
                    hostHasTempo = true;
                }
                if (const auto ppq = pos->getPpqPosition()) transport.ppqPosition = *ppq;
                transport.isPlaying = pos->getIsPlaying();
            }
        }
    }
    if (!hostHasTempo) {
        transport.bpm = static_cast<double>(parameterStore_.getBaseValue(params::ParamId::MasterBpm));
    }
    hasHostTempo_.store(hostHasTempo, std::memory_order_release);

    keyboardState_.processNextMidiBuffer(midiMessages, 0, totalSamples, true);

    float* dawOutL = buffer.getWritePointer(0);
    float* dawOutR = buffer.getWritePointer(1);
    int currentSample = 0;
    auto transportAtSample = [&](int sampleOffset) noexcept {
        mod::TransportInfo chunkTransport = transport;
        const double sampleRate = getSampleRate();
        if (chunkTransport.isPlaying
            && chunkTransport.bpm > 0.0
            && sampleRate > 0.0) {
            const double elapsedSeconds =
                static_cast<double>(sampleOffset) / sampleRate;
            chunkTransport.ppqPosition +=
                elapsedSeconds * (chunkTransport.bpm / 60.0);
        }
        return chunkTransport;
    };

    const bool mpeDisabled = !midiProcessor_.syncMpeMode(parameterStore_);

    for (const auto metadata : midiMessages) {
        const int eventPos = std::clamp(metadata.samplePosition, 0, totalSamples);
        while (currentSample < eventPos) {
            const std::size_t chunk = std::min<std::size_t>(kMaxBlockSize, static_cast<std::size_t>(eventPos - currentSample));
            audioEngine_.processBlock(parameterStore_, modRoutingTable_, transportAtSample(currentSample), snapshotChannel_,
                                      alignedOutL_.data(), alignedOutR_.data(), chunk, mpeDisabled, false);
            std::memcpy(dawOutL + currentSample, alignedOutL_.data(), chunk * sizeof(float));
            std::memcpy(dawOutR + currentSample, alignedOutR_.data(), chunk * sizeof(float));
            currentSample += static_cast<int>(chunk);
        }

        midiProcessor_.processMessage(metadata.getMessage(), midiCcMap_, parameterStore_, audioEngine_);
    }

    while (currentSample < totalSamples) {
        const std::size_t chunk = std::min<std::size_t>(kMaxBlockSize, static_cast<std::size_t>(totalSamples - currentSample));
        const bool isLastChunk = (currentSample + static_cast<int>(chunk) >= totalSamples);
        audioEngine_.processBlock(parameterStore_, modRoutingTable_, transportAtSample(currentSample), snapshotChannel_,
                                  alignedOutL_.data(), alignedOutR_.data(), chunk, mpeDisabled, isLastChunk);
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

void ShieldAudioProcessor::saveGlobalMidiMappings() const {
    presets::MidiMapSerializer::saveToFile(
        presets::MidiMapSerializer::getDefaultStoragePath(),
        midiCcMap_, parameterStore_);
}

void ShieldAudioProcessor::loadGlobalMidiMappings() {
    presets::MidiMapSerializer::loadFromFile(
        presets::MidiMapSerializer::getDefaultStoragePath(),
        midiCcMap_, parameterStore_);
}

void ShieldAudioProcessor::saveGlobalUiPreferences() const {
    presets::UiPreferencesData prefs{};
    prefs.themeIndex = static_cast<int>(std::lround(parameterStore_.getBaseValue(params::ParamId::UiTheme)));
    prefs.useTextLabels = useTextLabels_;
    prefs.showMidiKeyboard = showMidiKeyboard_;
    prefs.windowWidth = windowWidth_;
    prefs.windowHeight = windowHeight_;
    presets::UiPreferencesSerializer::saveToFile(
        presets::UiPreferencesSerializer::getDefaultStoragePath(), prefs);
}

void ShieldAudioProcessor::loadGlobalUiPreferences() {
    presets::UiPreferencesData prefs{};
    if (presets::UiPreferencesSerializer::loadFromFile(
            presets::UiPreferencesSerializer::getDefaultStoragePath(), prefs)) {
        parameterStore_.setBaseValueFromUi(params::ParamId::UiTheme, static_cast<float>(prefs.themeIndex));
        useTextLabels_ = prefs.useTextLabels;
        showMidiKeyboard_ = prefs.showMidiKeyboard;
        windowWidth_ = prefs.windowWidth;
        windowHeight_ = prefs.windowHeight;
    }
}

juce::AudioProcessorEditor* ShieldAudioProcessor::createEditor() {
    return new ui::ShieldAudioProcessorEditor(*this);
}

} // namespace shield::app

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new shield::app::ShieldAudioProcessor();
}
