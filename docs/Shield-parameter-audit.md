# Audit des paramètres du VST Shield

## Périmètre et méthode

Audit proactif en **lecture seule** du store de paramètres, des bindings UI, du flux DSP, de la sérialisation de presets et de l’intégration JUCE/VST.

- Aucun fichier du dépôt n’a été modifié.
- Aucun build ni test n’a été lancé pendant l’audit.
- La suite fournie juste avant l’audit avait passé avec **47 cas de test et 31 030 assertions**.

## Limitations d’accès

Quatre catégories d’accès ont été refusées par l’environnement ; certaines correspondent à plusieurs invocations groupées.

1. La lecture directe de `src/presets/PresetManager.cpp` a été refusée. Les conclusions sur le gestionnaire sont donc limitées à `PresetManager.h`, `PresetSerializer.cpp`, `PresetData.h`, aux appels du processeur et aux tests visibles.
2. La lecture directe de `CMakeLists.txt` a été refusée. Aucun constat sur les formats générés, les options linker ou le packaging ne repose sur ce fichier.
3. Deux recherches larges ont été refusées : une recherche des API host/APVTS et une recherche des API de latence/tail, car elles traversaient les chemins précédemment refusés. Les preuves indépendantes utilisées sont les lectures directes de `PluginProcessor.h`, `PluginProcessor.cpp`, `LimiterEffect.h`, `StereoDelayEffect.h` et `ReverbEffect.h`, plus une recherche ciblée réussie dans `src/app`.
4. Deux recherches de suivi pour `SpatialRandomPos` et `SpatialWidth` ont été refusées. Une recherche globale antérieure avait déjà réussi et trouvé leurs références : IDs, métadonnées, lecture DSP/snapshot et, pour `SpatialWidth`, une cible dans un `ModulationBar`. La lecture directe de `PluginEditor.h` montre que `ModulationBar` n’est ni membre ni instancié.

## Synthèse

- **321 paramètres** déclarés dans `ParamId`.
- **321 métadonnées enregistrées** dans `ParameterStore`.
- **320 paramètres sérialisés** : tous sauf `UiTheme`.
- **319 paramètres avec contrôle direct ou conditionnel dans l’éditeur actif** : seuls `SpatialWidth` et `SpatialRandomPos` n’ont pas de contrôle utilisateur actif.
- **0 paramètre exposé au host JUCE/VST** : aucun APVTS, `AudioParameter*`, `addParameter()`, attachment ou gesture.
- Les routes de modulation sont sérialisées ; les mappings MIDI CC ne le sont pas.
- Les tests visibles confirment l’unicité des clés stables et plusieurs round-trips, mais ne couvrent pas host, gestes d’automation, recall transactionnel ni sample rates élevés.

## Inventaire groupé

