#include "ui/editor/PluginEditor.h"
#include "app/PluginProcessor.h"
#include <cmath>

namespace shield::ui {

ShieldAudioProcessorEditor::ShieldAudioProcessorEditor(app::ShieldAudioProcessor& processor)
    : AudioProcessorEditor(&processor),
      processor_(processor),
      modDragOverlay_(processor.parameterStore(), processor.modulationTable()),
      osc1Panel_(processor.parameterStore(), ShapeParamIds::forOsc1(), "OSC 1"),
      lfoPanel_(processor.parameterStore(), modDragOverlay_),
      env1Badge_(modDragOverlay_, mod::ModSource::Env1, "ENV 1"),
      velBadge_(modDragOverlay_, mod::ModSource::Velocity, "VEL"),
      modWheelBadge_(modDragOverlay_, mod::ModSource::ModWheel, "MOD"),
      midiKeyboard_(processor.keyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard) {
        setResizable(true, true);
        
        setResizeLimits(860, 525, 2160, 1320);
        if (auto* editorConstrainer = getConstrainer()) {
            editorConstrainer->setFixedAspectRatio(1080.0 / 660.0);
        }
        setSize(1080, 660);
        setLookAndFeel(&lookAndFeel_);
        osc1Panel_.registerModulationTargets(modDragOverlay_);
        modDragOverlay_.registerTarget(cutoffSlider_,    params::ParamId::Filter1Cutoff);
        modDragOverlay_.registerTarget(resonanceSlider_, params::ParamId::Filter1Resonance);
        modDragOverlay_.registerTarget(driveSlider_,     params::ParamId::Filter1Drive);
        modDragOverlay_.registerTarget(widthSlider_,     params::ParamId::SpatialWidth);

        auto refreshAllModStates = [this] {
            const auto& table = processor_.modulationTable();
            osc1Panel_.refreshModulationState(table);
            lfoPanel_.refreshBadgeState(table);

            auto hasSrc = [&](mod::ModSource src) {
                const std::size_t limit = table.highWaterMark();
                for (std::size_t i = 0; i < limit; ++i) {
                    const auto s = table.getSlot(i);
                    if (s.enabled && s.source == src) return true;
                }
                return false;
            };
            env1Badge_.setHasActiveRoutes(hasSrc(mod::ModSource::Env1));
            velBadge_.setHasActiveRoutes(hasSrc(mod::ModSource::Velocity));
            modWheelBadge_.setHasActiveRoutes(hasSrc(mod::ModSource::ModWheel));
        };

        modDragOverlay_.onRoutingChanged = refreshAllModStates;

        addAndMakeVisible(env1Badge_);
        addAndMakeVisible(velBadge_);
        addAndMakeVisible(modWheelBadge_);
        addAndMakeVisible(modDragOverlay_);
        addAndMakeVisible(tooltipOverlay_);
        modDragOverlay_.toFront(false);
        tooltipOverlay_.toFront(false);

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
            case params::DisplayMode::TimeSec:
                return (val < 1.0f)
                    ? juce::String(val * 1000.0f, 0) + " ms"
                    : juce::String(val, 2) + " s";
            case params::DisplayMode::Toggle:
                return (val >= 0.5f) ? "On" : "Off";
            default:
                return juce::String(val, 2) + "x";
        }

    };

    auto setupFilterKnob = [&](juce::Slider& s,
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
        };
        addAndMakeVisible(s);
        addAndMakeVisible(icon);

        tooltipOverlay_.registerControl(s, ControlHelpInfo{
            .title = juce::String(meta.displayName.data(), meta.displayName.size()),
            .valueProvider = [formatParamValue, id] { return formatParamValue(id); },
            .actionsHint = actionHint
        });
    };

    setupFilterKnob(cutoffSlider_,    cutoffIcon_,    params::ParamId::Filter1Cutoff,    "Drag: Cutoff Freq | Double-click: Reset", 0.3);
    setupFilterKnob(resonanceSlider_, resonanceIcon_, params::ParamId::Filter1Resonance, "Drag: Resonance | Double-click: Reset");
    setupFilterKnob(driveSlider_,     driveIcon_,     params::ParamId::Filter1Drive,     "Drag: Filter Drive | Double-click: Reset");
    setupFilterKnob(widthSlider_,     widthIcon_,     params::ParamId::SpatialWidth,     "Drag: Stereo Width | Double-click: Reset");

    voiceCounterLabel_.setJustificationType(juce::Justification::centredRight);
    voiceCounterLabel_.setColour(juce::Label::textColourId, juce::Colour(0xff38bdf8));
    addAndMakeVisible(voiceCounterLabel_);

    addAndMakeVisible(osc1Panel_);
    addAndMakeVisible(lfoPanel_);
    addAndMakeVisible(midiKeyboard_);

    osc1Panel_.registerTooltips(tooltipOverlay_, formatParamValue);
    lfoPanel_.registerTooltips(tooltipOverlay_, formatParamValue);

    addAndMakeVisible(tooltipOverlay_);
    tooltipOverlay_.toFront(false);

    syncControlsFromStore();
    startTimerHz(60);
}

