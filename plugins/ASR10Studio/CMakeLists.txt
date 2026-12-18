# ASR10-Studio: emulador del teclado muestreador que arranca con las EPROM y el sistema del propio usuario
# (no se incluye ningun firmware). VST3 + Standalone propios y sala "ASR" dentro de XStudio Suite.
cmake_minimum_required(VERSION 3.22)

set(ASR_DIR "${CMAKE_CURRENT_SOURCE_DIR}" CACHE INTERNAL "")
set(ASR_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Source" CACHE INTERNAL "")
set(MUSASHI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/musashi")

# ---- nucleo 68000 (Musashi, licencia MIT): la tabla de instrucciones se genera al compilar
if(NOT TARGET m68kmake)
    add_executable(m68kmake "${MUSASHI_DIR}/m68kmake.c")
    if(MSVC)
        target_compile_definitions(m68kmake PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
endif()
set(M68K_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/musashi_gen")
file(MAKE_DIRECTORY "${M68K_GEN_DIR}")
add_custom_command(
    OUTPUT "${M68K_GEN_DIR}/m68kops.c" "${M68K_GEN_DIR}/m68kops.h"
    COMMAND m68kmake "${M68K_GEN_DIR}" "${MUSASHI_DIR}/m68k_in.c"
    DEPENDS m68kmake "${MUSASHI_DIR}/m68k_in.c"
    COMMENT "Generando la tabla de instrucciones del 68000 (Musashi)")

add_library(asr10emu STATIC
    "${MUSASHI_DIR}/m68kcpu.c"
    "${MUSASHI_DIR}/m68kdasm.c"
    "${MUSASHI_DIR}/softfloat/softfloat.c"
    "${M68K_GEN_DIR}/m68kops.c"
    Source/cpu/Mc68302.cpp
    Source/io/Duart2681.cpp
    Source/io/Kpc.cpp
    Source/storage/DiskImage.cpp
    Source/storage/Upd72069.cpp
    Source/storage/ScsiBus.cpp
    Source/sound_es5506/Es5506.cpp
    Source/dsp_es5510/Es5510.cpp
    Source/core/Asr10Machine.cpp
    Source/core/DiskBuilder.cpp)
target_include_directories(asr10emu PUBLIC Source "${MUSASHI_DIR}" "${M68K_GEN_DIR}")
set_target_properties(asr10emu PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_definitions(asr10emu PRIVATE _CRT_SECURE_NO_WARNINGS)
    set_source_files_properties("${MUSASHI_DIR}/m68kcpu.c" "${MUSASHI_DIR}/m68kdasm.c" "${MUSASHI_DIR}/softfloat/softfloat.c" "${M68K_GEN_DIR}/m68kops.c"
                                PROPERTIES COMPILE_OPTIONS "/W0")
else()
    set_source_files_properties("${MUSASHI_DIR}/m68kcpu.c" "${MUSASHI_DIR}/m68kdasm.c" "${MUSASHI_DIR}/softfloat/softfloat.c" "${M68K_GEN_DIR}/m68kops.c"
                                PROPERTIES COMPILE_OPTIONS "-w")
endif()

set(ASR_GUI_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/gui/Asr10Host.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/gui/Asr10Panel.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/gui/Asr10Studio.cpp" CACHE INTERNAL "")

juce_add_plugin(ASR10Studio
    PRODUCT_NAME "ASR10-Studio"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/resources/xs10_icon.png"
    COMPANY_NAME "XStudio Suite Project"
    BUNDLE_ID "org.xstudio.asr10studio"
    PLUGIN_MANUFACTURER_CODE Xstd
    PLUGIN_CODE Xa10
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    VST3_CATEGORIES Instrument Sampler
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(ASR10Studio)
target_sources(ASR10Studio PRIVATE ${ASR_GUI_SOURCES} Source/plugin/PluginProcessor.cpp)
target_compile_definitions(ASR10Studio PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1)
target_link_libraries(ASR10Studio PRIVATE asr10emu juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

# herramienta de arranque sin interfaz y pruebas (las de arranque real solo si hay EPROM en ASR10_ROMS)
add_executable(asr10_boot tools/asr10_boot.cpp)
target_link_libraries(asr10_boot PRIVATE asr10emu)
juce_add_console_app(Asr10Tests PRODUCT_NAME "Asr10Tests")
juce_generate_juce_header(Asr10Tests)
target_sources(Asr10Tests PRIVATE tests/Asr10Tests.cpp ${ASR_GUI_SOURCES})
target_compile_definitions(Asr10Tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1)
target_link_libraries(Asr10Tests PRIVATE asr10emu juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