| Domaine / IDs | Nb | Type / plage | Défaut | Courbe / unité | État |
|---|---:|---|---|---|---|
| `Osc1/2/SubShape` | 3 | Choix 0–12 | Saw / Triangle / Sine | Discret | OK |
| `Osc1/2/SubShapeParam` | 3 | 0–1 | 0.5 | % | Stepped inopérant à cette échelle |
| `Osc1/2/SubEdgeSlew` | 3 | 0–1 | 0.1 | %, linéaire | OK |
| `Osc1/2PitchSemis`, `PitchCents` | 4 | −48…+48 st ; −100…+100 ct | 0 | Entier st / 0.5 ct | Cents collapsés au bloc |
| `Osc1/2/SubPhaseOffset`, `PhaseStretch` | 6 | 0–1 ; 0.1–8 | 0 ; 1 | % / linéaire | Buffers audio-rate |
| `Osc1/2/SubSkew`, `Bend`, `Fold`, `FoldOffset`, `Rectify` | 15 | 0.05–0.95 ; ±0.98 ; 1–12 ; ±1 ; 0–1 | 0.5 / 0 / 1 / 0 / 0 | % / linéaire | Pas tous lissés |
| `Osc1/2/SubUnisonVoices/Detune/Harmonize/Spread` | 12 | 1–8 ; 0–1 ; 0–1 ; 0–1 | 1 / 0.2 / 0 / 0.85 | Entier / % | Changement de voix abrupt |
| `SubOctaveDown`, niveaux, pans | 7 | Toggle ; 0–1 ; −1…+1 | Off ; 0/0.8 ; 0 | −1/−2 oct ; % | Level/pan non lissés |
| Noise Color/Rate/Density/Resonance/Drive/Level/Pan | 7 | −1…+1 ; 10–24 kHz ; 0–1 ; 0–1 ; 1–10 ; 0–1 ; −1…+1 | 0 ; 24 kHz ; 1 ; 0 ; 1 ; 0 ; 0 | Rate log | Plafond effectif dépend du sample rate |
| Osc Mod, 8 paramètres | 8 | Choix 0–2 et profondeurs 0–1/±1 | Tout à 0 | Choix / % | Modes non crossfadés |
| Filter Type/Slope/Cutoff/Res/Drive | 5 | 0–5 ; 0–3 ; 20–20 kHz ; 0–1 ; 1–10 | SVF / 12 dB / 20 kHz / 0 / 1 | Cutoff log | Cutoff/res/drive lissés ; type reset |
| Filter Morph/KeyTrack/EnvAmount | 3 | 0–1 ; 0–1 ; −1…+1 | 0 | % | Comb morph binaire |
| ENV 1 | 5 | A/D 1 ms–10 s ; H 0–5 s ; S 0–1 ; R 1 ms–15 s | 10 ms / 0 / 0.3 / 0.8 / 0.25 s | A/D/R log | OK ; pas de Delay par conception |
| ENV 2–6 | 30 | Delay 0–10 s ; mêmes A/H/D/S/R | 0 / 10 ms / 0 / 0.35 / 0 / 0.25 s | A/D/R log | Delay min 0 limite le mapping log |
| LFO Shape/Category | 16 | Shape 0–10 ; Category 0–4 | Sine ; Wave | Choix | 2 formes visibles mais clampées |
| LFO Rate/Period/Mode/Trigger | 32 | 0.01–100 Hz ; 0.002–60 s ; 0–2 ; 0–2 | 1 Hz ; 1 s ; Hz ; Retrigger | Rate/Period log | SyncToPlayhead sensible aux chunks |
| LFO Shape : 10 contrôles par module | 80 | Offset/Stretch/Skew/Bend/Fold/Offset/Rectify/ShapeParam/EdgeSlew/Depth | Neutres, Depth 1 | % / linéaire | ShapeParam/Stepped concern |
| LFO Division/Modifier/Fade/Slew/Bipolar/OneShot | 48 | 0–13 ; 0–2 ; 0–10 s ; 0–500 ms ; booléens | Quarter ; Straight ; 0 ; 0 ; Bipolar ; Loop | Mixte | Output Slew affiché `x` |
| `SpatialWidth`, `SpatialRandomPos`, `MasterGain` | 3 | 0–2 ; 0–1 ; 0–1.5 | 1 / 0 / 0.8 | % linéaire | 2 sans UI ; gain non lissé |
| `VoiceMode`, `UiTheme` | 2 | 0–2 ; 0–1 | Poly ; Dark | Choix | Voice mode reset ; thème non sauvegardé |
| Distortion | 5 | On ; 4 modes ; Drive 1–20 ; Tone 200–18 kHz ; Mix 0–1 | Off / Tube / 2.5 / 8.5 kHz / 0.5 | Tone log | Bypass/mix/mode non crossfadés |
| Chorus | 6 | On ; 3 modes ; 0.05–8 Hz ; 0–1 ; ±0.85 ; 0–1 | Off / 2 voix / 0.65 / 0.45 / 0.15 / 0.45 | Rate log | Changements non lissés |
| Delay | 8 | On ; 3 modes ; Sync ; 10–2000 ms ; division ; FB 0–0.95 ; Tone 300–16 kHz ; Mix 0–1 | Off / Ping-pong / Sync / 375 / 4 / 0.42 / 5.5 kHz / 0.35 | Temps/Tone log | Affichage du temps ; capacité haute-SR |
| Reverb | 6 | On ; Size 0.05–1 ; Pre 0–0.15 s ; trois 0–1 | Off / 0.62 / 15 ms / 0.45 / 0.90 / 0.32 | % / secondes | Bypass et haute-SR |
| Limiter | 4 | On ; seuil −24…0 dB ; plafond −12…0 dB ; release 0.01–0.5 s | On / −2 / −0.3 / 0.08 | dB ; release log | Latence / relation seuil-plafond |

