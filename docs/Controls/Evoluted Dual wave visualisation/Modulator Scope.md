Rôle : Architecte logiciel C++20 / JUCE 9 spécialisé dans les moteurs audio temps réel et frameworks UI.

Contexte :
Dans mon framework UI audio "Shield" (`namespace shield::ui`), je souhaite concevoir un composant oscilloscope universel nommé `ShieldScope`.
Il doit pouvoir servir aussi bien pour :
1. La sortie générale stéréo/mono du synthétiseur (Master Out, haute fréquence, transitoires rapides).
2. Le suivi historique des modulateurs lents (LFO, S&H, enveloppes, chaos).

Contraintes techniques strictes :
- C++20 (`std::span`, `std::atomic`, `std::array`), JUCE 9 (Windows / macOS, standalone et plugins VST3/AU).
- Rendu CPU uniquement (optimisé pour le software renderer SIMD de JUCE 9).
- Zéro allocation dynamique dans `processBlock` et dans `paint()`.
- Économie CPU stricte : arrêt total des traitements DSP et du rafraîchissement UI lorsque `!isShowing()` via `std::atomic<bool> isActive`.
- Aucun singleton.

Architecture demandée :

1. `ScopeBridge` (Pont DSP -> UI Lock-Free avec décimation intégrée) :
   - Stocke un anneau pré-alloué de `kCapacity = 1024` points de type `PeakSample { float minL, maxL, minR, maxR; }` (évite tout aliasing visuel sur les signaux audio rapides tout en gardant un buffer léger).
   - Paramètre configurable `samplesPerBucket` :
     * Pour le Master Audio : ex. `64` ou `128` samples audio par bucket (capture l'enveloppe exacte des transitoires).
     * Pour un LFO : ex. `256` ou `512` samples par bucket (capture plusieurs secondes d'historique lent).
   - Méthodes RT-safe appelables depuis `processBlock` :
     * `pushStereoBlock(const float* left, const float* right, int numSamples)`
     * `pushMonoBlock(const float* data, int numSamples)`
     * `pushSingleValue(float value)` (pour un LFO calculé à taux réduit).
   - Vérifie `if (!isActive.load(std::memory_order_relaxed)) return;` dès la première ligne pour consommer 0 % de CPU quand le composant est masqué.

2. `ShieldScope` (Composant JUCE 9) :
   - Modes d'affichage (`ScopeMode`) :
     * `RollingMono` : Défilement continu de droite à gauche (idéal LFO / Modulateurs).
     * `RollingStereo` : Défilement continu superposant L et R (idéal Master Out / Dynamique).
     * `TriggeredAudio` : Oscilloscope haute fréquence avec détection de front montant (Rising Zero-Crossing + hystérésis) pour inspecter la forme d'onde finale du synthétiseur.
   - Gestion automatique de la visibilité (`visibilityChanged()`, `parentHierarchyChanged()`) pilotant `juce::VBlankAttachment` et `bridge.isActive`.
   - Rendu CPU moderne : fond sombre, grille calibrée (0 dB / ±1.0 et ±0.5), remplissage en polygone Min/Max translucide (ruban d'enveloppe sans crénelage) et tracé central net avec léger halo.
   - Contrôles intégrés dans l'API : zoom vertical (gain d'affichage), échelle temporelle (nombre de points visibles), couleur d'accentuation, mode stéréo/mono, et fonction `setFrozen(bool)`.

Mission :
1. Explique brièvement comment la décimation Min/Max par bucket préserve les transitoires audio sans surcharger le rendu CPU.
2. Génère les fichiers complets `ScopeBridge.h`, `ShieldScope.h` et `ShieldScope.cpp` prêts à compiler sous JUCE 9 / C++20.
3. Fournis deux exemples courts d'intégration :
   - Sur la sortie Master stéréo dans `AudioProcessor::processBlock`.
   - Sur un LFO S&H pour afficher son historique sur 4 secondes.
