# Shield Synthesizer — Spécification Complète des Presets (Schema v2)

Ce document est la référence technique exhaustive pour la génération et l'édition de fichiers de presets JSON pour le synthétiseur **Shield** (`version: "0.1.0"`, `schema_version: 2`).

---

## 1. Structure Racine du Fichier JSON

Un fichier preset `.json` est un objet JSON structuré autour de **5 clés racines** :

```json
{
  "header": {
    "version": "0.1.0",
    "build": "dev",
    "schema_version": 2
  },
  "meta": {
    "name": "Nom du Preset",
    "author": "Nom de l'auteur",
    "category": "Bass",
    "notes": "Description sonore, conseils de jeu, rôle des macros...",
    "tags": ["analog", "dark", "sub"],
    "favorite": false
  },
  "macro_labels": [
    "Cutoff",
    "FM Grit",
    "Space",
    "Motion"
  ],
  "parameters": {
    "osc1.shape": 2.0,
    "osc1.level": 0.8
  },
  "modulations": [
    {
      "source": "env2",
      "destination": "filter1.cutoff",
      "depth": 0.45,
      "enabled": true
    }
  ]
}
```

### Règles de sérialisation importantes
1. **Valeurs numériques uniquement dans `"parameters"`** : Tous les paramètres (toggles `0.0`/`1.0` et choix `0.0`, `1.0`, `2.0`...) sont stockés sous forme de flottants (`float`/`double`).
2. **Paramètres omis** : Tout paramètre absent de `"parameters"` est initialisé à sa **valeur par défaut** (`defaultValue`).
3. **Paramètres ignorés au chargement** : `"ui.theme"` et `"master.bpm"` sont ignorés lors du chargement pour préserver les préférences globales et le tempo DAW.
4. **Clamping automatique** : Toute valeur hors bornes `[min, max]` est bornée automatiquement lors de la désérialisation.
5. **Limites de modulation** : Maximum **256 slots** dans `"modulations"`. `depth` est borné entre **`-1.0` et `1.0`**.

---

## 2. Architecture du Signal Audio (Signal Flow)