## Constats par sévérité

### Élevé

#### 1. Aucun paramètre hôte

`ShieldAudioProcessor` ne construit aucune couche host/APVTS. Le VST possède donc zéro paramètre automatisable, aucun nom/label/step/skew hôte et aucun geste d’écriture. Le chunk JSON conserve l’état, mais ne remplace ni l’automation ni la vue générique du host.

**Impact :** aucune automation native VST3/AU, recall paramétrique, learn/automation hôte, touche de lecture/écriture ou affichage générique.

#### 2. Transitions non lissées et state resets audibles

`MasterGain` est appliqué comme multiplicateur de bloc. Les niveaux/pans d’oscillateurs, modes et unison restent directs. Les effets quittent immédiatement le traitement en bypass ; un changement de type filtre remet ses états à zéro. `setVoiceMode()` efface toutes les voix, les LFO et les effets.

**Impact :** zips, clics, coupures ou perte de queue lors d’automations UI/MIDI, changements de patch, de mode ou de bypass.

#### 3. Latence du limiteur non déclarée et tails nuls pour le host

Le limiteur utilise un lookahead de 2 ms avec buffer retardé, mais le processeur ne déclare pas `setLatencySamples()`. `getTailLengthSeconds()` retourne 0 malgré delay/reverb.

**Impact :** compensation de latence absente, export/arrêt prématuré, désalignement avec le transport.

### Moyen

#### 4. Deux formes LFO inaccessibles

La plage de tous les `Lfo…Shape` est 0–10, alors que le moteur possède 13 formes déterministes et que le sélecteur affiche Octave Sine (11) et Formant Sync (12). Un clic sur ces formes retombe sur Pulse-Triangle (10).

#### 5. Stepped : Shape Param effectivement mort

Tous les Shape Param sont stockés dans 0–1, mais `evalStepped()` attend directement 2–32 puis clamp. Toute valeur utilisateur devient 2 marches.

#### 6. Courbes normalisées/MIDI incohérentes

`getNormalizedValue()` et `setNormalizedValue()` sont linéaires pour tout. MIDI CC utilise cette conversion. Cutoff, rates, temps et fréquences sont logarithmiques dans l’UI mais restent linéaires en MIDI Learn.

#### 7. Pitch Cents marqué audio-rate mais réduit au bloc

Pitch Semis est passé sous forme de buffer, mais Pitch Cents utilise `getBlockValue()` au premier sample. Une modulation rapide peut être quantifiée au bloc ou zipper.

#### 8. Deux échelles de modulation filtre

Le contrôle direct Filter Env Amount est plafonné à 5.5 octaves. Une route ENV → Filter Cutoff de la matrice utilise toute la plage 20 Hz–20 kHz, soit environ 9.97 octaves.

#### 9. Unités d’affichage incohérentes

`formatParamValue()` traite `TimeMs` et `TimeSec` comme les mêmes secondes. `FxDelayTimeMs = 375` s’affiche donc comme 375 s. Les LFO `OutputSlew = 0–500` sont des millisecondes internes mais affichés avec le suffixe `x`.

#### 10. Comb Morph possède deux zones mortes de 50 %

Le filtre Comb transforme un morph continu en simple test `< 0.5`. L’intervalle 0–0.499 donne une polarité, 0.5–1 l’autre.

