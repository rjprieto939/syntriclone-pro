# XS-12 Turbo: emulador del sampler de bateria de 1985 (SP-12 Turbo) con las EPROM y ROM de sonidos
# del propio usuario (no se incluye ningun firmware). VST3 + Standalone propios y sala en XStudio Suite.
cmake_minimum_required(VERSION 3.22)

add_library(sp12emu STATIC
    src/hardware/Z80Ctc.cpp
    src/hardware/Z80Sio.cpp
    src/hardware/Hd44780.cpp
    src/core/Sp12Machine.cpp)
target_include_directories(sp12emu PUBLIC src)
target_link_libraries(sp12emu PUBLIC sp1200emu)
set_target_properties(sp12emu PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_executable(sp12_probe EXCLUDE_FROM_ALL tools/sp12_probe.cpp)
target_link_libraries(sp12_probe PRIVATE sp12emu)
add_executable(sp12_log EXCLUDE_FROM_ALL tools/sp12_log.cpp)
target_link_libraries(sp12_log PRIVATE sp12emu)
add_executable(sp12_keys EXCLUDE_FROM_ALL tools/sp12_keys.cpp)
target_link_libraries(sp12_keys PRIVATE sp12emu)
add_executable(sp12_keys2 EXCLUDE_FROM_ALL tools/sp12_keys2.cpp)
target_link_libraries(sp12_keys2 PRIVATE sp12emu)
add_executable(sp12_keys3 EXCLUDE_FROM_ALL tools/sp12_keys3.cpp)
target_link_libraries(sp12_keys3 PRIVATE sp12emu)
add_executable(sp12_seq EXCLUDE_FROM_ALL tools/sp12_seq.cpp)
target_link_libraries(sp12_seq PRIVATE sp12emu)
add_executable(sp12_render EXCLUDE_FROM_ALL tools/sp12_render.cpp)
target_link_libraries(sp12_render PRIVATE sp12emu)

juce_add_plugin(SP12Studio
    PRODUCT_NAME "XS-12 Turbo"
    COMPANY_NAME "XStudio Suite Project"
    BUNDLE_ID "org.xstudio.xs12turbo"
    PLUGIN_MANUFACTURER_CODE Xstd
    PLUGIN_CODE Xs1t
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Drum Sampler
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(SP12Studio)
target_sources(SP12Studio PRIVATE src/plugin/Sp12Processor.cpp src/plugin/Sp12Editor.cpp src/plugin/Sp12Roms.cpp)
target_include_directories(SP12Studio PRIVATE src)
target_compile_definitions(SP12Studio PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(SP12Studio PRIVATE sp12emu juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

add_executable(Sp12Tests tests/Sp12Tests.cpp)
target_link_libraries(Sp12Tests PRIVATE sp12emu)
