# SP1200-Studio: emulador de la E-mu SP-1200 que arranca con la EPROM y el disco del sistema del propio
# usuario (no se incluye ningun firmware). VST3 + Standalone propios; despues, sala dentro de XStudio Suite.
# Se compila desde el CMakeLists.txt raiz de XStudio (JUCE 8 con FetchContent).
cmake_minimum_required(VERSION 3.22)

set(CHIPS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/chips")

# ---- nucleo de la maquina (sin JUCE): Z80 (floooh/chips, licencia zlib) + mapa de memoria + perifericos
add_library(sp1200emu STATIC
    src/cpu/Z80Cpu.cpp
    src/cpu/Sp1200Bus.cpp
    src/hardware/RomSet.cpp)
target_include_directories(sp1200emu PUBLIC src "${CHIPS_DIR}")
target_compile_features(sp1200emu PUBLIC cxx_std_20)
set_target_properties(sp1200emu PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_definitions(sp1200emu PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

juce_add_plugin(SP1200Studio
    PRODUCT_NAME "SP1200-Studio"
    COMPANY_NAME "XStudio Suite Project"
    BUNDLE_ID "org.xstudio.sp1200studio"
    PLUGIN_MANUFACTURER_CODE Xstd
    PLUGIN_CODE Xs12
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    VST3_CATEGORIES Instrument Sampler Drum
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(SP1200Studio)
target_sources(SP1200Studio PRIVATE
    src/plugin/PluginProcessor.cpp
    src/plugin/PluginEditor.cpp)
target_compile_definitions(SP1200Studio PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(SP1200Studio PRIVATE sp1200emu juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

# Pruebas: Z80 con programas propios; con SP1200_ROMS=carpeta tambien arranca la EPROM del usuario.
add_executable(Sp1200Tests tests/Sp1200Tests.cpp)
target_link_libraries(Sp1200Tests PRIVATE sp1200emu)
