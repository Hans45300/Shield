#include "ui/editor/PluginEditor.h"
#include "app/PluginProcessor.h"
#include "parameters/ParameterIds.h"

namespace shield::ui {

ShieldAudioProcessorEditor::ShieldAudioProcessorEditor(app::ShieldAudioProcessor& processor)
    : AudioProcessorEditor(&processor),
      processor_(processor),
      shapeSelector_(processor.parameterStore()),
      shapeView_(processor.parameterStore()),
      modulationBar_(processor.parameterStore(), processor.modulationTable()),
      midiKeyboard_(processor.keyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard) {
    setSize(880, 520);

    setLookAndFeel(&lookAndFeel_);

    shapeSelector_.onShapeChanged = [this] {
        shapeView_.repaint();
    };
    addAndMakeVisible(shapeSelector_);

    tooltipOverlay_.registerControl(shapeSelector_, ControlHelpInfo{
        .title = "Base Shape Selector",
        .valueProvider = [this] { return shapeSelector_.getHoveredOrSelectedName(); },
        .actionsHint = "Click: Select Shape | Mouse Wheel: Cycle"
    });

    // Synchronisation inverse : glisser sur ShapeView met à jour les potentiomètres
    shapeView_.onParameterChanged = [this] {
        syncControlsFromStore();
    };

    
    // Formate proprement la valeur selon le DisplayMode du paramètre
    auto formatParamValue = [this](params::ParamId id) -> juce::String {
        const auto& meta = processor_.parameterStore().getMeta(id);
        const float val = processor_.parameterStore().getBaseValue(id);

        switch (meta.displayMode) {
            case params::DisplayMode::FrequencyHz:
                return (val >= 1000.0f)
                    ? juce::String(val * 0.001f, 2) + " kHz"
                    : juce::String(val, 1) + " Hz";
            case params::DisplayMode::Percentage:
                return juce::String(val * 100.0f, 1) + " %";
            case params::DisplayMode::Semitones:
                return juce::String(val, 1) + " st";
            case params::DisplayMode::Cents:
                return juce::String(val, 0) + " ct";
            default:
                return juce::String(val, 2) + "x";
        }
    };

    auto setupMiniKnob = [&](juce::Slider& s,
                             SilkscreenIcon& icon,
                             params::ParamId id,
                             const juce::String& actionHint,
                             double skew = 1.0,
                             bool isBipolar = false) {
        const auto& meta = processor_.parameterStore().getMeta(id);
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        s.setRange(meta.minValue, meta.maxValue, 0.001);
        s.setDoubleClickReturnValue(true, meta.defaultValue);
        s.getProperties().set("bipolar", isBipolar);

        if (skew != 1.0) {
            s.setSkewFactor(skew);
        }

        s.onValueChange = [this, &s, id] {
            processor_.parameterStore().setBaseValue(id, static_cast<float>(s.getValue()));
            shapeView_.repaint();
        };
        addAndMakeVisible(s);
        addAndMakeVisible(icon);

        tooltipOverlay_.registerControl(s, ControlHelpInfo{
            .title = juce::String(meta.displayName.data(), meta.displayName.size()),
            .valueProvider = [formatParamValue, id] { return formatParamValue(id); },
            .actionsHint = actionHint
        });
    };

    setupMiniKnob(bendSlider_,       bendIcon_,       params::ParamId::Osc1Bend,         "Drag: Curve | Double-click: Reset", 1.0, true);
    setupMiniKnob(foldSlider_,       foldIcon_,       params::ParamId::Osc1Fold,         "Drag: Wavefold | Double-click: Reset");
    setupMiniKnob(phaseSlider_,      phaseIcon_,      params::ParamId::Osc1PhaseOffset,  "Drag: Phase Offset | Double-click: Reset");
    setupMiniKnob(stretchSlider_,    stretchIcon_,    params::ParamId::Osc1PhaseStretch, "Drag: Phase Stretch | Double-click: Reset");
    setupMiniKnob(slewSlider_,       slewIcon_,       params::ParamId::Osc1EdgeSlew,     "Drag: Edge Slew | Double-click: Reset");
    setupMiniKnob(cutoffSlider_,     cutoffIcon_,     params::ParamId::Filter1Cutoff,    "Drag: Cutoff Freq | Double-click: Reset", 0.3);
    setupMiniKnob(resonanceSlider_,  resonanceIcon_,  params::ParamId::Filter1Resonance, "Drag: Resonance | Double-click: Reset");
    setupMiniKnob(widthSlider_,      widthIcon_,      params::ParamId::SpatialWidth,     "Drag: Stereo Width | Double-click: Reset");
    setupMiniKnob(shapeParamSlider_, shapeParamIcon_, params::ParamId::Osc1ShapeParam,   "Drag: Shape Param | Double-click: Reset");
    setupMiniKnob(driveSlider_,      driveIcon_,      params::ParamId::Filter1Drive,     "Drag: Filter Drive | Double-click: Reset");
    setupMiniKnob(skewSlider_,       skewIcon_,       params::ParamId::Osc1Skew,         "Drag: Skew Pivot | Double-click: Reset");
    setupMiniKnob(rectifySlider_,    rectifyIcon_,    params::ParamId::Osc1Rectify,      "Drag: Full-Wave Rectify | Double-click: Reset");

    tooltipOverlay_.registerControl(shapeView_, ControlHelpInfo{
        .title = "Shape Engine (Direct Manipulation)",
        .valueProvider = [formatParamValue] {
            return "Bend: "        + formatParamValue(params::ParamId::Osc1Bend)         + "\n"
                 + "Fold: "        + formatParamValue(params::ParamId::Osc1Fold)         + "\n"
                 + "Phase: "       + formatParamValue(params::ParamId::Osc1PhaseOffset)  + "\n"
                 + "Stretch: "     + formatParamValue(params::ParamId::Osc1PhaseStretch) + "\n"
                 + "Shape Param: " + formatParamValue(params::ParamId::Osc1ShapeParam)   + "\n"
                 + "Edge Slew: "   + formatParamValue(params::ParamId::Osc1EdgeSlew)   + "\n"
                 + "Skew: "        + formatParamValue(params::ParamId::Osc1Skew)        + "\n"
                 + "Rectify: "     + formatParamValue(params::ParamId::Osc1Rectify);
        },
        .actionsHint = "Left Drag (X/Y): Bend / Fold\nRight Drag (X/Y): Shape / Slew (Click: Reset)\nShift+Left (X/Y): Phase / Stretch\nShift+Right (X/Y): Skew / Rectify"
    });

    voiceCounterLabel_.setJustificationType(juce::Justification::centredRight);
    voiceCounterLabel_.setColour(juce::Label::textColourId, juce::Colour(0xff38bdf8));
    addAndMakeVisible(voiceCounterLabel_);

    addAndMakeVisible(shapeView_);
    addAndMakeVisible(modulationBar_);

    tooltipOverlay_.registerControl(modulationBar_.lfoRateSlider(), ControlHelpInfo{
        .title = "LFO 1 Rate",
        .valueProvider = [formatParamValue] { return formatParamValue(params::ParamId::Lfo1Rate); },
        .actionsHint = "Drag: Frequency (Hz) | Double-click: Reset"
    });

    addAndMakeVisible(midiKeyboard_);

    addAndMakeVisible(tooltipOverlay_);
    tooltipOverlay_.toFront(false);
    
    syncControlsFromStore();
    startTimerHz(60);
}

ShieldAudioProcessorEditor::~ShieldAudioProcessorEditor() {
    stopTimer();
    setLookAndFeel(nullptr);
}

void ShieldAudioProcessorEditor::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xff0d1117));

    g.setColour(juce::Colour(0xfff8fafc));
    g.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    g.drawText("SHIELD", 20, 12, 160, 28, juce::Justification::centredLeft);
}

