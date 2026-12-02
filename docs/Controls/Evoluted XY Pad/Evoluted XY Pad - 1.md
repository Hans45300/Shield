Rôle : Architecte logiciel senior spécialisé en C++20, frameworks UI audio temps réel et JUCE 9.

Contexte :
Je développe un framework UI audio nommé "Shield" (namespace `shield::ui`). Je veux concevoir un composant réutilisable nommé `AdvancedXYPad` destiné aux synthétiseurs, effets audio et outils de modulation. L'objectif est de dépasser le contrôle XY classique en proposant un comportement gestuel et physique avancé (inspiré des contrôleurs expressifs modernes, sans rétro-ingénierie).

Contraintes techniques strictes :
- C++20, JUCE 9 (compatible Windows / macOS, standalone et plugins VST3/AU).
- Rendu CPU uniquement (optimisé pour le software renderer SIMD de JUCE 9).
- Zéro allocation dynamique dans la boucle de mise à jour et de rendu (RT-safe / UI-safe).
- Aucun singleton, faible consommation CPU.
- Séparation stricte entre : Modèle de données, Moteur physique, Gestionnaire de trajectoires, Extracteur de modulation et Rendu graphique.

Mission (Phase 1 - Architecture uniquement, NE GÉNÈRE AUCUN CODE C++ COMPLET) :
1. Analyse critique et découpage des responsabilités pour les classes suivantes :
   - `AdvancedXYPad` (façade JUCE Component & gestion des événements)
   - `XYPhysicsEngine` (intégration numérique, contraintes, forces)
   - `XYForceField` (abstraction pour `XYAttractor`, `XYRepulsor`, `XYMagneticGrid`, `XYSpringForce`, `XYOrbitalForce`)
   - `XYTrajectoryRecorder` & `XYTrajectoryPlayer` (mémoire pré-allouée, interpolation)
   - `XYModulationExtractor` (calcul de X, Y, vitesse, accélération, distance centre, angle polaire, énergie cinétique)
   - `XYRenderer` (rendu modulaire, look & feel)
2. Fournis un diagramme de relations UML en ASCII/Mermaid précisant l'ownership (`unique_ptr`, références, valeurs) et le cycle de vie.
3. Analyse comparative des mécanismes temps réel de JUCE 9 (`juce::Timer`, `juce::HighResolutionTimer`, `juce::AnimatedAppComponent`, `juce::VBlankAttachment`) : détermine la meilleure stratégie de boucle de mise à jour (fixed timestep vs variable dt) pour garantir une physique déterministe synchronisée avec l'écran et le thread audio.
4. Évaluation des risques (complexité CPU, UX, pièges d'architecture pour les futures évolutions : multi-curseurs, MPE, MIDI CC, synchro BPM) et proposition d'une feuille de route incrémentale (V1 -> V2 -> V3).