ShieldAudioProcessorEditor::~ShieldAudioProcessorEditor() {
    stopTimer();
    setLookAndFeel(nullptr);
}

// Dans PluginEditor.cpp :
void ShieldAudioProcessorEditor::parentHierarchyChanged() {
    if (auto* docWindow = findParentComponentOfClass<juce::DocumentWindow>()) {
        docWindow->setTitleBarButtonsRequired(
            juce::DocumentWindow::minimiseButton |
            juce::DocumentWindow::maximiseButton |
            juce::DocumentWindow::closeButton,
            false
        );

        if (auto* winConstrainer = docWindow->getConstrainer()) {
            winConstrainer->setFixedAspectRatio(1080.0 / 660.0);
        }
    }
}

void ShieldAudioProcessorEditor::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xff0b0e13));

    // Titre principal
    g.setColour(juce::Colour(0xfff8fafc));
    g.setFont(juce::FontOptions(18.0f, juce::Font::bold));
    g.drawText("SHIELD", 16, 12, 110, 26, juce::Justification::centredLeft);

    // Cadre dédié du panneau Filter & Spatial (en haut à droite)
    if (!filterPanelBounds_.isEmpty()) {
        const auto fb = filterPanelBounds_.toFloat();
        g.setColour(juce::Colour(0xff11151c));
        g.fillRoundedRectangle(fb, 8.0f);
        g.setColour(juce::Colour(0xff232a35));
        g.drawRoundedRectangle(fb, 8.0f, 1.0f);

        g.setColour(juce::Colour(0xff38bdf8));
        g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
        g.drawText("FILTER & SPATIAL", filterPanelBounds_.getX() + 10, filterPanelBounds_.getY() + 4, 150, 16, juce::Justification::centredLeft);
    }
}
void ShieldAudioProcessorEditor::resized() {
    const int margin = juce::jmax(8, getWidth() / 90);
    auto area = getLocalBounds().reduced(margin);

    // 1. Barre supérieure (~4.5 % de la hauteur)
    const int topBarH = juce::jmax(26, static_cast<int>(area.getHeight() * 0.045f));
    auto topBar = area.removeFromTop(topBarH);
    voiceCounterLabel_.setBounds(topBar.removeFromRight(juce::jmax(120, area.getWidth() / 7)));

    auto badgeArea = topBar.withTrimmedLeft(110);
    const int badgeW = juce::jmax(64, area.getWidth() / 15);
    env1Badge_.setBounds(badgeArea.removeFromLeft(badgeW).reduced(2));
    velBadge_.setBounds(badgeArea.removeFromLeft(badgeW).reduced(2));
    modWheelBadge_.setBounds(badgeArea.removeFromLeft(badgeW).reduced(2));

    const int gap = juce::jmax(6, margin * 3 / 4);
    area.removeFromTop(gap);

    // 2. Clavier MIDI en bas (~11 % de la hauteur)
    const int keyboardH = juce::jmax(56, static_cast<int>(area.getHeight() * 0.11f));
    midiKeyboard_.setBounds(area.removeFromBottom(keyboardH));
    area.removeFromBottom(gap);

    // 3. Grille centrale 2 lignes x 2 colonnes (62 % gauche, 38 % droite)
    const int halfH = (area.getHeight() - gap) / 2;
    const int leftW = static_cast<int>(area.getWidth() * 0.62f);

    // Ligne supérieure : OSC 1 compact (34 % de la largeur) + Filter & Spatial (38 % à droite)
    auto upperDeck = area.removeFromTop(halfH);
    const int oscW = static_cast<int>(area.getWidth() * 0.34f);
    osc1Panel_.setBounds(upperDeck.removeFromLeft(oscW));
    upperDeck.removeFromLeft(gap);

    const int rightW = static_cast<int>(area.getWidth() * 0.38f);
    filterPanelBounds_ = upperDeck.removeFromRight(rightW);

    // Placement proportionnel des 4 potentiomètres dans le panneau Filter & Spatial
    auto filterInner = filterPanelBounds_.reduced(gap);
    filterInner.removeFromTop(juce::jmax(18, filterInner.getHeight() / 9)); // Place pour le titre

    const int fColW = filterInner.getWidth() / 2;
    const int fRowH = filterInner.getHeight() / 2;

    auto placeFilterRow = [&](juce::Slider& lS, SilkscreenIcon& lI, juce::Slider& rS, SilkscreenIcon& rI) {
        auto row = filterInner.removeFromTop(fRowH);

        auto c1 = row.removeFromLeft(fColW).reduced(2);
        lI.setBounds(c1.removeFromTop(juce::jmax(12, c1.getHeight() / 4)));
        const int sz1 = juce::jmin(c1.getWidth(), c1.getHeight()) - 2;
        lS.setBounds(c1.withSizeKeepingCentre(sz1, sz1));

        auto c2 = row.reduced(2);
        rI.setBounds(c2.removeFromTop(juce::jmax(12, c2.getHeight() / 4)));
        const int sz2 = juce::jmin(c2.getWidth(), c2.getHeight()) - 2;
        rS.setBounds(c2.withSizeKeepingCentre(sz2, sz2));
    };

    placeFilterRow(cutoffSlider_, cutoffIcon_, resonanceSlider_, resonanceIcon_);
    placeFilterRow(driveSlider_,  driveIcon_,  widthSlider_,     widthIcon_);

    area.removeFromTop(gap);

    // Ligne inférieure : LFO 1 (62 % gauche) + Matrice de Modulation (38 % droite)
    lfoPanel_.setBounds(area.removeFromLeft(leftW));
    area.removeFromLeft(gap);

    // 4. Overlay HUD Tooltip plein écran
    tooltipOverlay_.setBounds(getLocalBounds());
    modDragOverlay_.setBounds(getLocalBounds());
    tooltipOverlay_.setBounds(getLocalBounds());
}

