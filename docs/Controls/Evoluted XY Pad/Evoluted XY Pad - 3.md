Implémente maintenant les fichiers `.cpp` pour la logique pure (sans code graphique JUCE) :
1. `XYPhysicsEngine.cpp` :
   - Implémente l'intégration semi-implicite d'Euler (ou Verlet) avec un pas de temps fixe (fixed timestep) et accumulateur de delta-time pour une stabilité totale quel que soit le framerate.
   - Implémente le calcul cumulatif des forces : gravité multi-points (attracteurs/répulseurs avec atténuation douce), grille magnétique progressive selon la distance, mode ressort (loi de Hooke + amortissement critique), et force orbitale tangentielle.
   - Implémente la friction exponentielle, le clamp de vitesse maximale et les collisions sur les bords configurables (rebond élastique ou amorti).
2. `XYModulationExtractor.cpp` :
   - Calcule à chaque step : position X/Y (0..1), vecteur vitesse, magnitude de vitesse, accélération, distance normalisée au centre, angle polaire (-pi à +pi ou 0..1), et énergie cinétique ($0.5 \cdot m \cdot v^2$).
   - Assure que la structure `XYModulationData` peut être lue de manière thread-safe par un `AudioProcessor`.

Contraintes : Zéro allocation mémoire, zéro appel système, utilisation de `std::clamp`, `std::hypot` et fonctions `constexpr`/`noexcept` autant que possible.
