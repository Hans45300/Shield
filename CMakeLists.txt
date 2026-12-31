cmake_minimum_required(VERSION 3.22)

# Politique macOS : Universal Binary (Intel x86_64 + Apple Silicon arm64) par défaut si non spécifié
if(APPLE AND NOT DEFINED CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Architectures macOS")
endif()

project(Shield VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Position Independent Code obligatoire sous Linux/macOS pour lier des libs STATIC dans un .so/.vst3
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# ==============================================================================
# 0. OPTIONS DE BUILD MULTI-PLATEFORME
# ==============================================================================

option(SHIELD_BUILD_TESTS "Compiler la suite de tests Catch2" ON)
option(SHIELD_COPY_PLUGIN "Copier le plugin dans le dossier système après build" ON)
option(SHIELD_ENABLE_AVX2 "Forcer AVX2 sur x86_64 (désactiver pour compatibilité maximale)" OFF)

# Cible d'options et de warnings appliquée uniquement au code de Shield
add_library(shield_warnings INTERFACE)

if(MSVC)
    target_compile_options(shield_warnings INTERFACE
        /W4
        /permissive-
        /utf-8
        "/external:I${CMAKE_CURRENT_SOURCE_DIR}/external"
        /external:W0
    )
    if(SHIELD_ENABLE_AVX2 AND CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64")
        target_compile_options(shield_warnings INTERFACE /arch:AVX2)
    endif()
else()
    target_compile_options(shield_warnings INTERFACE
        -Wall
        -Wextra
        -Wpedantic
    )
    if(SHIELD_ENABLE_AVX2 AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
        target_compile_options(shield_warnings INTERFACE -mavx2 -mfma)
    endif()
endif()

# ==============================================================================
# 1. DÉPENDANCES SYSTÈME PAR PLATEFORME
# ==============================================================================

if(UNIX AND NOT APPLE)
    find_package(PkgConfig REQUIRED)
    # JUCE sous Linux utilise freetype2, alsa et X11
    pkg_check_modules(JUCE_LINUX_DEPS REQUIRED alsa freetype2 x11 xext xrandr xinerama xcursor)
endif()

# ==============================================================================
# 2. INTÉGRATION DES BIBLIOTHÈQUES C++ STANDARD (NON-JUCE)
# ==============================================================================

# {fmt}
add_subdirectory(external/fmt)

# spdlog
set(SPDLOG_FMT_EXTERNAL ON CACHE BOOL "" FORCE)
add_subdirectory(external/spdlog)

# nlohmann/json
set(JSON_ImplicitConversions OFF CACHE BOOL "" FORCE)
add_subdirectory(external/nlohmann_json)

# xsimd (détecte automatiquement SSE2/AVX2 sur x86_64 et NEON sur ARM64)
add_subdirectory(external/xsimd)

# moodycamel::concurrentqueue (header-only)
add_library(concurrentqueue INTERFACE)
target_include_directories(concurrentqueue SYSTEM INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/external/concurrentqueue")

# cpptrace : forcer en statique pour éviter les problèmes de .dll/.so/.dylib dans les DAWs
set(CPPTRACE_GET_SYMBOLS_WITH_NOTHING OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(external/cpptrace)

# Catch2
if(SHIELD_BUILD_TESTS)
    add_subdirectory(external/Catch2)
endif()

# ==============================================================================
# 3. INTÉGRATION DE JUCE ET DES MODULES AUDIO/UI
# ==============================================================================

add_subdirectory(external/JUCE)

# SDK ASIO (Windows uniquement)
set(SHIELD_ASIO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/ASIOSDK/common")
if(WIN32 AND EXISTS "${SHIELD_ASIO_DIR}/asio.h")
    set(SHIELD_HAS_ASIO 1)
    message(STATUS "Steinberg ASIO SDK détecté : support ASIO activé pour Windows Standalone.")
else()
    set(SHIELD_HAS_ASIO 0)
endif()

# Modules ChowDSP et Melatonin
add_subdirectory(external/chowdsp_utils)
juce_add_module(external/melatonin_blur)
juce_add_module(external/melatonin_inspector)

# ==============================================================================
# 4. DÉFINITION DES MODULES INTERNES (ISOLATION ARCHITECTURALE)
# ==============================================================================

function(shield_add_module TARGET_NAME FOLDER_PATH)
    file(GLOB_RECURSE CPP_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${FOLDER_PATH}/*.cpp")
    file(GLOB_RECURSE H_FILES   CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${FOLDER_PATH}/*.h")

    if(CPP_FILES)
        add_library(${TARGET_NAME} STATIC ${CPP_FILES} ${H_FILES})
        target_include_directories(${TARGET_NAME} PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
        target_link_libraries(${TARGET_NAME} PUBLIC shield_warnings)
    else()
        add_library(${TARGET_NAME} INTERFACE)
        target_include_directories(${TARGET_NAME} INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/src")
        target_link_libraries(${TARGET_NAME} INTERFACE shield_warnings)
    endif()
endfunction()

function(shield_link_module TARGET_NAME VISIBILITY)
    get_target_property(TARGET_TYPE ${TARGET_NAME} TYPE)
    if(TARGET_TYPE STREQUAL "INTERFACE_LIBRARY")
        target_link_libraries(${TARGET_NAME} INTERFACE ${ARGN})
    else()
        target_link_libraries(${TARGET_NAME} ${VISIBILITY} ${ARGN})
    endif()
endfunction()

# --- Couche 1 : Fondations ---
shield_add_module(shield_common "src/common")
shield_link_module(shield_common PUBLIC fmt::fmt xsimd concurrentqueue)
shield_link_module(shield_common PRIVATE spdlog::spdlog)

shield_add_module(shield_platform "src/platform")
shield_link_module(shield_platform PUBLIC shield_common)
shield_link_module(shield_platform PRIVATE cpptrace::cpptrace)

# --- Couche 2 : Paramètres ---
shield_add_module(shield_parameters "src/parameters")
shield_link_module(shield_parameters PUBLIC shield_common)

# --- Couche 3 : Moteurs purs DSP & Modulation ---
shield_add_module(shield_dsp "src/dsp")
shield_link_module(shield_dsp PUBLIC shield_common shield_parameters juce::juce_dsp juce::juce_audio_processors juce::juce_graphics)
shield_link_module(shield_dsp PRIVATE chowdsp::chowdsp_dsp_utils chowdsp::chowdsp_filters chowdsp::chowdsp_sources)

shield_add_module(shield_modulation "src/modulation")
shield_link_module(shield_modulation PUBLIC shield_common shield_parameters shield_dsp)

# --- Couche 4 : Orchestration, MIDI & Presets ---
shield_add_module(shield_midi "src/midi")
shield_link_module(shield_midi PUBLIC shield_common shield_parameters juce::juce_audio_basics)

shield_add_module(shield_audio "src/audio")
shield_link_module(shield_audio PUBLIC shield_common shield_parameters)
shield_link_module(shield_audio PRIVATE shield_dsp shield_modulation shield_midi shield_platform)

shield_add_module(shield_presets "src/presets")
shield_link_module(shield_presets PUBLIC shield_common shield_parameters shield_midi)
shield_link_module(shield_presets PRIVATE nlohmann_json::nlohmann_json shield_platform juce::juce_core)

# --- Couche 5 : UI ---
juce_add_binary_data(shield_assets
    SOURCES
        resources/icon_big.png
)

file(GLOB SHIELD_SVG_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/svg/*.svg")
juce_add_binary_data(shield_svg_assets
    HEADER_NAME "SvgData.h"
    NAMESPACE SvgData
    SOURCES ${SHIELD_SVG_FILES}
)

shield_add_module(shield_ui "src/UI")
shield_link_module(shield_ui PUBLIC
    shield_common
    shield_parameters
    shield_midi
    shield_assets
    shield_svg_assets
    juce::juce_gui_basics
    juce::juce_audio_utils
    juce::juce_audio_processors
)
target_compile_definitions(shield_ui PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    $<$<PLATFORM_ID:Linux>:JUCE_USE_XSHM=1 JUCE_USE_XRENDER=1 JUCE_USE_XCURSOR=1>
)

shield_link_module(shield_ui PRIVATE shield_dsp melatonin_blur)
if(CMAKE_BUILD_TYPE STREQUAL "Debug" OR CMAKE_CONFIGURATION_TYPES)
    shield_link_module(shield_ui PRIVATE melatonin_inspector)
endif()

# ==============================================================================
# 5. DÉFINITION DU PLUGIN SHIELD (COUCHE APP)
# ==============================================================================

if(WIN32 OR (UNIX AND NOT APPLE))
    set(SHIELD_PLUGIN_FORMATS Standalone VST3 LV2)
elseif(APPLE)
    set(SHIELD_PLUGIN_FORMATS Standalone AU VST3)
endif()

juce_add_plugin(Shield
    COMPANY_NAME "Marc Scheffer"
    BUNDLE_ID "com.MarcScheffer.Shield"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD ${SHIELD_COPY_PLUGIN}
    PLUGIN_MANUFACTURER_CODE Shld
    PLUGIN_CODE Shd1
    LV2URI "https://github.com"
    FORMATS ${SHIELD_PLUGIN_FORMATS}
    PRODUCT_NAME "Shield"
    ICON_BIG   "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon_big.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon_small.png"
)

file(GLOB_RECURSE SHIELD_APP_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/app/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/app/*.h"
)
target_sources(Shield PRIVATE ${SHIELD_APP_SOURCES})

target_include_directories(Shield PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    $<$<BOOL:${SHIELD_HAS_ASIO}>:${SHIELD_ASIO_DIR}>
)

target_compile_definitions(Shield PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_ASIO=${SHIELD_HAS_ASIO}
    # Sous Linux, évite la dépendance obligatoire à GTK3 pour les boîtes de dialogue natives
    $<$<PLATFORM_ID:Linux>:JUCE_USE_XSHM=1 JUCE_USE_XRENDER=1 JUCE_USE_XCURSOR=1>
)

target_link_libraries(Shield
    PRIVATE
        shield_warnings
        shield_audio
        shield_midi
        shield_presets
        shield_ui
        juce::juce_audio_utils
        cpptrace::cpptrace
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
)

# ==============================================================================
# 6. CIBLE DES TESTS UNITAIRES (CATCH2)
# ==============================================================================

if(SHIELD_BUILD_TESTS)
    enable_testing()

    file(GLOB_RECURSE SHIELD_TEST_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.h"
    )

    add_executable(ShieldTests ${SHIELD_TEST_SOURCES})

    target_link_libraries(ShieldTests
        PRIVATE
            shield_warnings
            Catch2::Catch2WithMain
            shield_dsp
            shield_modulation
            shield_presets
            shield_audio
            shield_ui
            nlohmann_json::nlohmann_json
    )

    include(CTest)
    include(Catch)
    catch_discover_tests(ShieldTests)
endif()