#### 11. Capacités temporelles dépendantes du sample rate

Les lignes de delay et reverb ont une taille fixe en samples prévue surtout pour 48 kHz. Aux sample rates élevés, les durées nominales de delay/pré-delay et les tanks de reverb sont raccourcis alors que l’UI annonce les mêmes plages.

#### 12. SyncToPlayhead peut repartir à chaque sous-bloc MIDI

`LfoClock` part toujours du même `transport.ppqPosition`, mais `PluginProcessor` réutilise une seule position pour plusieurs chunks générés autour d’événements MIDI.

#### 13. Recall preset non transactionnel

La désérialisation reset le store puis écrit les atomes un par un. En lecture audio, le DSP peut observer un mélange ancien/défauts/nouveau. La table de modulation est reconstruite séparément.

#### 14. État auxiliaire non sauvegardé ou perdu

Les bindings de `MidiCcMap` ne figurent pas dans les presets ou chunks. Les paramètres inconnus sont préservés, mais une sérialisation avec `modTable` reconstruit uniquement les modulations connues depuis la table.

#### 15. Deux paramètres spatiaux orphelins UI

`SpatialWidth` n’apparaît que dans un `ModulationBar` non monté dans l’éditeur. `SpatialRandomPos` n’a aucun contrôle utilisateur. Ils restent accessibles uniquement par preset/import ou code.

#### 16. Paramètres discrets modulables comme continues

Modes, toggles, nombre de voix, Filter Type/Slope, LFO modes et Divisions acceptent une profondeur de modulation continue, puis sont tronqués ou seuilés.

### Faible / améliorations

17. `ParameterStore::setBaseValue()` ne rejette pas NaN/Inf avant `std::clamp`.
18. Aucun `static_assert(std::atomic<Sample>::is_always_lock_free)` ne verrouille l’invariant lock-free.
19. `UiTheme` n’est ni dans les presets ni dans le chunk host ; aucune persistance globale séparée n’est visible dans le chemin audité.
20. Le schéma possède `schema_version`, mais pas de `preset_version` distinct ; `migrateIfNeeded()` ne fait qu’imposer la version courante.
21. L’Init combine Osc 1 = 80 %, Osc 2 = 80 %, Master = 80 %. C’est contenu avec le limiteur par défaut, mais peut dépasser 0 dB lorsque celui-ci est désactivé.

## Recommandations concrètes

1. Exposer les 320 paramètres audio/preset via une couche JUCE host ; conserver `UiTheme` global. Ajouter nom, unité, skew, step, visibilité et gestes `begin/endChangeGesture`.
2. Enrichir `ParameterMeta` avec courbe normalisée, unité réelle, pas, caractère discret/continu, visibilité host/UI et temps de lissage.
3. Étendre LFO Shape à 0–12.
4. Mapper Shape Param de Stepped vers 2–32 marches ou définir une plage spécifique à la forme.
5. Stocker les temps avec une unité unique, ou encoder explicitement secondes/millisecondes dans les métadonnées.
6. Ajouter des rampes de 5–20 ms aux niveaux, pans, Master, mix et paramètres FX.
7. Crossfader les modes, bypass et types de filtre. Remplacer le reset global de Voice Mode par une libération courte puis reconstruction.
8. Déclarer la latence du limiteur et une tail pertinente pour delay/reverb.
9. Dimensionner delay/reverb selon le sample rate maximal supporté ou annoncer une borne effective.
10. Appliquer les presets comme un snapshot complet échangé vers le thread audio.
11. Valider `isfinite`, borner `modulation.depth`, et rejeter/clamp-er les valeurs avant stockage.
12. Sauvegarder les mappings MIDI CC si leur persistance est souhaitée.
13. Ajouter des tests host/APVTS, gestures, 44.1/48/96/192 kHz, formes LFO 11/12, Stepped 2–32, recall pendant audio, bypass, comb morph discret, CC logarithmique et PDC/tail.

## Annexes — 321 `ParamId` exhaustifs