1. **Sources par voix (jusqu'à 16 voix stéréo)** :
   - **Osc 1**, **Osc 2**, **Sub** : ShapeEngine (`PhaseOffset` -> `PhaseStretch` -> `Skew` -> `Bend` -> `Fold` -> `Rectify` -> `EdgeSlew`), Unison jusqu'à 8 voix, Analog Drift, et boucle de Feedback accordable.
   - **Modulation Inter-Oscillateurs** : `Osc 2` ou `Sub` module `Osc 1` en **FM/PM/X-Mod**, **Warp (Bend/Fold audio-rate)**, **AM/RingMod** et **Hard/Soft Sync** (avec oversampling 2x anti-aliasé automatique).
   - **Noise Generator** : Bruit coloré (`-1` sombre à `+1` brillant) avec taux S&H, densité, résonance et drive.
2. **Double Filtre Multimode (`filter.routing`)** :
   - `0` (**Serial**) : `(Osc1 + Osc2 + Sub + Noise) -> Filter 1 -> Filter 2`
   - `1` (**Parallel**) : `(Osc1 + Osc2 + Sub + Noise) -> (Filter 1 + Filter 2) * 0.707`
   - `2` (**Split**) : `Osc 1 -> Filter 1` | `(Osc 2 + Sub + Noise) -> Filter 2`
3. **Filtre Formant Stéréo (`formant.*`)** : 4 filtres passe-bande parallèles avec morphing bilinéaire X/Y, shift en demi-tons, résonance, pré-drive et dispersion stéréo.
4. **Spatialisation & Enveloppe d'Amplitude** :
   - Largeur stéréo (`spatial.width`), dispersion aléatoire par voix (`spatial.random_pos`).
   - **Env 1 est câblée en dur comme enveloppe d'amplitude (VCA) de chaque voix** (modulée par la vélocité).
5. **Rack d'Effets Maître (`fx.*`)** :
   - 5 effets réordonnables via `fx.routing.order` (`0..119`, défaut `0` = `Dist -> Chorus -> Delay -> Reverb -> Comp`), suivis par le **Limiter** (`fx.limiter.*`) et le **Master Gain** (`master.gain`).
---

## 3. Tables des Énumérations (`Choice` & `Toggle`)

Pour tous les paramètres `Toggle` : **`0.0` = Off**, **`1.0` = On**.
Pour tous les paramètres `Choice`, utiliser l'index entier exact ci-dessous :

### A. Formes d'Ondes (`osc1.shape`, `osc2.shape`, `sub.shape`, `lfo*.shape`, `plfo*.shape`)

| Index | Nom | Description & Rôle de `shape_param` (`0.0` .. `1.0`) |
| :--- | :--- | :--- |
| `0` | **Sine** | Sinusoïde pure (`shape_param` inutilisé) |
| `1` | **Triangle** | Triangle bipolaire (`shape_param` inutilisé) |
| `2` | **Saw** | Dent de scie montante anti-aliasée (`shape_param` inutilisé) |
| `3` | **Square** | Onde carrée 50% anti-aliasée (`shape_param` inutilisé) |
| `4` | **SawTriangle** | Morphing continu : `0.0` = Triangle -> `1.0` = Saw |
| `5` | **Supersaw** | 7 dents de scie désaccordées (`shape_param` = detune spread) |
| `6` | **HalfSine** | Arche sinusoïdale redressée bipolaire (`shape_param` inutilisé) |
| `7` | **Trapezoid** | Trapèze symétrique : `0.0` = Square -> `1.0` = Triangle |
| `8` | **Sharkfin** | Montée courbe + chute linéaire (`shape_param` = position du pic `0.05..0.99`) |
| `9` | **Stepped** | Onde quantifiée en paliers (`shape_param` = nombre de pas de `2` à `32`) |
| `10` | **PulseTriangle** | Morphing : `0.0` = Triangle -> `1.0` = Square |
| `11` | **OctaveSine** | Fondamentale + Octave (`shape_param` = mix de l'octave) |
| `12` | **FormantSync** | Harmonique fenêtrée vocale (`shape_param` = fréquence formantique `1.5x..8x`) |
| `13` | **HarmonicOrgan** | Fondamentale + Octave + Quinte (`0.0` = Fond+Oct, `0.5` = Trio, `1.0` = Fond+Quinte) |

### B. Modulation Inter-Oscillateurs (`osc_mod.*`)
- **`osc_mod.source`** : `0` = `Osc2` | `1` = `Sub`
- **`osc_mod.fm_mode`** : `0` = `PhaseMod` (PM) | `1` = `LinearFm` | `2` = `CrossMod` (FM croisée bidirectionnelle Osc1 <-> Osc2)
- **`osc_mod.warp_mode`** : `0` = `BendMod` | `1` = `FoldMod`
- **`osc_mod.amp_mode`** : `0` = `RingMod` (bipolaire) | `1` = `AmpMod` (unipolaire)
- **`osc_mod.sync_mode`** : `0` = `Off` | `1` = `HardSync` | `2` = `SoftSync` (inversion de direction de phase)

### C. Filtres & Formant (`filter*.*`, `formant.*`)
- **`filter1.type` / `filter2.type`** :
  - `0` = `SvfMorph` (Morphing continu via `morph` : `0.0` LP -> `0.5` BP -> `1.0` HP)
  - `1` = `SvfNotch` (Coupe-bande)
  - `2` = `Ladder` (Transistor Ladder résonant)
  - `3` = `Diode` (Diode Ladder type 303/EMS acid)
  - `4` = `SteinerParker` (Sallen-Key agressif, morphable LP -> BP -> HP)
  - `5` = `Comb` (Filtre en peigne / résonateur métallique Karplus)
- **`filter1.slope` / `filter2.slope`** : `0` = `12 dB/oct` | `1` = `18 dB/oct` | `2` = `24 dB/oct` | `3` = `36 dB/oct`
- **`filter.routing`** : `0` = `Serial` | `1` = `Parallel` | `2` = `Split`
- **`formant.mode`** : `0` = `Vocal` (AH/OO/EE/EH) | `1` = `Bass` (AW/UH/ER/OH) | `2` = `Choir` (AA/OU/II/AE) | `3` = `Robot` (métallique harmonique)

### D. LFOs (`lfo1..6.*`, `plfo1..2.*`)
- **`category`** : `0` = `DeterministicWave` (utilise `shape`) | `1` = `SampleAndHold` | `2` = `SampleAndGlide` | `3` = `SmoothRandom` | `4` = `RandomWalk` | `5` = `Chaos` | `6` = `BernoulliGate`
- **`trigger_mode`** : `0` = `Free` | `1` = `Retrigger` | `2` = `SyncToPlayhead`
- **`rate_mode`** : `0` = `FrequencyHz` (utilise `rate`) | `1` = `Seconds` (utilise `period_sec`) | `2` = `TempoSync` (utilise `division` + `modifier`)
- **`division`** : `0` = `16 Bars` (64t) | `1` = `8 Bars` (32t) | `2` = `4 Bars` (16t) | `3` = `2 Bars` (8t) | `4` = `1/1` (4t) | `5` = `1/2` (2t) | `6` = `1/4` (1t) | `7` = `1/8` | `8` = `1/16` | `9` = `1/32` | `10` = `1/64` | `11` = `1/128` | `12` = `1/256` | `13` = `1/512`
- **`modifier`** : `0` = `Straight` (x1.0) | `1` = `Dotted` (x1.5) | `2` = `Triplet` (x2/3)

### E. Moteur de Voix, Arpégiateur & Effets (`engine.*`, `arp.*`, `fx.*`)
- **`engine.voice_mode`** : `0` = `Poly` | `1` = `Mono` | `2` = `Legato`
- **`arp.pattern`** : `0` = `Up` | `1` = `Down` | `2` = `UpDown` | `3` = `DownUp` | `4` = `Converge` | `5` = `Diverge` | `6` = `Random` | `7` = `AsPlayed` | `8` = `Chord`
- **`arp.division`** : `0` = `4 Bars` | `1` = `2 Bars` | `2` = `1/1` | `3` = `1/2` | `4` = `1/4` | `5` = `1/8` | `6` = `1/16` | `7` = `1/32` | `8` = `1/64`
- **`arp.modifier`** : `0` = `Straight` | `1` = `Dotted` | `2` = `Triplet`
- **`arp.velocity_mode`** : `0` = `AsPlayed` | `1` = `Accent` | `2` = `RampUp` | `3` = `RampDown`
- **`fx.routing.order`** : `0` = `Dist -> Chorus -> Delay -> Reverb -> Comp` (`0..119`, permutations factorielles des 5 effets)
- **`fx.dist.mode`** : `0` = `Tube` | `1` = `Tape` | `2` = `Diode` | `3` = `HardClip` | `4` = `Wavefold` | `5` = `Bitcrush` | `6` = `Fuzz` | `7` = `Rectify`
- **`fx.chorus.mode`** : `0` = `Classic2Voice` | `1` = `Ensemble4Voice` | `2` = `Flanger` | `3` = `Phaser6Stage` | `4` = `Dimension` | `5` = `Vibrato` | `6` = `BbdVintage`
- **`fx.delay.mode`** : `0` = `Stereo` | `1` = `PingPong` | `2` = `Tape` | `3` = `DualPoly34` | `4` = `GoldenRatio` | `5` = `Diffusion`
- **`fx.delay.division`** : `0` = `1/1` (4t) | `1` = `1/2` (2t) | `2` = `1/4.` (1.5t) | `3` = `1/4` (1t) | `4` = `1/8.` (0.75t) | `5` = `1/8` (0.5t) | `6` = `1/8T` (0.333t) | `7` = `1/16` (0.25t) | `8` = `1/32` (0.125t)
- **`fx.reverb.mode`** : `0` = `Hall` | `1` = `Plate` | `2` = `Shimmer` | `3` = `Freeze` | `4` = `Cathedral` | `5` = `Bloom`
- **`fx.comp.mode`** : `0` = `VcaGlue` | `1` = `OptoSmooth` | `2` = `ConsoleColor` | `3` = `PunchFet`
- **`fx.limiter.mode`** : `0` = `Transparent` | `1` = `Punch` | `2` = `WarmClip`

---

## 4. Dictionnaire des Clés de Paramètres (`"parameters"`) — Partie A

### Oscillateurs (`osc1.*`, `osc2.*`, `sub.*`)
*(Remplacer `<osc>` par `osc1`, `osc2` ou `sub`)*

| Clé | Plage `[Min .. Max]` | Défaut | Unité / Notes |
| :--- | :--- | :--- | :--- |
| `<osc>.shape` | `0.0 .. 13.0` | `osc1`: `2.0`, `osc2`: `1.0`, `sub`: `0.0` | Choice (Forme d'onde) |
| `<osc>.shape_param` | `0.0 .. 1.0` | `0.5` | Paramètre de forme |
| `<osc>.edge_slew` | `0.0 .. 1.0` | `0.1` | Adoucissement des fronts |
| `<osc>.pitch_semis` | `-48.0 .. 48.0` | `0.0` | Demi-tons *(absent sur `sub`)* |
| `<osc>.pitch_cents` | `-100.0 .. 100.0` | `0.0` | Cents *(absent sur `sub`)* |
| `sub.octave_down` | `0.0 .. 1.0` | `0.0` | Toggle : `0.0` = -1 oct, `1.0` = -2 oct *(uniquement `sub`)* |
| `<osc>.pitch_bend_range` | `-24.0 .. 24.0` | `2.0` | Demi-tons |
| `<osc>.phase_offset` | `0.0 .. 1.0` | `0.0` | Phase initiale (`0..360°`) |
| `<osc>.phase_stretch` | `0.1 .. 8.0` | `1.0` | Compression/étirement de phase |
| `<osc>.bend` | `-0.98 .. 0.98` | `0.0` | Courbure de phase |
| `<osc>.fold` | `1.0 .. 12.0` | `1.0` | Wavefolding (`1.0` = off) |
| `<osc>.fold_offset` | `-1.0 .. 1.0` | `0.0` | Asymétrie avant Wavefold |
| `<osc>.skew` | `0.05 .. 0.95` | `0.5` | Symétrie d'onde (`0.5` = neutre) |
| `<osc>.rectify` | `0.0 .. 1.0` | `0.0` | Redressement d'onde |
| `<osc>.unison_voices` | `1.0 .. 8.0` | `1.0` | Voix Unison (`1..8`) |
| `<osc>.unison_detune` | `0.0 .. 1.0` | `0.2` | Désaccordage Unison |
| `<osc>.unison_harmonize` | `0.0 .. 1.0` | `0.0` | Accords Unison (Oct/Quinte/2Oct) |
| `<osc>.unison_spread` | `0.0 .. 1.0` | `0.85` | Largeur stéréo Unison |
| `<osc>.drift` | `0.0 .. 1.0` | `0.0` | Dérive analogique lente |
| `<osc>.feedback_amount` | `-1.0 .. 1.0` | `0.0` | Boucle de rétroaction accordée |
| `<osc>.feedback_transpose` | `-24.0 .. 24.0` | `0.0` | Accordage feedback (demi-tons) |
| `<osc>.feedback_tune` | `-100.0 .. 100.0` | `0.0` | Accordage feedback (cents) |
| `<osc>.level` | `0.0 .. 1.0` | `osc1/2`: `0.8`, `sub`: `0.0` | Niveau de sortie |
| `<osc>.pan` | `-1.0 .. 1.0` | `0.0` | Panoramique (`-1` G .. `+1` D) |

### Noise (`noise.*`), Inter-Osc Mod (`osc_mod.*`), Filtres (`filter*.*`) & Formant (`formant.*`)

| Clé | Plage `[Min .. Max]` | Défaut | Unité / Notes |
| :--- | :--- | :--- | :--- |
| `noise.color` / `rate` / `density` | `-1..1` / `10..24000` / `0..1` | `0.0` / `24000.0` / `1.0` | Couleur, Hz S&H, Densité |
| `noise.resonance` / `drive` | `0..1` / `1..10` | `0.0` / `1.0` | Résonance, Saturation |
| `noise.level` / `pan` | `0..1` / `-1..1` | `0.0` / `0.0` | Niveau, Panoramique |
| `osc_mod.source` / `fm_mode` | `0..1` / `0..2` | `0.0` / `0.0` | Choice (voir §3.B) |
| `osc_mod.fm_depth` | `0.0 .. 1.0` | `0.0` | Profondeur FM / X-Mod |
| `osc_mod.warp_mode` / `warp_depth` | `0..1` / `-1..1` | `0.0` / `0.0` | Choice & Profondeur Warp |
| `osc_mod.amp_mode` / `amp_mix` | `0..1` / `0..1` | `0.0` / `0.0` | Choice & Mix RM/AM |
| `osc_mod.sync_mode` | `0.0 .. 2.0` | `0.0` | Choice (`0`=Off, `1`=Hard, `2`=Soft) |
| `filter<1,2>.enabled` | `0.0 .. 1.0` | `f1`: `1.0`, `f2`: `0.0` | Toggle On/Off |
| `filter<1,2>.type` / `slope` | `0..5` / `0..3` | `0.0` / `0.0` | Choice (voir §3.C) |
| `filter<1,2>.cutoff` | `20.0 .. 20000.0` | `20000.0` | Hz (logarithmique) |
| `filter<1,2>.resonance` / `drive` | `0..1` / `1..10` | `0.0` / `1.0` | Résonance, Pré-drive |
| `filter<1,2>.morph` / `key_track` | `0..1` / `0..1` | `0.0` / `0.0` | Morphing, Key Track |
| `filter<1,2>.env_amount` | `-1.0 .. 1.0` | `0.0` | Modulation directe Env 2 (`±5.5 oct`) |
| `filter<1,2>.cutoff_spread` | `-12.0 .. 12.0` | `0.0` | Décalage stéréo L/R (demi-tons) |
| `filter.routing` | `0.0 .. 2.0` | `0.0` | Choice (`0`=Serial, `1`=Parallel, `2`=Split) |
| `formant.enabled` / `mode` | `0..1` / `0..3` | `0.0` / `0.0` | Toggle, Choice (voir §3.C) |
| `formant.x` / `y` / `shift` | `0..1` / `0..1` / `-24..24` | `0.5` / `0.5` / `0.0` | Voyelle X/Y, Shift (demi-tons) |
| `formant.resonance` / `drive` | `0..1` / `1..6` | `0.5` / `1.0` | Q des 4 bandes, Pré-drive |
| `formant.spread` / `mix` | `0..1` / `0..1` | `0.0` / `1.0` | Dispersion L/R, Dry/Wet |

### Enveloppes (`env1.*`..`env8.*`) & LFOs (`lfo1..6.*`, `plfo1..2.*`)

| Clé | Plage `[Min .. Max]` | Défaut | Unité / Notes |
| :--- | :--- | :--- | :--- |
| `env<2..8>.delay` | `0.0 .. 10.0` | `0.0` | Secondes *(absent sur `env1`)* |
| `env<1..8>.attack` / `hold` | `0.001..10` / `0..5` | `0.01` / `0.0` | Secondes |
| `env<1..8>.decay` / `release` | `0.001..10` / `0.001..15` | `0.3` (`0.35`) / `0.25` | Secondes |
| `env<1..8>.sustain` | `0.0 .. 1.0` | `env1`: `0.8`, `2..8`: `0.0` | Niveau (`0..1`) |
| `<lfo>.category` / `shape` | `0..6` / `0..13` | `0.0` / `0.0` | Choice (voir §3.A et §3.D) |
| `<lfo>.shape_param` / `edge_slew` | `0..1` / `0..1` | `0.5` / `0.0` | Paramètre de forme, Slew |
| `<lfo>.rate_mode` / `rate` | `0..2` / `0.01..100` | `0.0` / `1.0` | Choice (`0`=Hz), Hz |
| `<lfo>.period_sec` | `0.002 .. 60.0` | `1.0` | Secondes (`rate_mode=1`) |
| `<lfo>.division` / `modifier` | `0..13` / `0..2` | `6.0` / `0.0` | Choice (`rate_mode=2`, `6`=1/4) |
| `<lfo>.depth` / `trigger_mode` | `0..1` / `0..2` | `1.0` / `1.0` | Amplitude, Choice (`1`=Retrigger) |
| `<lfo>.phase_offset` / `phase_stretch` | `0..1` / `0.1..8` | `0.0` / `1.0` | Phase initiale, Étirement |
| `<lfo>.phase_skew` / `bend` | `0.05..0.95` / `-0.98..0.98` | `0.5` / `0.0` | Symétrie *(clé `phase_skew`)*, Courbure |
| `<lfo>.fold` / `fold_offset` / `rectify` | `1..12` / `-1..1` / `0..1` | `1.0` / `0.0` / `0.0` | Wavefolding, Offset, Redressement |
| `<lfo>.fade_in` / `output_slew` | `0..10` / `0..500` | `0.0` / `0.0` | Secondes, Lissage ms |
| `<lfo>.bipolar` / `one_shot` | `0..1` / `0..1` | `1.0` / `0.0` | Toggles (`1`=Bipolaire, `0`=Loop) |
---

## 5. Dictionnaire des Clés de Paramètres (`"parameters"`) — Partie B

### Spatial, Moteur, Arpégiateur & Macros

| Clé | Plage `[Min .. Max]` | Défaut | Unité / Notes |
| :--- | :--- | :--- | :--- |
| `spatial.width` / `random_pos` | `0..2` / `0..1` | `1.0` / `0.0` | Largeur stéréo, Dispersion voix |
| `master.gain` | `0.0 .. 1.5` | `0.8` | Gain général |
| `engine.voice_mode` / `max_polyphony` | `0..2` / `1..16` | `0.0` / `16.0` | Choice (`0`=Poly), Voix max |
| `arp.enabled` / `latch` | `0..1` / `0..1` | `0.0` / `0.0` | Toggles On/Off, Hold |
| `arp.pattern` / `division` / `modifier` | `0..8` / `0..8` / `0..2` | `0.0` / `6.0` / `0.0` | Choices (`6.0` = `1/16`) |
| `arp.octaves` / `gate` / `swing` | `1..4` / `0.05..1` / `0..0.75` | `1.0` / `0.5` / `0.0` | Octaves, Gate, Swing |
| `arp.velocity_mode` | `0.0 .. 3.0` | `0.0` | Choice (voir §3.E) |
| `macro.1` .. `macro.4` | `0.0 .. 1.0` | `0.0` | Valeur initiale des 4 Macros |

### Rack d'Effets Maître (`fx.*`)

| Clé | Plage `[Min .. Max]` | Défaut | Unité / Notes |
| :--- | :--- | :--- | :--- |
| `fx.routing.order` | `0.0 .. 119.0` | `0.0` | Permutation des 5 effets réordonnables |
| `fx.dist.enabled` / `mode` | `0..1` / `0..7` | `0.0` / `0.0` | Toggle, Choice (`0`=Tube..`7`=Rectify) |
| `fx.dist.drive` / `tone` / `bias` / `mix` | `1..20` / `200..18000` / `0..1` / `0..1` | `2.5` / `8500` / `0` / `0.5` | Drive, Hz, Bias, Dry/Wet |
| `fx.chorus.enabled` / `mode` | `0..1` / `0..6` | `0.0` / `0.0` | Toggle, Choice (`0`=Classic..`6`=BBD) |
| `fx.chorus.rate` / `depth` / `feedback` | `0.05..8` / `0..1` / `-0.85..0.85` | `0.65` / `0.45` / `0.15` | Hz, Profondeur, Feedback |
| `fx.chorus.spread` / `mix` | `0..1` / `0..1` | `0.5` / `0.45` | Déphasage L/R, Dry/Wet |
| `fx.delay.enabled` / `mode` / `sync` | `0..1` / `0..5` / `0..1` | `0.0` / `1.0` / `1.0` | Toggle, `1`=PingPong, `1`=Sync |
| `fx.delay.time_ms` / `division` | `10..2000` / `0..8` | `375.0` / `4.0` | ms, Choice (`4.0` = `1/8.`) |
| `fx.delay.feedback` / `tone` / `mod` / `mix` | `0..0.95` / `300..16000` / `0..1` / `0..1` | `0.42` / `5500` / `0` / `0.35` | Feedback, Hz, Wow/Flutter, Mix |
| `fx.reverb.enabled` / `mode` | `0..1` / `0..5` | `0.0` / `0.0` | Toggle, Choice (`0`=Hall..`5`=Bloom) |
| `fx.reverb.size` / `pre_delay` / `damping` | `0.05..1` / `0..0.15` / `0..1` | `0.62` / `0.015` / `0.45` | Taille, Sec, Amortissement |
| `fx.reverb.width` / `low_cut` / `mix` | `0..1` / `20..600` / `0..1` | `0.90` / `85.0` / `0.32` | Largeur, Hz, Dry/Wet |
| `fx.comp.enabled` / `mode` | `0..1` / `0..3` | `0.0` / `0.0` | Toggle, Choice (`0`=VCA..`3`=FET) |
| `fx.comp.threshold` / `ratio` / `attack` | `-30..0` / `1.5..10` / `0.5..80` | `-12.0` / `3.0` / `10.0` | dB, Ratio, ms |
| `fx.comp.makeup` / `mix` | `0..12` / `0..1` | `0.0` / `1.0` | dB, Parallel Mix |
| `fx.limiter.enabled` / `mode` | `0..1` / `0..2` | `1.0` / `0.0` | Toggle (`1` défaut), Choice |
| `fx.limiter.threshold` / `ceiling` | `-24..0` / `-12..0` | `-2.0` / `-0.3` | dB, dB |
| `fx.limiter.release` / `stereo_link` | `0.01..0.5` / `0..1` | `0.08` / `1.0` | Sec, Couplage L/R |

---

## 6. Matrice de Modulation (`"modulations"`) & Règles Sound Design

- **26 Sources valides** : `"env1"`..`"env8"`, `"lfo1"`..`"lfo6"`, `"plfo1"`, `"plfo2"`, `"velocity"`, `"mod_wheel"`, `"pitch_wheel"`, `"channel_aftertouch"`, `"poly_aftertouch"`, `"note"`, `"macro1"`..`"macro4"`.
- **Gain Staging** : Garder les niveaux cumulés (`osc1.level` + `osc2.level` + `sub.level`) autour de `0.45..0.75` pour éviter de saturer le limiteur maître.
- **Macros** : Toujours câbler `macro1`..`macro4` et nommer `"macro_labels"` (4 chaînes courtes).

### Exemple Minimal Fonctionnel (Glass FM Pluck)
```json
{
  "header": { "version": "0.1.0", "build": "dev", "schema_version": 2 },
  "meta": {
    "name": "Glass FM Pluck", "author": "Shield AI", "category": "Pluck",
    "notes": "Pluck FM cristallin avec délai Ping-Pong.", "tags": ["fm", "pluck", "bell"], "favorite": false
  },
  "macro_labels": ["Brightness", "FM Bell", "Shimmer", "Delay"],
  "parameters": {
    "osc1.shape": 0.0, "osc1.level": 0.75, "osc2.shape": 0.0, "osc2.pitch_semis": 19.0, "osc2.level": 0.0,
    "osc_mod.fm_depth": 0.12, "filter1.type": 2.0, "filter1.slope": 2.0, "filter1.cutoff": 650.0,
    "filter1.resonance": 0.22, "filter1.key_track": 0.5, "env1.attack": 0.002, "env1.decay": 0.65,
    "env1.sustain": 0.0, "env1.release": 0.45, "env2.attack": 0.001, "env2.decay": 0.28,
    "fx.delay.enabled": 1.0, "fx.delay.mix": 0.25, "fx.reverb.enabled": 1.0, "fx.reverb.mix": 0.22
  },
  "modulations": [
    { "source": "env2", "destination": "filter1.cutoff", "depth": 0.42, "enabled": true },
    { "source": "env2", "destination": "osc_mod.fm_depth", "depth": 0.35, "enabled": true },
    { "source": "macro1", "destination": "filter1.cutoff", "depth": 0.5, "enabled": true },
    { "source": "macro2", "destination": "osc_mod.fm_depth", "depth": 0.6, "enabled": true },
    { "source": "macro3", "destination": "fx.reverb.mix", "depth": 0.45, "enabled": true },
    { "source": "macro4", "destination": "fx.delay.mix", "depth": 0.45, "enabled": true }
  ]
}
```
