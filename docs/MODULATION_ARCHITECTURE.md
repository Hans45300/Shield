# Shield — Spécification Technique : Matrice de Modulation Universelle & UI Directe

Ce document définit l'architecture cible du système de modulation de **Shield**, conçue pour supporter un grand nombre de sources (2 Oscillateurs, Sub, Noise, 6 LFO mono, 2 LFO poly, 6 Enveloppes, contrôleurs MIDI/MPE) et une quantité quasi illimitée de routages simultanés sans dette technique ni allocation temps réel.

---

## 1. Principes Fondamentaux (Alignement Architecture Shield)

1. **Architecture Orientée Données (*Data-Driven*) :** Aucun paramètre ne doit nécessiter de code spécifique dans `AudioEngine` ou `ModulationMatrix` pour devenir modulable. Tout paramètre enregistré dans `ParameterStore` (sauf les commutateurs discrets non modulables) est automatiquement une cible valide.
2. **Audio-Rate Native & SIMD First :** Toutes les modulations actives sont évaluées échantillon par échantillon sur des buffers alignés (`alignas(simd::kAlignment)`), vectorisés via `shield::simd`.
3. **Zero Allocation & Lock-Free :** Aucune allocation dynamique (`new`, `std::vector::push_back`) ni verrou (`std::mutex`) sur le thread audio.
4. **Coût Proportionnel aux Connexions Actives :** Que la capacité maximale soit de 256 ou 512 connexions, le coût CPU d'un bloc audio dépend uniquement du nombre K de connexions réellement actives (O(K)).

---

## 2. Architecture DSP : Active Target Buffer Pool

Pour éviter de déclarer manuellement un buffer par paramètre dans `AudioEngine`, `ModulationMatrix` gère un **pool fixe de buffers alignés pré-alloués** et un tableau d'indexation directe par `ParamId`.

### A. Structures de Données Temps Réel

```text
ModulationRoutingTable (256 slots lock-free)
       │
       ▼  (Passe unique par bloc et par voix)
ModulationMatrix::evaluateVoice(sources, numSamples)
       │
       ├─► Pioche un buffer libre dans BufferPool[128] pour chaque ParamId modulé
       ├─► Accumule en SIMD toutes les sources pointant vers ce ParamId
       ├─► Applique le scaling (Linéaire ou Logarithmique en octaves pour FrequencyHz)
       └─► Remplit la table de pointeurs : targetBuffers_[ParamId] -> const Sample* (ou nullptr)
```

### B. Règles d'Évaluation et d'Échelle

* **Court-circuit natif (`nullptr`) :** Pour tout `ParamId` qui n'est ciblé par aucun slot actif, `targetBuffers_[id]` vaut `nullptr`. Les modules DSP (`Oscillator`, `SvfFilter`, `ShapeEngine`, `AdvancedLfo`) conservent ainsi leur chemin rapide sans boucle inutile.
* **Accès unifié côté DSP :**
  * **Cibles *Audio-Rate* :** `const Sample* buf = matrix.getBuffer(ParamId::Osc1Fold);`
  * **Cibles scalaires par bloc :** `Sample val = matrix.getBlockValue(ParamId::Filter1Resonance, baseVal);` (lit `buf[0]` si `buf != nullptr`, sinon retourne `baseVal` en $O(1)$).
* **Échelles de modulation par `DisplayMode` :**
  * **`FrequencyHz` :** Modulation exponentielle en octaves sur $\log_2(f_{\max} / f_{\min})$ :
    $$f_{\text{mod}} = \text{clamp}\Big(f_{\text{base}} \times 2^{\sum (\text{src}_i \times \text{depth}_i \times \text{octRange})},\; f_{\min},\; f_{\max}\Big)$$
  * **Autres modes (`Percentage`, `Linear`, `Semitones`, `Cents`, `TimeSec`) :** Addition linéaire bornée sur $(v_{\max} - v_{\min})$ avec clamping SIMD final dans $[v_{\min}, v_{\max}]$.