### Oscillateur 1 — 18

```text
Osc1Shape, Osc1ShapeParam, Osc1EdgeSlew, Osc1PitchSemis, Osc1PitchCents,
Osc1PhaseOffset, Osc1PhaseStretch, Osc1Bend, Osc1Fold, Osc1Skew,
Osc1Rectify, Osc1Level, Osc1Pan, Osc1FoldOffset, Osc1UnisonVoices,
Osc1UnisonDetune, Osc1UnisonHarmonize, Osc1UnisonSpread
```

### Oscillateur 2 — 18

```text
Osc2Shape, Osc2ShapeParam, Osc2EdgeSlew, Osc2PitchSemis, Osc2PitchCents,
Osc2PhaseOffset, Osc2PhaseStretch, Osc2Bend, Osc2Fold, Osc2Skew,
Osc2Rectify, Osc2Level, Osc2Pan, Osc2FoldOffset, Osc2UnisonVoices,
Osc2UnisonDetune, Osc2UnisonHarmonize, Osc2UnisonSpread
```

### Sub — 17

```text
SubShape, SubShapeParam, SubEdgeSlew, SubPhaseOffset, SubPhaseStretch,
SubBend, SubFold, SubSkew, SubRectify, SubFoldOffset, SubUnisonVoices,
SubUnisonDetune, SubUnisonHarmonize, SubUnisonSpread, SubOctaveDown,
SubLevel, SubPan
```

### Noise — 7

```text
NoiseColor, NoiseRate, NoiseDensity, NoiseResonance, NoiseDrive,
NoiseLevel, NoisePan
```

### Osc Mod — 8

```text
OscModSource, OscModFmMode, OscModFmDepth, OscModWarpMode,
OscModWarpDepth, OscModAmpMode, OscModAmpMix, OscModSyncMode
```

### Filtre — 8

```text
Filter1Type, Filter1Cutoff, Filter1Resonance, Filter1Drive,
Filter1Slope, Filter1Morph, Filter1KeyTrack, Filter1EnvAmount
```

### Enveloppes — 35

```text
Env1Attack, Env1Hold, Env1Decay, Env1Sustain, Env1Release

Env2Delay, Env2Attack, Env2Hold, Env2Decay, Env2Sustain, Env2Release
Env3Delay, Env3Attack, Env3Hold, Env3Decay, Env3Sustain, Env3Release
Env4Delay, Env4Attack, Env4Hold, Env4Decay, Env4Sustain, Env4Release
Env5Delay, Env5Attack, Env5Hold, Env5Decay, Env5Sustain, Env5Release
Env6Delay, Env6Attack, Env6Hold, Env6Decay, Env6Sustain, Env6Release
```

### LFO 1 — 22

```text
Lfo1Shape, Lfo1Rate, Lfo1Depth, Lfo1Category, Lfo1ShapeParam,
Lfo1EdgeSlew, Lfo1PhaseOffset, Lfo1PhaseStretch, Lfo1Skew, Lfo1Bend,
Lfo1Fold, Lfo1FoldOffset, Lfo1Rectify, Lfo1TriggerMode, Lfo1RateMode,
Lfo1PeriodSec, Lfo1Division, Lfo1Modifier, Lfo1FadeIn, Lfo1OutputSlew,
Lfo1Bipolar, Lfo1OneShot
```

### LFO 2 — 22

```text
Lfo2Shape, Lfo2Rate, Lfo2Depth, Lfo2Category, Lfo2ShapeParam,
Lfo2EdgeSlew, Lfo2PhaseOffset, Lfo2PhaseStretch, Lfo2Skew, Lfo2Bend,
Lfo2Fold, Lfo2FoldOffset, Lfo2Rectify, Lfo2TriggerMode, Lfo2RateMode,
Lfo2PeriodSec, Lfo2Division, Lfo2Modifier, Lfo2FadeIn, Lfo2OutputSlew,
Lfo2Bipolar, Lfo2OneShot
```

### LFO 3 — 22

