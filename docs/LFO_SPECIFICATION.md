# Shield — Spécification Technique des LFO (`src/modulation/`)

Ce document définit l'architecture, les modes de synchronisation, les formes stochastiques déterministes et les règles temps réel des **LFO** du projet **Shield**.

---

## 1. Principes Fondamentaux (Alignement Architecture Shield)

1. **Shape Engine First :** Chaque LFO réutilise intégralement le pipeline `Phase -> Phase Processors -> BaseShape -> EdgeConditioner -> Amplitude Processors` de `dsp::ShapeEngine` (sans `PolyBLEP`, `bandLimited = false`), complété par des générateurs aléatoires déterministes.
2. **Audio-Rate Native :** Les LFO génèrent des buffers alignés (`alignas(simd::kAlignment)`) évalués échantillon par échantillon, permettant une modulation fluide jusqu'au domaine audio (FM, Fold, Cutoff) sans aliasing de sous-échantillonnage.
3. **Deterministic Processing :** Aucune fonction aléatoire système (`std::rand`, `std::random_device`). Les formes aléatoires (*S&H*, *S&G*, *Smooth Random*) reposent exclusivement sur `shield::DeterministicRandom` (Xoshiro128+) initialisé par une graine reproductible (index de voix + index de LFO + seed du preset).
4. **Zero Allocation & Lock-Free :** Aucune allocation dynamique ni verrou dans `fillBuffer()`.

---

## 2. Pipeline de Traitement d'un LFO

Chaque LFO possède exactement les mêmes contrôles de mise en forme que les oscillateurs :

```text
Horloge / Transport DAW  ──►  Phase & Trigger Engine (Free / Retrigger / Playhead Sync)
                                       │
                                       ▼
                              Phase Processors (Phase Offset, Phase Stretch, Skew)
                                       │
                                       ▼
                        Base Shape (13 formes + Formes Stochastiques LFO)
                                       │
                                       ▼
                        EdgeConditioner (Micro-Slew / Lissage de transitions)
                                       │
                                       ▼
                        Amplitude Processors (Bend, Fold, Rectify)
                                       │
                                       ▼
                        Output Conditioning (Bipolar [-1,1] / Unipolar [0,1] + Fade-In / Slew)
```

---

## 3. Modes de Synchronisation & Horloge

### A. Modes de Déclenchement (`LfoTriggerMode`)

| Mode | Comportement |
| :--- | :--- |
| **`Free`** | L'accumulateur de phase tourne librement en continu, indépendamment des notes MIDI et du transport DAW. |
| **`Retrigger`** | La phase est réinitialisée à `startPhase` (`[0.0, 1.0[`) à chaque `NoteOn` (par voix si LFO polyphonique, ou sur première note si global). |
| **`SyncToPlayhead`** | La phase est verrouillée sur la position musicale du DAW (`ppqPosition` fourni par `juce::AudioPlayHead::getPosition()`). Permet de rejouer un morceau en obtenant exactement la même modulation à chaque mesure. En l'absence de lecture DAW, bascule sur une horloge interne continue. |

### B. Modes de Vitesse (`LfoRateMode`)

| Mode | Paramétrage | Calcul de l'incrément de phase `dt` par échantillon |
| :--- | :--- | :--- |
| **`FrequencyHz`** | Fréquence directe en Hz (`0.001 Hz` à `500 Hz`) | `dt = rateHz / sampleRate` |
| **`Seconds`** | Période directe en ms/s (`2 ms` à `1000 s`) | `dt = 1.0 / (periodSeconds * sampleRate)` |
| **`TempoSync`** | Division rythmique calée sur le BPM du DAW | `dt = (bpm / 60.0) / (beatsPerCycle * sampleRate)` |

### C. Grille Rythmique (`TempoSync`) & Modificateurs
*   **Divisions supportées (15 crans) :**
    `64 temps`, `32 temps`, `16 temps`, `8 temps`, `4 temps` (Ronde), `2 temps` (Blanche), `1 temps` (Noire), `1/2` (Croche), `1/4` (Double-croche), `1/8` (Triple-croche), `1/16`, `1/32`, `1/64`, `1/128`.
