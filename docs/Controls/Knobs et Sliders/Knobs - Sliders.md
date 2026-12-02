Fonctionnalité supplémentaire : Saisie numérique directe sans surcharge visuelle (`ShieldInlineValueEditor`)
- Ajoute une classe légère `ShieldInlineValueEditor` (utilisant un `juce::TextEditor` stylisé par `ShieldLookAndFeel`) qui s'affiche temporairement par-dessus le label du contrôle lors de l'édition.
- Déclencheurs sans conflit :
  1. Clic droit (`e.mods.isRightButtonDown()`) sur le `ShieldKnob` ou `ShieldSlider` (avec option future pour basculer vers un menu contextuel).
  2. Clic simple ou double-clic sur le label de valeur sous le potentiomètre.
- Parsing intelligent des entrées utilisateur :
  * Supporte les suffixes multiplicateurs (`k` -> x1000, `m` -> x0.001) et ignore les unités tapées (`Hz`, `dB`, `ms`, `%`, `s`).
  * Validation avec `Entrée` (appel `slider.setValue(parsedValue, juce::sendNotificationSync)`), annulation avec `Échap` ou perte de focus (`focusLost`).
- Zéro impact visuel au repos (le `TextEditor` n'est créé ou affiché que pendant la saisie).

Architecture de l'affichage et de la saisie des valeurs (Économe en place & Zéro surcharge) :

1. `ShieldKnob` — Modes d'affichage compacts (`LabelMode`) :
   - `LabelMode::None` : Aucun texte sous le potard (gain de place maximal pour les matrices ou petits contrôles).
   - `LabelMode::Hybrid` (défaut recommandé) : Une seule ligne de texte compacte sous le potard. Affiche le nom du paramètre au repos (ex: "CUTOFF"), et bascule dynamiquement sur la valeur formatée (ex: "1.2 kHz") dès le survol (`mouseEnter`) ou la rotation (`mouseDrag`), puis revient au nom après un court délai.
   - `LabelMode::TitleAndValue` : Pour les contrôles principaux plus grands.

2. `ShieldValuePopover` (Instance unique partagée au niveau de l'éditeur racine) :
   - Capsule flottante légère (rendu CPU, coins arrondis, ombre portée subtile) qui se positionne intelligemment au-dessus (ou en dessous si proche du bord haut) du contrôle actif, sans jamais modifier le layout ni être coupée par un conteneur parent.
   - **Mode Lecture (Hover / Drag)** : Affiche la valeur précise en temps réel (particulièrement utile pour les potards en `LabelMode::None`).
   - **Mode Saisie Directe (Clic droit sur n'importe quel potard/slider)** : Transforme instantanément la capsule flottante en `juce::TextEditor` pré-rempli et sélectionné.
   - **Parser intelligent** : Convertit les saisies comme `2.5k`, `440Hz`, `-6dB`, `50%` en valeur flottante valide avant de mettre à jour le contrôle (`Enter` valide, `Escape` ou perte de focus annule).
