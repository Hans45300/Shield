Implémente `XYRenderer.cpp` et `AdvancedXYPad.cpp` sous JUCE 9.

Spécifications graphiques (`XYRenderer` - CPU uniquement) :
- Rendu moderne et modulaire, prêt à être piloté par un `ShieldLookAndFeel`.
- Dessin des champs de force : halos radiaux subtils pour les attracteurs/répulseurs, points d'aimantation pour la grille magnétique, cible pour le ressort.
- Traînée de déplacement (motion trail) utilisant un buffer circulaire pré-alloué des N dernières positions avec dégradé d'opacité.
- Visualisation du vecteur vitesse (flèche directionnelle proportionnelle à la vélocité) et halo lumineux dynamique autour du curseur selon l'énergie cinétique.
- Tracé de la trajectoire enregistrée.

Spécifications interactions (`AdvancedXYPad`) :
- Synchronisation via `juce::VBlankAttachment` pour des animations fluides à la fréquence native de l'écran.
- Gestion souris complète (`mouseDown`, `mouseDrag`, `mouseUp`, `mouseDoubleClick` pour reset).
- Préparation pour le tactile sous JUCE 9 (attention à la gestion des gestes Windows / multi-touch).
- Connexion propre des callbacks de modulation.