void ShieldAudioProcessorEditor::resized() {
    auto area = getLocalBounds().reduced(14);

    // 1. Barre supérieure
    auto topBar = area.removeFromTop(36);
    topBar.removeFromLeft(105);
    voiceCounterLabel_.setBounds(topBar.removeFromRight(130));
    topBar.removeFromRight(12);
    shapeSelector_.setBounds(topBar);

    area.removeFromTop(10);

    // 2. Clavier MIDI tout en bas
    midiKeyboard_.setBounds(area.removeFromBottom(80));
    area.removeFromBottom(8);

    // 3. Barre de Modulation & LFO juste au-dessus du clavier
    modulationBar_.setBounds(area.removeFromBottom(58));
    area.removeFromBottom(10);

    // 4. Zone centrale (ce qui reste) : ShapeView à gauche + Knobs à droite
    auto controlsArea = area.removeFromRight(210);
    area.removeFromRight(12);
    shapeView_.setBounds(area);

    const int colW = controlsArea.getWidth() / 2;
    const int rowH = controlsArea.getHeight() / 6;

    auto placeRow = [&](juce::Slider& leftS, SilkscreenIcon& leftIcon,
                        juce::Slider& rightS, SilkscreenIcon& rightIcon) {
        auto row = controlsArea.removeFromTop(rowH);

        auto leftCell = row.removeFromLeft(colW).reduced(2);
        leftIcon.setBounds(leftCell.removeFromTop(16));
        leftS.setBounds(leftCell.withSizeKeepingCentre(42, juce::jmin(40, leftCell.getHeight())));

        auto rightCell = row.reduced(2);
        rightIcon.setBounds(rightCell.removeFromTop(16));
        rightS.setBounds(rightCell.withSizeKeepingCentre(42, juce::jmin(40, rightCell.getHeight())));
    };

    placeRow(bendSlider_,       bendIcon_,       foldSlider_,      foldIcon_);
    placeRow(shapeParamSlider_, shapeParamIcon_, slewSlider_,     slewIcon_);
    placeRow(phaseSlider_,      phaseIcon_,      stretchSlider_,   stretchIcon_);
    placeRow(skewSlider_,       skewIcon_,       rectifySlider_,   rectifyIcon_);
    placeRow(cutoffSlider_,     cutoffIcon_,     resonanceSlider_, resonanceIcon_);
    placeRow(driveSlider_,      driveIcon_,      widthSlider_,     widthIcon_);

    tooltipOverlay_.setBounds(getLocalBounds());
}

