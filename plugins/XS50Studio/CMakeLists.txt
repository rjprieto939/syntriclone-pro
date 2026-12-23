# XS-50: sintetizador lineal de 1987 (arquitectura del Roland D-50) con motor LA propio y los PCM de las ROM del
# propio usuario (no se incluye ninguna ROM). VST3 + Standalone propios y pestana en XStudio Suite.
cmake_minimum_required(VERSION 3.22)

add_library(xs50core STATIC src/core/D50Data.cpp src/core/D50Synth.cpp src/core/D50Presets.cpp)
target_include_directories(xs50core PUBLIC src)
target_compile_features(xs50core PUBLIC cxx_std_20)
set_target_properties(xs50core PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_executable(Xs50Tests tests/Xs50Tests.cpp)
target_link_libraries(Xs50Tests PRIVATE xs50core)

juce_add_plugin(XS50Studio
    PRODUCT_NAME "XS-50"
    COMPANY_NAME "XStudio Suite Project"
    BUNDLE_ID "org.xstudio.xs50"
    PLUGIN_MANUFACTURER_CODE Xstd
    PLUGIN_CODE Xs50
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(XS50Studio)
target_sources(XS50Studio PRIVATE src/plugin/Xs50Processor.cpp src/plugin/Xs50Editor.cpp)
target_include_directories(XS50Studio PRIVATE src)
target_compile_definitions(XS50Studio PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(XS50Studio PRIVATE xs50core juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