*   **Modificateurs rythmiques (`LfoTempoModifier`) :**
    *   **`Straight` (Normal) :** `multiplier = 1.0`
    *   **`Dotted` (Pointé) :** `multiplier = 1.5` (durée allongée de 50 %)
    *   **`Triplet` (Triolet) :** `multiplier = 2.0 / 3.0` (3 cycles dans la durée de 2)
*   **Formule unifiée en `SyncToPlayhead` :**
    $$\phi = \text{wrapPhase}\left(\frac{\text{ppqPosition}}{\text{baseBeats} \times \text{multiplier}} + \text{startPhase}\right)$$

---

## 4. Formes Spécifiques & Stochastiques Déterministes

En complément des formes géométriques du `ShapeEngine` (les formes purement audio comme `Supersaw` pouvant être masquées ou remplacées dans l'UI du LFO), le moteur LFO ajoute **4 générateurs aléatoires déterministes** synchronisés sur les franchissements de cycle (`phase` rebouclant de `1.0 -> 0.0`) :

| Type | Algorithme Déterministe | Usage Musical |
| :--- | :--- | :--- |
| **`SampleAndHold` (S&H)** | Tire une nouvelle valeur cible $v_{n} \in [-1, 1]$ via `DeterministicRandom` à chaque début de cycle ($\phi$ wrap) et la maintient constante jusqu'au cycle suivant. | Modulations rythmiques en escalier (arpeggio-like, filtre percussif). |
| **`SampleAndGlide` (S&G)** | Tire $v_{n}$ en début de cycle et interpole linéairement entre $v_{n-1}$ et $v_{n}$ selon la phase $\phi \in [0, 1[$ : $\text{lerp}(v_{n-1}, v_n, \phi)$. | Dérive aléatoire continue à segments droits. |
| **`SmoothRandom`** | Interpolation cubique d'Hermite (tangentes nulles aux extrémités : $t^2(3 - 2t)$) entre $v_{n-1}$ et $v_n$ sur la phase $\phi$. | Modulation organique fluide sans cassure de pente (dérive analogique, vibrato humain). |
| **`RandomWalk` (Brownian)** | À chaque cycle, ajoute un pas aléatoire borné $\Delta \in [-s, +s]$ à la valeur courante avec rebond doux dans $[-1, 1]$. | Évolution lente et imprévisible mais continue sur de longues durées. |

### Contrôles Supplémentaires Propres au LFO
*   **`OneShot` (Booléen) :** Bloque l'accumulateur à la fin du premier cycle (`phase = 0.999999`), transformant le LFO en enveloppe complexe sur mesure.
*   **`FadeIn` (`0.0 s` à `10.0 s`) :** Rampe d'amplitude progressive déclenchée sur `NoteOn` (indispensable pour les vibratos expressifs).
*   **`OutputSlew` (`0 ms` à `500 ms`) :** Filtre passe-bas unipolaire en sortie du LFO pour adoucir les fronts du *S&H* ou d'un *Square*.

---

## 5. Découpage Fichiers Cible (`src/modulation/`)

*   **`LfoTypes.h` :** Enums (`LfoTriggerMode`, `LfoRateMode`, `LfoTempoDivision`, `LfoTempoModifier`, `LfoWaveformType`), tables `constexpr` de conversion des divisions rythmiques en temps (`beats`) et structures de paramètres (`LfoParams`).
*   **`LfoClock.h` :** Résolution de la phase du bloc (`Free`, `Retrigger`, `SyncToPlayhead` avec données `TransportInfo` extraites du `juce::AudioPlayHead` dans `PluginProcessor`).
*   **`StochasticShapes.h` :** Implémentation déterministe sans allocation de `SampleAndHold`, `SampleAndGlide`, `SmoothRandom` et `RandomWalk` pilotée par `DeterministicRandom`.
*   **`AdvancedLfo.h` :** Assemblage complet `LfoClock -> ShapeEngine / StochasticShapes -> EdgeConditioner -> FadeIn & OutputSlew`.
*   **Tests (`tests/modulation/AdvancedLfoTests.cpp`) :** Vérification de l'exactitude des durées pointées/triolets, du verrouillage `SyncToPlayhead`, du déterminisme de `S&H`/`SmoothRandom` et du respect strict des bornes `[-1, 1]` / `[0, 1]`.