void ShieldAudioProcessorEditor::syncControlsFromStore() {
    auto& store = processor_.parameterStore();
    shapeSelector_.repaint();

    bendSlider_.setValue(store.getBaseValue(params::ParamId::Osc1Bend), juce::dontSendNotification);
    foldSlider_.setValue(store.getBaseValue(params::ParamId::Osc1Fold), juce::dontSendNotification);
    shapeParamSlider_.setValue(store.getBaseValue(params::ParamId::Osc1ShapeParam), juce::dontSendNotification);
    slewSlider_.setValue(store.getBaseValue(params::ParamId::Osc1EdgeSlew), juce::dontSendNotification);
    phaseSlider_.setValue(store.getBaseValue(params::ParamId::Osc1PhaseOffset), juce::dontSendNotification);
    stretchSlider_.setValue(store.getBaseValue(params::ParamId::Osc1PhaseStretch), juce::dontSendNotification);
    skewSlider_.setValue(store.getBaseValue(params::ParamId::Osc1Skew), juce::dontSendNotification);
    rectifySlider_.setValue(store.getBaseValue(params::ParamId::Osc1Rectify), juce::dontSendNotification);
    cutoffSlider_.setValue(store.getBaseValue(params::ParamId::Filter1Cutoff), juce::dontSendNotification);
    resonanceSlider_.setValue(store.getBaseValue(params::ParamId::Filter1Resonance), juce::dontSendNotification);
    driveSlider_.setValue(store.getBaseValue(params::ParamId::Filter1Drive), juce::dontSendNotification);
    widthSlider_.setValue(store.getBaseValue(params::ParamId::SpatialWidth), juce::dontSendNotification);
}

void ShieldAudioProcessorEditor::timerCallback() {
    // 1. Mise à jour du HUD Tooltip au survol de la souris
    tooltipOverlay_.updateFromMouse();

    // 2. Consommation lock-free du dernier Snapshot publié par le moteur audio
    if (processor_.snapshotChannel().consume()) {
        const auto& snap = processor_.snapshotChannel().readBuffer();
        shapeView_.updateFromSnapshot(snap);
        voiceCounterLabel_.setText("Voices: " + juce::String(snap.voices.activeVoiceCount) + " / 16",
                                   juce::dontSendNotification);

        // Mise à jour du second arc de modulation sur chaque slider
        auto updateModArc = [&](juce::Slider& slider, params::ParamId id) {
            const auto& meta = processor_.parameterStore().getMeta(id);
            const float range = meta.maxValue - meta.minValue;
            if (range <= 0.0f) {
                return;
            }
            const float baseVal = processor_.parameterStore().getBaseValue(id);
            const float modVal  = snap.modulation.modulatedValues[static_cast<std::size_t>(id)];
            const float normOffset = (modVal - baseVal) / range;

            const float prevOffset = static_cast<float>(slider.getProperties().getWithDefault("modOffset", 0.0f));
            if (std::abs(normOffset - prevOffset) > 0.001f) {
                slider.getProperties().set("modOffset", normOffset);
                slider.repaint();
            }
        };

        updateModArc(bendSlider_,      params::ParamId::Osc1Bend);
        updateModArc(foldSlider_,      params::ParamId::Osc1Fold);
        updateModArc(phaseSlider_,     params::ParamId::Osc1PhaseOffset);
        updateModArc(stretchSlider_,   params::ParamId::Osc1PhaseStretch);
        updateModArc(slewSlider_,      params::ParamId::Osc1EdgeSlew);
        updateModArc(cutoffSlider_,    params::ParamId::Filter1Cutoff);
        updateModArc(resonanceSlider_, params::ParamId::Filter1Resonance);
        updateModArc(widthSlider_,     params::ParamId::SpatialWidth);
    }
}

} // namespace shield::ui
