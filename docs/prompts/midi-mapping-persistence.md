Prompt — Sauvegarde globale des configurations MIDI (indépendante des presets)


Contexte du projet

Dans Shield (synthétiseur C++20 / JUCE 9.0.7), les assignations MIDI CC multi-canal (Ch 1..16 / CC 0..127) sont gérées de manière lock-free dans src/midi/MidiCcMap.h et détenues par ShieldAudioProcessor (src/app/PluginProcessor.h).
Ces configurations matérielles doivent être globales à l'utilisateur (persistantes entre les sessions et les changements de presets, stockées dans le dossier de configuration utilisateur de Shield via juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)), et indépendantes des presets sonores (PresetSerializer).

Prompt à copier-coller pour démarrer la session

Implémente la sauvegarde et le chargement automatiques des configurations MIDI CC globales (MidiCcMap) dans Shield, de manière totalement indépendante des presets sonores :
1. Stockage global JSON (src/midi/MidiMapStorage.h ou src/presets/MidiMapSerializer.h) :
	• Sérialise et désérialise shield::midi::MidiCcMap au format JSON (nlohmann::ordered_json), en utilisant les clés stables de paramètres (ParameterStore::getMeta(id).stableKey et findByStableKey(key)) ainsi que channel (1..16) et cc (0..127).
	• Sauvegarde automatiquement le fichier dans le dossier de configuration utilisateur (<UserAppData>/ShieldAudio/Shield/midi_mappings.json).
	• Fournis aussi des méthodes d'export / import manuel de profils MIDI (.json) pour changer de contrôleur matériel facilement.
2. Chargement et sauvegarde automatiques sans bloquer l'audio :
	• Charge midi_mappings.json au démarrage dans le constructeur de ShieldAudioProcessor.
	• Sauvegarde automatiquement sur le thread UI/Message dès qu'un MIDI Learn capture un CC (revision() dans PluginEditor::timerCallback()) ou qu'un Clear MIDI est déclenché depuis ModulationDragOverlay.
3. Actions globales dans l'UI :
	• Ajoute une option globale "Clear All MIDI Mappings" (et optionnellement "Save / Load MIDI Profile...") accessible depuis la barre supérieure ou le menu MIDI.
Contraintes techniques :
• Respecte la séparation des modules CMake (shield_midi, shield_presets, shield_ui, Shield).
• Aucune allocation dynamique ni accès disque sur le thread audio (processBlock).
• Transmets les extraits de code en blocs de moins de 90 lignes pour préserver la mise en forme.

Fichiers à fournir au début de la session

• src/midi/MidiCcMap.h
• src/app/PluginProcessor.h et src/app/PluginProcessor.cpp
• src/UI/items/ModulationDragOverlay.h
• src/UI/editor/PluginEditor.cpp (extrait timerCallback et barre supérieure)