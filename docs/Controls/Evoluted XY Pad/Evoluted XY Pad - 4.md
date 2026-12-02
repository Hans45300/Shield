Implémente `XYTrajectory.cpp` (`XYTrajectoryRecorder` et `XYTrajectoryPlayer`).

Spécifications :
- Zéro allocation dynamique pendant l'enregistrement (`record`) et la lecture (`advance`).
- Enregistrement avec filtrage intelligent (ne stocke pas de points redondants si le curseur est immobile) et horodatage précis.
- Lecture avec support du bouclage (loop), vitesse de lecture ajustable (préparation pour la future synchro BPM), et interpolation fluide (Catmull-Rom ou linéaire lissée) entre les points enregistrés.
- Gestion propre des transitions d'état (Idle -> Recording -> Playing -> Idle) sans saut brusque de position.