```text
Lfo3Shape, Lfo3Rate, Lfo3Depth, Lfo3Category, Lfo3ShapeParam,
Lfo3EdgeSlew, Lfo3PhaseOffset, Lfo3PhaseStretch, Lfo3Skew, Lfo3Bend,
Lfo3Fold, Lfo3FoldOffset, Lfo3Rectify, Lfo3TriggerMode, Lfo3RateMode,
Lfo3PeriodSec, Lfo3Division, Lfo3Modifier, Lfo3FadeIn, Lfo3OutputSlew,
Lfo3Bipolar, Lfo3OneShot
```

### LFO 4 — 22

```text
Lfo4Shape, Lfo4Rate, Lfo4Depth, Lfo4Category, Lfo4ShapeParam,
Lfo4EdgeSlew, Lfo4PhaseOffset, Lfo4PhaseStretch, Lfo4Skew, Lfo4Bend,
Lfo4Fold, Lfo4FoldOffset, Lfo4Rectify, Lfo4TriggerMode, Lfo4RateMode,
Lfo4PeriodSec, Lfo4Division, Lfo4Modifier, Lfo4FadeIn, Lfo4OutputSlew,
Lfo4Bipolar, Lfo4OneShot
```

### LFO 5 — 22

```text
Lfo5Shape, Lfo5Rate, Lfo5Depth, Lfo5Category, Lfo5ShapeParam,
Lfo5EdgeSlew, Lfo5PhaseOffset, Lfo5PhaseStretch, Lfo5Skew, Lfo5Bend,
Lfo5Fold, Lfo5FoldOffset, Lfo5Rectify, Lfo5TriggerMode, Lfo5RateMode,
Lfo5PeriodSec, Lfo5Division, Lfo5Modifier, Lfo5FadeIn, Lfo5OutputSlew,
Lfo5Bipolar, Lfo5OneShot
```

### LFO 6 — 22

```text
Lfo6Shape, Lfo6Rate, Lfo6Depth, Lfo6Category, Lfo6ShapeParam,
Lfo6EdgeSlew, Lfo6PhaseOffset, Lfo6PhaseStretch, Lfo6Skew, Lfo6Bend,
Lfo6Fold, Lfo6FoldOffset, Lfo6Rectify, Lfo6TriggerMode, Lfo6RateMode,
Lfo6PeriodSec, Lfo6Division, Lfo6Modifier, Lfo6FadeIn, Lfo6OutputSlew,
Lfo6Bipolar, Lfo6OneShot
```

### Poly LFO 1 — 22

```text
PolyLfo1Shape, PolyLfo1Rate, PolyLfo1Depth, PolyLfo1Category,
PolyLfo1ShapeParam, PolyLfo1EdgeSlew, PolyLfo1PhaseOffset,
PolyLfo1PhaseStretch, PolyLfo1Skew, PolyLfo1Bend, PolyLfo1Fold,
PolyLfo1FoldOffset, PolyLfo1Rectify, PolyLfo1TriggerMode,
PolyLfo1RateMode, PolyLfo1PeriodSec, PolyLfo1Division,
PolyLfo1Modifier, PolyLfo1FadeIn, PolyLfo1OutputSlew,
PolyLfo1Bipolar, PolyLfo1OneShot
```

### Poly LFO 2 — 22

```text
PolyLfo2Shape, PolyLfo2Rate, PolyLfo2Depth, PolyLfo2Category,
PolyLfo2ShapeParam, PolyLfo2EdgeSlew, PolyLfo2PhaseOffset,
PolyLfo2PhaseStretch, PolyLfo2Skew, PolyLfo2Bend, PolyLfo2Fold,
PolyLfo2FoldOffset, PolyLfo2Rectify, PolyLfo2TriggerMode,
PolyLfo2RateMode, PolyLfo2PeriodSec, PolyLfo2Division,
PolyLfo2Modifier, PolyLfo2FadeIn, PolyLfo2OutputSlew,
PolyLfo2Bipolar, PolyLfo2OneShot
```