void ShieldAudioProcessorEditor::timerCallback() {
    tooltipOverlay_.updateFromMouse();

    if (processor_.snapshotChannel().consume()) {
        const auto& snap = processor_.snapshotChannel().readBuffer();

        osc1Panel_.updateFromSnapshot(snap);
        lfoPanel_.updateFromSnapshot(snap);
        voiceCounterLabel_.setText("Voices: " + juce::String(snap.voices.activeVoiceCount) + " / 16",
                                   juce::dontSendNotification);

        osc1Panel_.updateModArcs(snap.modulation.modulatedValues);

        auto updateModArc = [&](juce::Slider& slider, params::ParamId id) {
            const float baseVal = processor_.parameterStore().getBaseValue(id);
            const float modVal  = snap.modulation.modulatedValues[static_cast<std::size_t>(id)];

            const float normOffset = static_cast<float>(
                slider.valueToProportionOfLength(modVal) - slider.valueToProportionOfLength(baseVal));

            const float prevOffset = static_cast<float>(slider.getProperties().getWithDefault("modOffset", 0.0f));
            if (std::abs(normOffset - prevOffset) > 0.001f) {
                slider.getProperties().set("modOffset", normOffset);
                slider.repaint();
            }
        };

        updateModArc(cutoffSlider_,    params::ParamId::Filter1Cutoff);
        updateModArc(resonanceSlider_, params::ParamId::Filter1Resonance);
        updateModArc(driveSlider_,     params::ParamId::Filter1Drive);
        updateModArc(widthSlider_,     params::ParamId::SpatialWidth);
    }
}

void ShieldAudioProcessorEditor::syncControlsFromStore() {
    auto& store = processor_.parameterStore();
    osc1Panel_.syncFromStore();
    lfoPanel_.syncFromStore();

    cutoffSlider_.setValue(store.getBaseValue(params::ParamId::Filter1Cutoff), juce::dontSendNotification);
    resonanceSlider_.setValue(store.getBaseValue(params::ParamId::Filter1Resonance), juce::dontSendNotification);
    driveSlider_.setValue(store.getBaseValue(params::ParamId::Filter1Drive), juce::dontSendNotification);
    widthSlider_.setValue(store.getBaseValue(params::ParamId::SpatialWidth), juce::dontSendNotification);
}

} // namespace shield::ui
