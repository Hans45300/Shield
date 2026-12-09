# Shield — Règles d'Architecture, DSP et Multi-Plateforme

Ce document constitue la référence technique officielle du projet **Shield**. Il regroupe les règles d'architecture logicielle, de compilation multi-plateforme et d'implémentation DSP temps réel.

---

## 1. Discipline Architecturale (Les 3 Piliers)

Toute nouvelle fonctionnalité doit respecter et renforcer les trois piliers fondateurs de Shield :
1. **Shape Engine Unifié :** Oscillateurs, LFO, MSEG et sources temporelles partagent le même pipeline `Base Shape -> Shape Processor Chain -> Output Shape`.
2. **Modulation Unifiée :** Toutes les sources utilisent les mêmes règles de routage, de résolution et d'édition.
3. **Manipulation Graphique Directe :** Toute transformation sonore possède une représentation visuelle temps réel manipulable directement à la souris, les potentiomètres servant au réglage fin.

---

## 2. Découpage Modulaire & Dépendances (`src/`)

L'architecture repose sur 9 modules isolés. Toute dépendance circulaire ou remontante est interdite et bloquée par CMake.

```text
           [ app ]  (Assemblage JUCE AudioProcessor / Editor)
          /   |   \
         v    v    v
      [ui] [audio] [presets]

        |    / \      |
        |   v   v     |
        | [dsp] [modulation]

        |   \     /   |
        v    v   v    v
         [ parameters ]
               |
               v
        [ common / platform ]
```

### Matrice des responsabilités

| Module | Rôle | Interdictions strictes |
| :--- | :--- | :--- |
| **`common`** | Types de base (`Sample`), abstractions SIMD (`Simd.h`), helpers mathématiques, primitives lock-free. | Aucune dépendance vers les autres dossiers `src/` ni vers JUCE. |
| **`platform`** | Détection OS, chemins système, stacktraces (`cpptrace`). | Aucune logique DSP, audio ou UI. |
| **`parameters`** | *Parameter Store*, IDs uniques, métadonnées, valeurs atomiques, structures des *Snapshots*. | Aucun traitement audio (`dsp`) ni affichage (`ui`). |
| **`dsp`** | *Shape Engine* (*Base Shapes*, *Shape Processors*), filtres, *Spatial Engine*. | Ne doit **jamais** inclure `modulation`, `audio` ou `ui`. |
| **`modulation`** | Sources (AHDSR, DAHDSR, MSEG, LFO, Random, Chaos, Slew, Macros) et résolution. | Ne dépend pas de `audio` ou `ui`. Peut réutiliser `dsp` (*Shape Engine*). |
| **`audio`** | Gestion des voix (1 à 16), orchestration `Modulation -> DSP`, publication des *Snapshots*. | Aucune dépendance vers `ui` ou `presets`. |
| **`presets`** | Sérialisation JSON (`nlohmann/json`), gestion des schémas et migrations de version. | Lit et écrit uniquement dans `parameters` et `common`. |
| **`ui`** | Composants vectoriels JUCE, *Direct Manipulation*, consommation des *Snapshots*. | Aucun accès direct aux structures temps réel (`audio`, `modulation`). |
| **`app`** | Point d'entrée plugin (`PluginProcessor`, `PluginEditor`), formats VST3 / AU / Standalone. | Seul module autorisé à assembler l'ensemble. |

---

## 3. DSP Rules (Règles d'Implémentation Audio)

### SIMD First
- Tout nouvel algorithme DSP doit être conçu dès le départ pour être vectorisable.
- Écrire les fonctions mathématiques de base en `template <typename T>` avec les primitives `xsimd` afin qu'un même code traite les registres vectoriels (`simd::Batch<Sample>`) et les scalaires (`Sample`).

### Cache Friendly
- Limiter au maximum les accès mémoire indirects (pointeurs dispersés, indirections multiples, tables éclatées).
- Privilégier les tableaux contigus (`std::array`, buffers pré-alloués alignés) et les structures de données linéaires (SoA — *Structure of Arrays* plutôt que AoS lorsque pertinent pour le SIMD).

### Audio Rate Aware
- Les paramètres supportant la modulation à la fréquence d'échantillonnage (*audio-rate*) doivent être **explicitement identifiés** dans l'architecture et le `Parameter Store` :
  - `Pitch`
  - `Phase`
  - `Phase Stretch`
  - `Bend`
  - `Fold`
  - `Filter Cutoff`