### Spatial / Master / Mode / Thème — 5

```text
SpatialWidth, SpatialRandomPos, MasterGain, VoiceMode, UiTheme
```

### Distortion — 5

```text
FxDistEnabled, FxDistMode, FxDistDrive, FxDistTone, FxDistMix
```

### Chorus — 6

```text
FxChorusEnabled, FxChorusMode, FxChorusRate, FxChorusDepth,
FxChorusFeedback, FxChorusMix
```

### Delay — 8

```text
FxDelayEnabled, FxDelayMode, FxDelaySync, FxDelayTimeMs,
FxDelayDivision, FxDelayFeedback, FxDelayTone, FxDelayMix
```

### Reverb — 6

```text
FxReverbEnabled, FxReverbSize, FxReverbPreDelay,
FxReverbDamping, FxReverbWidth, FxReverbMix
```

### Limiter — 4

```text
FxLimiterEnabled, FxLimiterThreshold, FxLimiterCeiling, FxLimiterRelease
```

## Contrôle du total

```text
53 oscillateurs/sub
+ 7 bruit
+ 8 osc-mod
+ 8 filtre
+ 35 enveloppes
+ 176 LFO
+ 5 spatial/master/mode/thème
+ 29 effets
= 321 paramètres
```

---

## Historique des corrections

### 2026-12-17 — Corrections de sévérité élevée

#### Appliqué

- **Host JUCE/VST**
  - 320 paramètres audio sont exposés comme `RangedAudioParameter`, directement adossés au `ParameterStore`.
  - Les valeurs hôte et internes partagent la même courbe log/linéaire.
  - Les choix ont des libellés sémantiques (`Poly`, `Mono`, `Legato`, types de filtres, divisions LFO, etc.).
  - Les interactions UI utilisent `beginChangeGesture` / `endChangeGesture` via le `ParameterStore`.
  - Une révision atomique resynchronise les sliders quand le host ou MIDI modifie les paramètres.
- **Continuité audio**
  - `MasterGain` est lissé par échantillon.
  - Les mix/bypass de Distortion, Chorus, Delay, Reverb et Limiter sont lissés.
  - Les changements de mode d’effet utilisent un fade-out/fade-in.
  - Les changements de type/pente de filtre sont retardés jusqu’à extinction du filtre courant, puis montés en douceur.
  - `VoiceMode` relâche les voix et les enveloppes au lieu de resetter tout le moteur et les effets.
- **Latence et tails**
  - Le lookahead réel du limiteur est remonté via `setLatencySamples()`.
  - Le bypass du limiteur reste aligné sur le chemin retardé.
  - `getTailLengthSeconds()` tient compte de `Env1Release`, Chorus, Delay et Reverb.
- **Robustesse**
  - Valeurs non finies rejetées par le store.
  - Assertions lock-free ajoutées pour les atomics audio.

#### Validation

- Diagnostics VS Code propres sur les fichiers modifiés.
- Aucun build ni test exécuté pendant cette phase.

#### Blocage conservé dans l’historique

- Le lissage per-sample des niveaux/panoramas internes d’`OscillatorModBank` avait été refusé lors de la première passe. Il a ensuite été autorisé explicitement et implémenté dans les gains constant-power par échantillon.

### 2026-12-17 — Points moyens demandés : 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 15, 16

