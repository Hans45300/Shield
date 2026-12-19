### 1. Contexte & Architecture du projet Shield (C++20 / JUCE / xsimd / Catch2)
- **Dossiers sous `src/` (et structure miroir sous `tests/`) :**
  - `common/` : `Types.h` (`Sample = float`), `Math.h`, `Simd.h` (`xsimd`), `Random.h` (`shield::DeterministicRandom`), `TripleBuffer.h`.
  - `parameters/` : `ParameterIds.h` (`enum class ParamId` + `getStableKey`), `ParameterStore.h` (double-banque lock-free + `initMetadata`), `Snapshots.h` (`EngineSnapshots`, `SnapshotChannel`).
  - `dsp/` :
    - `core/` : `PhaseAccumulator.h`, `PitchUtils.h`, `PolyBlep.h`, `ParameterSmoother.h`, `StereoMixHelpers.h`.
    - `shapes/` : `ShapeTypes.h`, `BaseShapes.h`, `EdgeConditioner.h`, `ShapeProcessors.h`, `ShapeEngine.h`.
    - `oscillators/` : `Oscillator.h`, `NoiseEngine.h`.
    - `voices/` : `StereoVoice.h`, `OscillatorModBank.h`, `SpatialProcessor.h`.
    - `filters/` : `SvfFilter.h`, `MultiModeFilter.h`, `StereoFormantFilter.h`.
    - `effects/` : `MasterEffectsRack.h` (réordonnancement par code de Lehmer `0..119` des 5 effets créatifs + fondu 5 ms + Limiter fixe en sortie), `DistortionEffect.h` (OS 2x + 6 modes), `ChorusEffect.h` (Hermite + 6 modes), `StereoDelayEffect.h` (Hermite + HPF feedback + 5 modes), `ReverbEffect.h` (All-Pass + FDN 8 canaux modulé + 4 modes), `BusCompressorEffect.h` (3 modes + mix parallèle), `LimiterEffect.h` (True-Peak 2x + Peak-Hold + 3 modes).
  - `modulation/` : `ModulationTypes.h`, `ModulationMatrix.h`, `AdvancedLfo.h`, `LfoClock.h`, `LfoTypes.h`, `StochasticShapes.h`, `DahdsrEnvelope.h`.
  - `midi/` : `MidiCcMap.h`, `MidiProcessor.h`, `ArpeggiatorEngine.h`.
  - `audio/` : `AudioEngine.h`, `AudioParameterReader.h`, `VoiceAllocator.h`, `SnapshotPublisher.h`.
  - `presets/` : `PresetData.h`, `PresetSerializer.h/.cpp` (`nlohmann::ordered_json`), `PresetManager.h/.cpp`, `MidiMapSerializer.h`.
  - `UI/` : `bindings/`, `items/`, `panels/` (`EffectsPanel.h` avec `FxTitleDragListener`, etc.), `editor/PluginEditor.h/.cpp`, `theme/`.
  - `app/` : `PluginProcessor.h/.cpp`.

### 2. État actuel (74 suites Catch2 au vert, 100% compilé et commité)
- Rack d'effets maître à 6 modules modernisé + réordonnancement par Drag & Drop sur le titre des panneaux (`ParamId::FxRoutingOrder`).
- `BaseShapeParams::shapeParamMod` câblé en audio-rate (`matrix.getBuffer(shapeParamId)`) dans `AudioParameterReader.h` et traité en SIMD/scalaire dans `ShapeEngine.h`.

### 3. Problème à résoudre dans cette session
- **Symptôme :** Sur le preset factory **`Crumar Choir & String Machine`** (et plus généralement sur la forme d'onde **`BaseShapeType::FormantSync`**, index `12`), un léger **clic / claquement périodique** reste audible **lorsque `LFO1` atteint ses extrémités supérieure (`+1`) et inférieure (`-1`)**.
- **Configuration exacte du preset `Crumar Choir & String Machine` :**
  - `osc2.shape = 12.0` (`FormantSync`), `osc2.shape_param = 0.38`, `osc2.edge_slew = 0.20` (`80 µs`), `osc2.pitch_cents = 6.0`, `osc2.level = 0.56`.
  - `lfo1.shape = 0.0` (`Sine` bipolaire), `lfo1.rate = 0.26 Hz`, `lfo1.depth = 1.0`.
  - Modulation : `lfo1` -> `osc2.shape_param` avec `depth = 0.32` (fait varier `shape_param` entre `0.06` et `0.70`, soit `h = 1.5 + shape_param * 6.5` entre `1.89` et `6.05`).
- **Ce qui a déjà été testé et constaté :**
  1. Passer `osc2.shape_param` en buffer audio-rate (`shapeParamMod`) a supprimé les marches d'escalier bloc-par-bloc et le clic au passage par zéro du LFO, mais le clic aux extrémités (`+1` / `-1`) persiste.
  2. `evalFormantSync` dans `src/dsp/shapes/BaseShapes.h` utilise actuellement :
     `sin(phase * h * 2π) * sin(phase * π) * (1 - phase) * 1.35`.
  3. **Pistes techniques à vérifier (en inspectant d'abord les fichiers concernés) :**
     - **Discontinuité de dérivée ($C^1$) / aliasing PolyBLAMP au bouclage de phase (`phase = 0` / `1`) :** à `phase = 0`, `sin(phase * π) * sin(phase * h * 2π)` a une dérivée seconde non nulle (`~ 2π² h`), et à `phase = 1`, la pente s'annule (`(1-p)²`), créant un changement brusque de courbure à chaque période dont l'énergie harmonique module avec `h`, ou une interaction avec `EdgeConditioner` / `MultiModeFilter` / `ChorusEffect` (`Ensemble 4-Voice`).
     - **Vérifier aussi `AdvancedLfo` / `LfoClock` / `SnapshotPublisher` / `AudioEngine` :** s'assurer qu'aucun événement lié aux extrema du LFO (`+1` / `-1`), au clamping, ou à l'évaluation d'un autre module sur ce preset (`osc1` `SawTriangle` avec `shape_param = 0.75`, `Chorus` en mode `Ensemble4Voice`, `Reverb`) n'est à l'origine du clic.

### 4. Règles strictes de collaboration pour cette session
1. **Ne jamais deviner les fichiers, signatures ou noms de types :** demande-moi explicitement les fichiers pertinents avant de proposer du code qui s'y raccorde (commence par demander `src/dsp/shapes/BaseShapes.h`, `src/dsp/shapes/ShapeEngine.h`, `src/dsp/core/PolyBlep.h` et `src/dsp/voices/OscillatorModBank.h`).
2. **Découper toutes les propositions de code en blocs atomiques de moins de 90 lignes**, en indiquant précisément le fichier et l'emplacement exact d'insertion/modification.
3. **Priorité temps réel :** zéro allocation dynamique et zéro verrou sur le thread audio.
4. **Tests unitaires :** accompagner la correction d'un test Catch2 dans `tests/dsp/shapes/` (et exécuter les builds/tests sous PowerShell).