- Ces paramètres reçoivent des buffers résolus par échantillon et par voix, tandis que les paramètres de contrôle (*control-rate*) sont évalués par bloc.

### Deterministic Processing
- Aucun comportement aléatoire non reproductible dans le moteur audio.
- Tous les générateurs pseudo-aléatoires (sources *Random*, *Chaos*, *Voice Random Position*) doivent utiliser des PRNG déterministes explicitement initialisés (seed reproductible par voix ou par preset) afin de garantir un rendu identique lors d'un export offline (bounce/freeze) et lors des tests unitaires.

### Allocation Rules & Temps Réel Strict
Interdiction absolue dans le thread audio de :
- `new` / `delete`
- `malloc` / `free`
- `std::vector::resize` / `push_back` (toute réallocation dynamique)
- Verrous bloquants (`std::mutex`, `std::lock_guard`, `std::condition_variable`)
- Appels système, accès disque ou journalisation (`spdlog`, `cpptrace`)

Toutes les communications inter-threads reposent exclusivement sur des structures atomiques (`std::atomic`), des files lock-free (`moodycamel::ConcurrentQueue`) et des **Snapshots immuables** pré-alloués.

---

## 4. Hygiène SIMD Portable (`xsimd`)

Le moteur DSP doit compiler et s'exécuter indifféremment sur **ARM64 (NEON, 4 floats)**, **x86_64 (SSE2, 4 floats)** et **x86_64 (AVX2, 8 floats)**.

### Règle A — Abstraction obligatoire via `common/Simd.h`
- Ne jamais utiliser directement `xsimd::avx2`, `xsimd::neon` ou des largeurs de registres codées en dur (`4` ou `8`).
- Toujours utiliser les alias de `shield::simd` :
  - `simd::Batch<Sample>` : registre vectoriel natif.
  - `simd::Mask<Sample>` : masque booléen vectoriel.
  - `simd::kWidth` : nombre d'éléments par registre.
  - `simd::kAlignment` : alignement mémoire requis en octets.

### Règle B — Alignement mémoire systématique
Tout buffer interne utilisé dans le pipeline DSP doit être aligné sur la frontière matérielle :
```cpp
alignas(simd::kAlignment) std::array<Sample, kMaxBlockSize> buffer{};
```

### Règle C — Boucle vectorielle + reliquat scalaire
Les DAWs pouvant fournir des tailles de blocs arbitraires (non multiples de `simd::kWidth`), toute boucle de traitement audio doit suivre ce motif :
```cpp
std::size_t i = 0;
const std::size_t vecEnd = numSamples - (numSamples % simd::kWidth);

// 1. Traitement vectorisé
for (; i < vecEnd; i += simd::kWidth) {
    auto x = simd::load(&input[i]);
    auto y = processSample(x);
    simd::store(&output[i], y);
}

// 2. Reliquat scalaire (0 à kWidth - 1 échantillons)
for (; i < numSamples; ++i) {
    output[i] = processSample(input[i]);
}
```

---

## 5. Règles CMake & Multi-Plateforme (Windows / Linux / macOS)

1. **Isolation par cibles :** Chaque sous-dossier de `src/` est déclaré en bibliothèque `STATIC` (ou `INTERFACE` tant qu'il ne contient que des `.h`) avec visibilité `PUBLIC` / `PRIVATE` explicite.
2. **Compilateurs & Encodage :**
   - Standard **C++20** strict (`CMAKE_CXX_EXTENSIONS OFF`).
   - Encodage source **UTF-8** forcé (`/utf-8` sous MSVC).
   - Warnings élevés (`/W4` sous MSVC, `-Wall -Wextra -Wpedantic` sous GCC/Clang) isolés des bibliothèques tierces (`/external:W0`).
   - `CMAKE_POSITION_INDEPENDENT_CODE ON` obligatoire pour lier des cibles `STATIC` dans des plugins `.vst3` / `.component`.
3. **Portabilité CPU & Binaires :**
   - **Ne jamais forcer `-march=native` ou `/arch:AVX2` par défaut** afin de préserver la compatibilité avec macOS Universal Binary (`arm64;x86_64`), Windows ARM64 et les processeurs x86 plus anciens.
   - `cpptrace` et les dépendances internes sont liés statiquement pour éviter toute dépendance à des `.dll`/`.so`/`.dylib` externes dans les DAWs.
4. **Casse des fichiers :** Respecter strictement la casse exacte dans les `#include` (ex. `#include "common/Simd.h"`) pour garantir la compilation sous Linux et macOS.
