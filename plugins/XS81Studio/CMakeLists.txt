# XS-81: emulador de la caja de ritmos digital de 1981 (Oberheim DMX) con el sistema y las ROM de sonido
# del propio usuario (no se incluye ningun firmware). VST3 + Standalone propios y pestana en XStudio Suite.
cmake_minimum_required(VERSION 3.22)

add_library(xs81emu STATIC src/core/DmxMachine.cpp)
target_include_directories(xs81emu PUBLIC src)
target_link_libraries(xs81emu PUBLIC sp1200emu)
set_target_properties(xs81emu PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_executable(Xs81Tests tests/Xs81Tests.cpp)
target_link_libraries(Xs81Tests PRIVATE xs81emu)

juce_add_plugin(XS81Studio
    PRODUCT_NAME "XS-81"
    COMPANY_NAME "XStudio Suite Project"
    BUNDLE_ID "org.xstudio.xs81"
    PLUGIN_MANUFACTURER_CODE Xstd
    PLUGIN_CODE Xs81
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Drum
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(XS81Studio)
target_sources(XS81Studio PRIVATE src/plugin/Xs81Processor.cpp src/plugin/Xs81Editor.cpp src/plugin/Xs81Roms.cpp)
target_include_directories(XS81Studio PRIVATE src)
target_compile_definitions(XS81Studio PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(XS81Studio PRIVATE xs81emu juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
