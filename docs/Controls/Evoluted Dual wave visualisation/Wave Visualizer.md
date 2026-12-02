Rôle : Architecte logiciel C++20 / JUCE 9 spécialisé dans les interfaces de synthétiseurs modernes.

Contexte :
Dans mon framework UI audio "Shield" (`namespace shield::ui`), je souhaite concevoir un composant unifié de visualisation nommé `ShieldWaveVisualizer`, utilisable à la fois pour les **oscillateurs** et les **LFO**.
Dans mon synthétiseur, les LFO utilisent les mêmes moteurs de formes d'ondes, tables d'ondes (wavetables) et déformations (skew, fold, morphing, S&H) que les oscillateurs. L'approche visuelle (inspirée de Helm / HelmBoy) consiste à afficher le cycle complet de la forme d'onde avec ses déformations, et pour les LFO, d'y superposer un point lumineux temps réel indiquant la position exacte à l'instant T.

Contraintes techniques strictes :
- C++20 (`std::span`, `std::atomic`, `std::array`), JUCE 9 (Windows / macOS, standalone et plugins VST3/AU).
- Rendu CPU uniquement (optimisé pour le software renderer SIMD de JUCE 9).
- Zéro allocation dynamique dans `processBlock` et dans `paint()`.
- Économie CPU stricte : arrêt total des copies DSP et du rafraîchissement UI lorsque `!isShowing()` via un flag atomique `isActive`.
- Aucun singleton.

Architecture demandée :

1. `WaveVisualBridge` (Pont DSP <-> UI 100% Lock-Free & Agnostique) :
   - **Forme de base (Base Layer)** : Buffer de `kResolution = 256` floats représentant la forme pure avec ses déformations (wavetable, morphing, skew, S&H). Agnostique au moteur DSP : rempli via un callback/evaluator fourni par le synthétiseur (`updateBaseWave()`), déclenché soit sur changement de paramètre (`BaseMode::Static`), soit en continu lorsque visible (`BaseMode::Dynamic`, idéal pour les S&H et générateurs aléatoires).
   - **Forme modulée (Ghost Layer)** : Triple-Buffer lock-free de `256` floats recevant depuis le thread audio le cycle complet APRÈS modulations (FM, PWM, modulation de morphing ou d'amplitude).
   - **Suivi instant T (Playhead LFO)** :
     * `std::atomic<bool> playheadEnabled` (`false` pour oscillateur, `true` pour LFO).
     * `std::atomic<float> currentPhase` (`0.0f` à `1.0f`).
     * `std::atomic<float> currentOutputValue` (`-1.0f` à `+1.0f`, valeur réelle de sortie après modulations).
   - **Contrôle de visibilité** : `std::atomic<bool> isActive` mis à jour automatiquement par l'UI. Le DSP teste `if (!bridge.isActive.load(std::memory_order_relaxed)) return;` pour consommer 0 % de CPU quand le composant est masqué.

2. `ShieldWaveVisualizer` (Composant JUCE 9) :
   - Gestion automatique du cycle de vie via `visibilityChanged()` et `parentHierarchyChanged()` pour activer/désactiver le `juce::VBlankAttachment` et mettre à jour `bridge.isActive`.
   - Rendu CPU en 4 couches :
     a) Fond sombre, grille subtile et ligne centrale zéro.
     b) **Calque modulé (Translucide)** : `juce::Path` rempli avec un dégradé vertical très doux (`alpha ~ 0.15`) et un contour semi-transparent (`alpha ~ 0.45`).
     c) **Calque de base (Net)** : `juce::Path` contrasté (`2.0f px`) avec léger halo lumineux (glow).
     d) **Curseur Instant T (si `playheadEnabled == true`)** : Une fine ligne verticale repère à `currentPhase` et un point lumineux (avec halo) placé aux coordonnées `(currentPhase, currentOutputValue)` qui glisse de manière fluide le long de l'onde modulée.
   - Interaction souris optionnelle (drag horizontal/vertical pour piloter un paramètre comme le morphing ou la position de wavetable, avec callback).

Mission :
1. Explique brièvement le fonctionnement du Triple-Buffer lock-free et de la synchronisation de visibilité `isShowing()`.
2. Génère les fichiers complets `WaveVisualBridge.h`, `ShieldWaveVisualizer.h` et `ShieldWaveVisualizer.cpp` prêts à compiler sous JUCE 9 / C++20.
3. Fournis deux exemples concrets et courts d'intégration :
   - Un **Oscillateur Wavetable** (avec morphing modulé, sans playhead).
   - Un **LFO S&H / Déformable** (avec mise à jour dynamique des paliers S&H et suivi du point lumineux à l'instant T).
