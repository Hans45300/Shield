cmake_minimum_required(VERSION 3.22)

# Déclaration du projet Shield en C++20
project(Shield VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Active les instructions SIMD modernes (AVX2) sur processeurs x64 sous MSVC
if(MSVC)
    add_compile_options(/arch:AVX2)
endif()

# ==============================================================================
# 1. INTÉGRATION DES BIBLIOTHÈQUES C++ STANDARD (NON-JUCE)
# ==============================================================================

# {fmt} : Formatage de texte moderne et rapide
add_subdirectory(external/fmt)

# spdlog : Journaux (logs), configuré pour utiliser notre {fmt} externe
set(SPDLOG_FMT_EXTERNAL ON CACHE BOOL "" FORCE)
add_subdirectory(external/spdlog)

# nlohmann/json : Sérialisation des presets (conversions implicites désactivées par sécurité)
set(JSON_ImplicitConversions OFF CACHE BOOL "" FORCE)
add_subdirectory(external/nlohmann_json)

# xsimd : Vectorisation SIMD (header-only)
add_subdirectory(external/xsimd)

# moodycamel::concurrentqueue : File lock-free inter-threads (header-only)
# moodycamel::concurrentqueue est header-only : on crée une cible INTERFACE propre
# pour éviter l'avertissement de dépréciation de son ancien CMakeLists.txt
add_library(concurrentqueue INTERFACE)
target_include_directories(concurrentqueue INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/external/concurrentqueue")

# cpptrace : Traces d'appels en cas de plantage
add_subdirectory(external/cpptrace)

# Catch2 : Framework de tests unitaires
add_subdirectory(external/Catch2)

# ==============================================================================
# 2. INTÉGRATION DE JUCE, DU SDK VST3 ET DES MODULES AUDIO/UI
# ==============================================================================

# Chargement du framework JUCE
add_subdirectory(external/JUCE)

# Détection conditionnelle du SDK ASIO dans external/
set(SHIELD_ASIO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/ASIOSDK/common")

if(WIN32 AND EXISTS "${SHIELD_ASIO_DIR}/asio.h")
    set(SHIELD_HAS_ASIO 1)
    message(STATUS "Steinberg ASIO SDK détecté : support ASIO activé pour Standalone.")
else()
    set(SHIELD_HAS_ASIO 0)
endif()

# Ajout des modules JUCE externes (ChowDSP et Melatonin)
add_subdirectory(external/chowdsp_utils)
juce_add_module(external/melatonin_blur)
juce_add_module(external/melatonin_inspector)

# ==============================================================================
# 3. DÉFINITION DU PLUGIN SHIELD
# ==============================================================================

juce_add_plugin(Shield
    COMPANY_NAME "ShieldAudio"
    IS_SYNTH TRUE                       # C'est un instrument virtuel (synthétiseur)
    NEEDS_MIDI_INPUT TRUE               # Il reçoit des notes MIDI
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD TRUE        # Copie automatiquement le .vst3 dans C:\Program Files\Common Files\VST3
    PLUGIN_MANUFACTURER_CODE Shld
    PLUGIN_CODE Shd1
    FORMATS VST3 Standalone             # Formats générés : Plugin VST3 + Application autonome
    PRODUCT_NAME "Shield"
)

# Liste des fichiers sources de notre synthétiseur
target_sources(Shield PRIVATE
    src/app/PluginProcessor.cpp
    src/app/PluginProcessor.h
    src/ui/editor/PluginEditor.cpp
    src/ui/editor/PluginEditor.h
)

target_include_directories(Shield PRIVATE
    src
    $<$<BOOL:${SHIELD_HAS_ASIO}>:${SHIELD_ASIO_DIR}>
)

# Définitions de compilation requises par JUCE
target_compile_definitions(Shield PUBLIC
    JUCE_WEB_BROWSER=0                  # Inutile pour un synthé, accélère la compilation
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_ASIO=${SHIELD_HAS_ASIO}
)

# Liaison de toutes nos bibliothèques au plugin Shield
target_link_libraries(Shield
    PRIVATE
        # Modules JUCE de base
        juce::juce_audio_utils
        juce::juce_dsp
        
        # Modules ChowDSP (on n'active que ce dont on a besoin pour l'instant)
        chowdsp::chowdsp_dsp_utils
        chowdsp::chowdsp_filters
        chowdsp::chowdsp_sources
        # chowdsp::chowdsp_plugin_base
        
        # Modules UI Melatonin
        melatonin_blur
        melatonin_inspector
        
        # Bibliothèques C++ tierces
        fmt::fmt
        spdlog::spdlog
        nlohmann_json::nlohmann_json
        xsimd
        concurrentqueue
        cpptrace::cpptrace
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# Spécificité Windows : Copie de cpptrace.dll à côté de l'application Standalone après compilation
if(WIN32)
    add_custom_command(TARGET Shield_Standalone POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:cpptrace::cpptrace>
            $<TARGET_FILE_DIR:Shield_Standalone>
    )
endif()

# ==============================================================================
# 4. CIBLE DES TESTS UNITAIRES (CATCH2)
# ==============================================================================

enable_testing()
add_executable(ShieldTests tests/BasicTests.cpp)
target_link_libraries(ShieldTests PRIVATE Catch2::Catch2WithMain fmt::fmt xsimd)

include(CTest)
include(Catch)
catch_discover_tests(ShieldTests)

# ==============================================================================
# 5. OPTIONS D'AVERTISSEMENTS STRICTES (UNIQUEMENT SUR LE CODE DE SHIELD)
# ==============================================================================

if(MSVC)
    target_compile_options(Shield PRIVATE
        /W4
        "/external:I${CMAKE_CURRENT_SOURCE_DIR}/external"
        /external:W0
    )
    target_compile_options(ShieldTests PRIVATE
        /W4
        "/external:I${CMAKE_CURRENT_SOURCE_DIR}/external"
        /external:W0
    )
else()
    target_compile_options(Shield PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(ShieldTests PRIVATE -Wall -Wextra -Wpedantic)
endif()
