### Contexte du projet : Synthétiseur C++20 / JUCE « Shield » (`D:\git\Shield`)
Nous travaillons sur le moteur audio et DSP temps réel de **Shield** (compile et teste via `D:\git\Shield\Utilities\BuildAndTest.ps1`, fichiers en blocs de code < 80 lignes max).

---

### Problèmes à diagnostiquer et résoudre (avec précision)

1. **Clics / pops résiduels en début de notes (y compris sur des nappes à attaque lente)** :
   - **Symptômes observés** :
     - Sur certains patchs polyphoniques à attaque lente (ex. *CS-80 Lush Velvet Strings*, *CS-80 Cosmic Choir Pad*, *Memorymoog 18-Osc Wall of Sound*) ou solos (*CS-80 Expressive Solo Lead*), on entend encore de légers clics au déclenchement de nouvelles notes.
     - Le problème persiste **même lorsque le limiteur (`LimiterEffect`) est désactivé**.
     - L'allocation de voix Round-Robin récemment introduite dans `src/audio/VoiceAllocator.h` (qui bascule aussi les voix en `Mono` vers une nouvelle voix libre en mettant l'ancienne en `noteOff()`) a introduit des effets de bord en mode polyphonique (notamment quand `VoiceMode` ou le vol de voix interagit avec les enveloppes longues) sans supprimer complètement les clics.
   - **Pistes techniques à vérifier en priorité** :
     - **`SpatialProcessor.h`** : `StereoVoice::noteOn` appelle `spatial_.triggerNote()` qui change instantanément le panoramique stéréo / délai inter-aural (Haas/ITD) ou le gain L/R d'une voix sans lissage au démarrage (`processBlock`), ce qui peut créer un saut d'échantillon dès le sample `0` !
     - **`Oscillator.h` / `ShapeEngine.h` / `EdgeSlew`** : Lorsqu'une voix démarre depuis l'arrêt (`!wasActive`, `oscBank_.reset()`), la dent de scie (`evalSaw`) commence à `-1.0f` et l'onde carrée (`evalSquare`) saute instantanément de `0.0f` à `+1.0f` à `phase = 0.0` (même si l'enveloppe d'amplitude est à `0.0` au sample `0`, vérifier l'ordre exact d'évaluation `tick()` vs `fillBuffer()` dans `DahdsrEnvelope.h`, car `advanceTimer` avance *avant* de calculer `currentValue_`, donc `env[0] > 0.0` dès le tout premier échantillon !).
     - **`VoiceAllocator.h`** : Revenir à une gestion nette des modes `Poly`, `Mono` et `Legato` (sans mélanger l'allocation multi-voix dans `Mono` si cela perturbe la polyphonie, ou en séparant proprement `allocatePoly` et `allocateMono`).

2. **« Zapping » / balayage trop brusque du filtre suivant l'enveloppe de filtre (`ENV 2`)** :
   - **Symptômes observés** :
     - Sur des patchs comme *MonoPoly 4-Osc Unison Monster* ou certains patchs *PPG Wave / Minimoog / TB-303*, on entend un effet de « zap / laser » qui suit directement le contour de l'enveloppe du filtre (`Filter 1 Env Amount`), même après avoir réduit la plage d'octaves de `Filter1EnvAmount` à `5.5` octaves dans `AudioParameterReader::resolveFilterCutoffMod` et ajouté un lissage de `1.5 ms` sur `g` dans `LadderFilter.h` et `DiodeFilter.h`.
   - **Pistes techniques à vérifier en priorité** :
     - **L'enveloppe `ENV 2` (`DahdsrEnvelope.h`)** : `tick()` avance le timer *avant* de lire `stagePhase_`, et la courbe est linéaire (`curve = 0.0`), ce qui fait monter la fréquence de coupure de façon linéaire en octaves (donc **exponentielle en Hz** sur quelques millisecondes : un saut brutal de `180 Hz` à `3500 Hz` en `4-5 ms`), excitant une résonance transitoire dans les filtres ZDF (`LadderFilter`, `DiodeFilter`, `SvfFilter`).
     - **Lissage des paramètres de filtre (`Filter1Cutoff`, `Filter1Resonance`, `Filter1Drive`)** dans `AudioParameterReader.h` / `MultiModeFilter.h` / `SvfFilter.h`.

---

### Ce qui a déjà été modifié lors de la session précédente
- `src/dsp/filters/LadderFilter.h` et `src/dsp/filters/DiodeFilter.h` : Échelle de saturation interne adoucie (`satScale` / `stageScale`) pour éviter l'autosaturation à `Drive = 1.0`, courbe de résonance adoucie (`pow(res, 1.65)` / `pow(res, 1.75)`), et lissage 1-pôle de `1.5 ms` sur `g`.
- `src/dsp/filters/SteinerParkerFilter.h` : Échelle de saturation diode et courbe de résonance calibrées.
- `src/audio/AudioParameterReader.h` : `resolveFilterCutoffMod` calibré à `kMaxEnvOctaves = 5.5f` au lieu de `9.966f`.
- `src/audio/AudioEngine.h` : `globalLfos_` ne sont plus redémarrés si une voix joue déjà ; `envBuffers_` sont effacés par voix si l'enveloppe est inactive.
- `src/modulation/DahdsrEnvelope.h` : Reprise continue depuis `currentValue_` lors d'un `noteOn` sur voix active.
- `src/dsp/voices/StereoVoice.h` : `oscBank_.reset()` et `filter.reset()` appelés uniquement si `!wasActive`.
- `src/audio/VoiceAllocator.h` : Round-Robin sur voix libres (à revoir pour corriger les effets de bord en polyphonie).

---

### Première action demandée
Je vais te partager **`src/dsp/voices/SpatialProcessor.h`**, **`src/dsp/filters/SvfFilter.h`** et **`src/audio/VoiceAllocator.h`** afin que nous identifiions la cause exacte des clics au premier échantillon (`sample 0`) et du transitoire d'attaque des filtres, puis que nous appliquions un correctif propre et vérifié par `BuildAndTest.ps1`.