### C. Sources Polyphoniques vs Monophoniques (Global)

Lors du passage aux LFO polyphoniques et aux enveloppes multiples, `VoiceModSources` expose un tableau indexé par `ModSource` (`std::array<const Sample*, kNumModSources>` et `std::array<Sample, kNumModSources>`):
* **Sources par voix (*Poly*) :** `Env1..Env6`, `PolyLfo1..2`, `Velocity`, `Keytrack`, `NoteRandom`, `Aftertouch`.
* **Sources globales (*Mono*, calculées une fois par bloc avant la boucle des voix) :** `MonoLfo1..6`, `ModWheel`, `PitchBend`, `Macro1..4`.

---

## 3. Spécification UI : Routage Visuel Direct (Façon Vital / HelmBoy)

À terme, la `ModulationBar` tabulaire est remplacée par une **interaction directe sur l'interface** (tout en conservant la visibilité permanente sur un seul écran).

### A. Pastilles de Sources (*Drag-and-Drop*)
* Chaque source de modulation (`ENV 1..6`, `LFO 1..8`, `VEL`, `MOD`, `KEY`) affiche une **pastille glissable** (*Mod Source Badge*) dans son en-tête.
* **Geste :** Glisser-déposer une pastille source directement sur n'importe quel potentiomètre (`Slider`) de l'interface crée immédiatement une connexion dans `ModulationRoutingTable` (ou sélectionne la connexion existante entre cette source et cette cible).

### B. Anneaux Concentriques & Pastilles de Profondeur sur les Potentiomètres
Lorsqu'un potentiomètre est modulé :
1. **Anneaux multiples ou colorés :** `ShieldLookAndFeel` affiche l'arc ambré de la somme des modulations actives (et, au survol d'une source précise, met en évidence la contribution de cette source).
2. **Contrôle direct de `Depth` :**
   * Un petit indicateur/badge apparaît sous ou autour du potentiomètre lorsqu'il possède au moins une modulation.
   * **Clic + Glisser vertical** sur ce badge ajuste directement la profondeur `depth` (`[-1.0, +1.0]`).
   * **Clic droit** ouvre un menu contextuel listant toutes les modulations attachées à ce bouton (`Bypass`, `Invert Polarity`, `Remove Modulation`, `Clear All`).

### C. Prévisualisation Temps Réel dans `ShapeView`
* Chaque `ShapeView` (Oscillateurs et LFOs) maintient un drapeau événementiel `hasModulatedParams_` mis à jour uniquement lorsqu'une connexion est ajoutée, modifiée ou supprimée sur l'un de ses 8 paramètres de forme (`ShapeParam`, `EdgeSlew`, `PhaseOffset`, `PhaseStretch`, `Skew`, `Bend`, `Fold`, `Rectify`).
* Lorsqu'il est actif, la courbe ambrée superposée reflète en temps réel la déformation exacte de la forme d'onde.

---

## 4. Plan de Migration Incrémental

1. **Étape 1 (`ModulationTypes.h` & `ModulationMatrix.h`) :** Implémenter `ModulationBufferPool` (128 buffers alignés), étendre `ModulationRoutingTable` à 256 slots avec indexation rapide des slots actifs, et unifier `evaluateVoice(...)`.
2. **Étape 2 (`AudioEngine.h` & `StereoVoice.h`) :** Supprimer les buffers individuels (`modPitchBuf_`, `modBendBuf_`, etc.) et passer directement le pointeur `const ModulationMatrix*` dans `VoiceBlockParams` pour un accès générique `getBuffer(ParamId)` / `getBlockValue(ParamId)`.
3. **Étape 3 (Tests Catch2 `ModulationMatrixTests.cpp`) :** Valider le routage simultané de 32+ destinations sur une même voix, l'épuisement gracieux du pool sans crash ni allocation, et la cohérence linéaire/logarithmique.
4. **Étape 4 (UI Drag & Drop) :** Créer `ModSourceBadge` et l'overlay de routage direct sur les `juce::Slider` pour remplacer progressivement `ModulationBar`.