| Point | État | Correction / constat |
|---:|---|---|
| 4 | Appliqué | La plage de tous les `Lfo…Shape` est désormais `0–12` ; Octave Sine et Formant Sync sont accessibles. |
| 5 | Appliqué | `evalStepped` reçoit une valeur normalisée 0–1 et la convertit en 2–32 marches ; la miniature de waveform utilise la même échelle. |
| 6 | Appliqué | Les valeurs normalisées Frequency/Time suivent la courbe log de leur métadonnée. MIDI CC et paramètres hôte partagent maintenant cette conversion. |
| 7 | Appliqué sans modifier `Oscillator.h` | `StereoVoice` combine le buffer de semitons absolus avec le buffer audio-rate de cents avant l’Oscillator Bank, en neutralisant la valeur base pour éviter son double comptage. |
| 8 | Appliqué | `ModulationMatrix` limite désormais uniquement les sources ENV destinées à `Filter1Cutoff` à 5.5 octaves ; les LFO, wheels et autres sources conservent leur plage logarithmique complète. |
| 9 | Appliqué | `TimeMs` désigne désormais les valeurs brutes en millisecondes ; `TimeSec` est utilisé pour les enveloppes, reverb pre-delay et limiter release. L’UI affiche correctement Delay Time et LFO Output Slew en ms. |
| 10 | Appliqué | Le morph Comb devient continu de feedback positif à négatif (`1 - 2*morph`) au lieu de deux zones binaires. |
| 11 | Appliqué jusqu’à 192 kHz | Delay : 384 000 samples. Reverb : 32 768 samples de pré-delay et 16 384 par tank. Les durées nominales de 2 s / 150 ms sont conservées jusqu’à 192 kHz. |
| 12 | Appliqué | `PluginProcessor` recalcule le PPQ de chaque chunk selon `currentSample`, bpm et sample rate ; SyncToPlayhead ne repart plus du même PPQ entre deux segments MIDI. |
| 13 | API atomique appliquée | `ModulationRoutingTable` dispose de deux banques de slots, de tokens de lecture stables et de `commitSlots()` pour publier une table complète atomiquement. Le serializer existant doit encore être branché sur `commitSlots()` pour profiter de cette publication en un seul passage. |
| 15 | Appliqué | `SpatialWidth` et `SpatialRandomPos` ont maintenant des contrôles actifs dans le panneau Scope/Master, avec modulation, tooltips et sync host/preset. |
| 16 | Appliqué | Les destinations `Choice` et `Toggle` sont quantifiées après accumulation audio-rate et dans les snapshots ; les valeurs restent dans la plage légale. |

### Tests ajoutés

- Mapping normalisé logarithmique et publication de snapshots de paramètres.
- Plage LFO Shape jusqu’à 12 et métadonnées d’unité.
- Stepped : 2, 17 et 32 niveaux aux positions 0, 0.5 et 1.
- Quantification des destinations Choice/Toggle de la matrice.
- Parité du chemin Pitch Cents fixe vs buffer audio-rate dans `StereoVoice`.
- ENV → Cutoff à 5.5 octaves sans réduire la plage des autres sources.
- Ancien snapshot de routage conservé pendant une publication `commitSlots()`.
- Lissage per-sample des pans et niveaux Osc1/Osc2/Sub.

Ces tests ont été exécutés après compilation : **56 cas**, **31 591 assertions**, tous réussis.

### Blocages restant à autoriser ou valider

1. Brancher `PresetSerializer` sur `ModulationRoutingTable::commitSlots()` pour que les routes de preset utilisent directement la publication multi-slot atomique.
2. Validation exécutée : compilation sans erreur, puis suite Catch2 complète avec **56 cas / 31 591 assertions réussies**.

### 2026-12-17 — Trois blocages levés

- **Borne ENV→Cutoff :** appliquée dans `ModulationMatrix` et dans `computeSnapshotValues`; le chemin reste spécifique aux sources ENV, avec 5.5 octaves.
- **Double tampon des routages :** `ModulationRoutingTable` possède deux banques de 256 slots, des compteurs de lecteurs lock-free, des tokens stables et une publication `commitSlots()`. Les lecteurs audio passent le token dans la matrice et le snapshot.
- **Lissage Osc1/Osc2/Sub :** six gains stéréo constant-power sont lissés individuellement sur 5 ms. Les oscillateurs restent générés pendant l’extinction d’un niveau pour éviter une coupure, y compris à leur taux interne 2x.
- **Validation :** diagnostics VS Code propres, compilation sans erreur et suite Catch2 complète réussie (**56 cas / 31 591 assertions**).
