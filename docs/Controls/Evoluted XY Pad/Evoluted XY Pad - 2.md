En te basant sur l'architecture validée à l'étape précédente pour `shield::ui::AdvancedXYPad`, génère uniquement les fichiers d'en-tête C++20 (`.h`) contenant les structures de données et les interfaces publiques/privées, sans implémentation `.cpp`.

Exigences spécifiques pour les headers :
1. `XYTypes.h` : 
   - Structs POD (`XYState`, `XYPhysicsConfig`, `XYModulationData`, `TrajectoryPoint`).
   - Support natif du multi-curseurs dès la structure de données (ex: `std::array<XYCursorState, kMaxCursors>` pré-alloué, même si un seul est actif en V1).
2. `XYForceField.h` : 
   - Interface ou variante (`std::variant` ou polymorphisme sans allocation) pour les forces : Attracteur, Répulseur, Grille magnétique, Ressort (target + damping), et Orbite (centre, rayon, vitesse angulaire).
3. `XYPhysicsEngine.h` : 
   - Méthode `step(float fixedDt)` déterministe, gestion des limites configurables et du rebond (coefficient de restitution).
4. `XYTrajectory.h` : 
   - `XYTrajectoryRecorder` et `XYTrajectoryPlayer` utilisant des conteneurs à capacité fixe pré-allouée (`std::vector` avec `reserve` ou `std::array`) et interpolation cubique/linéaire.
5. `AdvancedXYPad.h` : 
   - Hérite de `juce::Component`, utilise `juce::VBlankAttachment` pour la synchronisation d'affichage.
   - Expose des callbacks thread-safe ou atomiques pour lire `XYModulationData` depuis le thread audio sans verrou (`std::atomic` / lock-free).

Documente chaque classe et méthode publique avec des commentaires Doxygen concis.
