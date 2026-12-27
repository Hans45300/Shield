Je développe **Shield** (`https://github.com`), un synthétiseur virtuel polyphonique stéréo (Standalone / VST3 / LV2) en **C++20 / JUCE / xsimd** (rendu logiciel JUCE `Graphics` pur, **sans OpenGL**), sous licence **GPL-3.0**, testé avec **Catch2** (`Utilities/BuildAndTest.ps1`).

### 1. Architecture & Conventions du projet
- **Dossiers sous `src/` (et structure miroir sous `tests/`) :**
  - `common/` : `Types.h` (`Sample = float`), `Math.h`, `Simd.h` (`xsimd`), `Random.h` (`shield::DeterministicRandom`), `TripleBuffer.h`.
  - `parameters/` : `ParameterIds.h` (`enum class ParamId` + `getStableKey`), `ParameterStore.h` (double-banque lock-free + `initMetadata`), `Snapshots.h` (`EngineSnapshots`, `SnapshotChannel`).
  - `dsp/` : `core/`, `voices/StereoVoice.h`, `filters/` (`MultiModeFilter.h`, `StereoFormantFilter.h`), `effects/MasterEffectsRack.h`.
  - `modulation/` : `ModulationTypes.h`, `ModulationMatrix.h`, `AdvancedLfo.h`, `DahdsrEnvelope.h`.
  - `midi/` : `MidiCcMap.h`, `MidiProcessor.h`, `ArpeggiatorEngine.h`.
  - `audio/` : `AudioEngine.h`, `AudioParameterReader.h`, `VoiceAllocator.h`, `SnapshotPublisher.h`.
  - `presets/` : `PresetData.h`, `PresetSerializer.h/.cpp` (`nlohmann::ordered_json`), `PresetManager.h/.cpp`, `MidiMapSerializer.h`.
  - `UI/` : `bindings/UiBindingHelpers.h`, `items/` (`SilkscreenIcon.h`, `IconToggleButton.h`, `IconChoiceBar.h`, `ModulationDragOverlay.h`, `HoverTooltipOverlay.h`, `FormantXyPad.h`), `panels/` (`OscillatorPanel`, `FilterPanel`, `FormantPanel`, `OscilloscopePanel`, `ArpPanel`, `EffectsPanel`, etc.), `editor/PluginEditor.h/.cpp`, `theme/`.
  - `app/` : `PluginProcessor.h/.cpp`.

### 2. Ce qui est déjà implémenté et testé (66 suites Catch2 au vert)
- **Moteur polyphonique stéréo (16 voix) :** 2 oscillateurs stéréo avec ShapeEngine/FM/Fold, Sub, Noise, filtre multimode + **StereoFormantFilter** (4 SVF TPT SIMD en parallèle avec pad X/Y, Shift, Resonance, Mix et Stereo Spread), rack d'effets maître (Distortion, Chorus, Delay, Reverb, Limiter).
- **Modulation :** 6 enveloppes DAHDSR, 6 LFOs globaux + 2 PolyLFOs, matrice de modulation lock-free avec arcs visuels ambre et drag & drop.
- **Arpégiateur & Tempo :** `ArpeggiatorEngine` temps réel sans allocation (`ArpPanel`), arbitrage tempo DAW (`AudioPlayHead`) vs Standalone (`MasterBpm` avec menu clic droit et saisie exacte).
- **Analyseur & UI :** `OscilloscopePanel` (5 modes : Overlay, Split L/R, Mid/Side, Lissajous, Spectrum 28 bandes + crête-mètres verticaux), gestionnaire de presets JSON, MIDI Learn persistant, thèmes Dark/Light.

### 3. Règles de collaboration pour cette session
1. **Ne jamais deviner les fichiers, signatures ou noms de types :** demande-moi explicitement les fichiers pertinents avant de proposer du code qui s'y raccorde.
2. **Découper toutes les propositions de code en blocs atomiques de moins de 90 lignes**, en indiquant précisément le fichier et l'emplacement exact d'insertion/modification.
3. **Priorité temps réel :** zéro allocation dynamique et zéro verrou sur le thread audio.
4. **Tests unitaires :** accompagner chaque nouveau module DSP/MIDI/Presets de tests Catch2 dans l'arborescence miroir `tests/`.

---

**Objectif de cette session :**
Lors d'écritures concurrentes intensives (UI / thread hôte) pendant qu'un thread lecteur épingle un état de lecture sur `ParameterStore`, des lectures incohérentes entre paramètres (*torn reads*) apparaissent de manière intermittente. Ce comportement est reproduit par le test `"ParameterStore double-bank isolation under concurrent writes"` dans `tests/audio/AudioStabilityTests.cpp`.

Il faut diagnostiquer la cause exacte de cette désynchronisation dans `ParameterStore` et corriger le mécanisme de synchronisation :
- en garantissant l'atomicité et la cohérence des snapshots lus par le thread audio,
- en conservant une exécution strictement lock-free et sans allocation dynamique sur le thread audio,
- sans altérer les contrats publics existants ni introduire d'effets de bord sur l'UI, la sauvegarde de presets ou l'automation DAW.
