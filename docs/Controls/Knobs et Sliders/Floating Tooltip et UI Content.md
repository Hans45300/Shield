Rôle : Architecte logiciel C++20 / JUCE 9 spécialisé dans l'UX des interfaces audio modernes.

Contexte :
Dans mon framework UI audio "Shield" (`namespace shield::ui`), je souhaite privilégier un affichage contextuel par bulle flottante plutôt qu'une barre d'état globale.
Cela permet d'avoir des contrôles très compacts (sans label permanent sur les petits potentiomètres) tout en offrant un retour immédiat et intuitif au format "Nom : Valeur" exactement à l'endroit du regard.

Contraintes techniques strictes :
- C++20, JUCE 9 (Windows / macOS, standalone et plugins VST3/AU).
- Rendu CPU uniquement (optimisé SIMD JUCE 9), coins arrondis, ombre portée légère et bordure subtile cohérente avec `ShieldTheme`.
- Instance unique `ShieldFloatingTooltip` ajoutée en enfant du composant racine (`AudioProcessorEditor` / `ShieldRootComponent`) afin de n'être jamais rognée par les conteneurs parents.
- Aucun singleton, zéro allocation dynamique pendant le drag.

Fonctionnalités requises :

1. `ShieldFloatingTooltip` (Bulle contextuelle intelligente) :
   - **Mode Lecture (Hover & Drag)** :
     * Affiche le texte formaté `"Nom du contrôle : Valeur"` (ex: `"Filter Cutoff : 1.24 kHz"`) avec typographie différenciée (nom en gris clair, valeur en blanc/accentué).
     * `setInterceptsMouseClicks(false, false)` en mode lecture pour ne jamais interférer avec la souris ou les contrôles voisins.
     * Délai d'apparition doux au premier survol (~200 ms), puis mise à jour instantanée (0 ms) lors du passage vers un contrôle voisin ou dès le début d'un `mouseDown`/`mouseDrag`.
   - **Positionnement automatique Anti-Débordement** :
     * Se centre par défaut au-dessus du contrôle actif (`bounds.getCentreX()`, `bounds.getY() - margin`).
     * Bascule automatiquement en dessous si proche du bord supérieur du composant racine, et se recadre horizontalement si proche des bords gauche/droit.
   - **Mode Saisie Directe (Clic droit sur le contrôle)** :
     * Lorsqu'un contrôle déclenche l'édition directe (via clic droit), la bulle reste ancrée au même endroit, active `setInterceptsMouseClicks(true, true)` et affiche un `juce::TextEditor` compact pré-rempli avec la valeur actuelle sélectionnée.
     * Supporte les suffixes intelligents (`k`, `m`, `Hz`, `dB`, `%`, `ms`) : `Entrée` valide et met à jour le contrôle, `Échap` ou perte de focus annule et repasse en mode lecture.

2. `ShieldUIContext` (Arbitre d'interactions sans singleton) :
   - Gère la machine à états (`Normal`, `AssigningModulation`, `EditingValueText`, `InspectingModulations`).
   - Reçoit les notifications `notifyControlHovered`, `notifyControlDragged`, `notifyControlExited` et `requestDirectValueEdit` depuis n'importe quel `ShieldKnob` ou `ShieldSlider`.
   - Suspend automatiquement la bulle flottante si le popover d'inspection des modulations (`TargetModulationPopover`) est ouvert.

Mission :
1. Explique brièvement comment la gestion de `setInterceptsMouseClicks` et du placement relatif au composant racine (`getLocalPoint`) garantit l'absence de clignotement et de rognage.
2. Génère les fichiers complets `ShieldUIContext.h`, `ShieldFloatingTooltip.h` et `ShieldFloatingTooltip.cpp` prêts à compiler sous JUCE 9 / C++20.
