cmake_minimum_required(VERSION 3.22)

project(SyntriClonePro VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Runtime estatico en MSVC: el .exe no necesita el redistribuible de Visual C++ (instalador 100% offline)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# ---------------------------------------------------------------------------
# JUCE descargado automaticamente (FetchContent). Para builds locales sin red:
#   cmake -B build -DFETCHCONTENT_SOURCE_DIR_JUCE=/ruta/a/JUCE
# ---------------------------------------------------------------------------
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.17-security
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

# ASIO opcional (el SDK de Steinberg no se puede redistribuir dentro del repo).
set(SYNTRI_ASIO_SDK_DIR "" CACHE PATH "Ruta al ASIO SDK de Steinberg (carpeta que contiene common/iasiodrv.h)")

juce_add_gui_app(SyntriClonePro
    PRODUCT_NAME      "XStudio Suite"
    COMPANY_NAME      "XStudio Suite Project"
    BUNDLE_ID         "org.syntriclone.pro"
    VERSION           ${PROJECT_VERSION}
    ICON_BIG          "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.png"
    MICROPHONE_PERMISSION_ENABLED TRUE)

juce_generate_juce_header(SyntriClonePro)
if(MSVC)
    # simbolos (.pdb) para que el informe de un cierre inesperado diga en que funcion fue
    target_compile_options(SyntriClonePro PRIVATE "$<$<CONFIG:Release>:/Zi>")
    target_link_options(SyntriClonePro PRIVATE "$<$<CONFIG:Release>:/DEBUG>" "$<$<CONFIG:Release>:/OPT:REF>" "$<$<CONFIG:Release>:/OPT:ICF>")
endif()

file(GLOB_RECURSE SYNTRI_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h")
target_sources(SyntriClonePro PRIVATE ${SYNTRI_SOURCES})
target_include_directories(SyntriClonePro PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")

# ChromaSuite (multiefecto de 4 modulos): VST3/Standalone propios y tambien insert nativo de la app
option(SYNTRI_BUILD_CHROMA_PLUGIN "Compilar el VST3/Standalone ChromaSuite" ON)
if(SYNTRI_BUILD_CHROMA_PLUGIN)
    add_subdirectory(plugins/ChromaSuite)
else()
    set(CHROMA_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/plugins/ChromaSuite/Source")
    set(CHROMA_CORE_SOURCES "${CHROMA_SOURCE_DIR}/ChromaDSP.cpp" "${CHROMA_SOURCE_DIR}/ChromaEngine.cpp" "${CHROMA_SOURCE_DIR}/ChromaEditor.cpp")
endif()
target_sources(SyntriClonePro PRIVATE ${CHROMA_CORE_SOURCES})
target_include_directories(SyntriClonePro PRIVATE "${CHROMA_SOURCE_DIR}")

# PolyMemory (6 voces / 18 osciladores): VST3/Standalone propios y tambien instrumento nativo de la app
if(SYNTRI_BUILD_CHROMA_PLUGIN)
    add_subdirectory(plugins/PolyMemory)
else()
    set(PM_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/plugins/PolyMemory/Source")
    set(PM_CORE_SOURCES "${PM_SOURCE_DIR}/PMEngine.cpp" "${PM_SOURCE_DIR}/PMPrograms.cpp" "${PM_SOURCE_DIR}/PMPanel.cpp")
endif()
target_sources(SyntriClonePro PRIVATE ${PM_CORE_SOURCES})

# ASR10-Studio (emulador con las EPROM del usuario): VST3/Standalone propios y sala ASR de la app
add_subdirectory(plugins/ASR10Studio)
# SP1200-Studio (emulador de la E-mu SP-1200 con la EPROM y el disco del usuario): VST3/Standalone propios
add_subdirectory(plugins/SP1200Studio)
# XS-12 Turbo (SP-12 Turbo con las EPROM y ROM de sonidos del usuario)
add_subdirectory(plugins/SP12Studio)
add_subdirectory(plugins/XS81Studio)
add_subdirectory(plugins/XS50Studio)
add_subdirectory(plugins/XS01Studio)
add_subdirectory(plugins/Mixer1604)
add_subdirectory(plugins/B16Studio)
add_subdirectory(plugins/KingstonStudio)
target_sources(SyntriClonePro PRIVATE ${ASR_GUI_SOURCES})
target_include_directories(SyntriClonePro PRIVATE "${ASR_SOURCE_DIR}")

# VocalStudio Pro (cadena vocal): VST3/Standalone propios y efecto nativo de la app
if(SYNTRI_BUILD_CHROMA_PLUGIN)
    add_subdirectory(plugins/VocalStudio)
else()
    set(VS_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/plugins/VocalStudio/Source")
    file(GLOB VS_CORE_SOURCES "${VS_SOURCE_DIR}/VS*.cpp")
endif()
target_sources(SyntriClonePro PRIVATE ${VS_CORE_SOURCES})
target_include_directories(SyntriClonePro PRIVATE "${VS_SOURCE_DIR}")
target_include_directories(SyntriClonePro PRIVATE "${PM_SOURCE_DIR}")

target_compile_definitions(SyntriClonePro PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:SyntriClonePro,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:SyntriClonePro,JUCE_VERSION>"
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=1
    JUCE_USE_LAME_AUDIO_FORMAT=1
    JUCE_WASAPI=1
    JUCE_DIRECTSOUND=1
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_LV2=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1)

if(SYNTRI_ASIO_SDK_DIR AND EXISTS "${SYNTRI_ASIO_SDK_DIR}/common/iasiodrv.h")
    message(STATUS "SyntriClone: ASIO habilitado con SDK en ${SYNTRI_ASIO_SDK_DIR}")
    target_include_directories(SyntriClonePro PRIVATE "${SYNTRI_ASIO_SDK_DIR}/common")
    target_compile_definitions(SyntriClonePro PRIVATE JUCE_ASIO=1)
else()
    message(STATUS "SyntriClone: ASIO deshabilitado (define SYNTRI_ASIO_SDK_DIR para activarlo)")
endif()

# VST2 opcional: Steinberg ya no distribuye el SDK de VST2. Si tienes una copia con licencia:
#   cmake ... -DSYNTRI_VST2_SDK_DIR=C:/sdk/vst2  (carpeta que contiene pluginterfaces/vst2.x/aeffect.h)
set(SYNTRI_VST2_SDK_DIR "" CACHE PATH "Ruta al SDK de VST2 (opcional)")
if(SYNTRI_VST2_SDK_DIR AND EXISTS "${SYNTRI_VST2_SDK_DIR}/pluginterfaces/vst2.x/aeffect.h")
    message(STATUS "SyntriClone: host VST2 habilitado con SDK en ${SYNTRI_VST2_SDK_DIR}")
    target_include_directories(SyntriClonePro PRIVATE "${SYNTRI_VST2_SDK_DIR}")
    target_compile_definitions(SyntriClonePro PRIVATE JUCE_PLUGINHOST_VST=1)
else()
    message(STATUS "SyntriClone: host VST2 deshabilitado (VST3 siempre disponible)")
endif()

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_link_libraries(SyntriClonePro PRIVATE -flto=auto)   # enlazado en paralelo
endif()
# Manual integrado (Ayuda > Manual)
juce_add_binary_data(XStudioManual NAMESPACE ManualData HEADER_NAME ManualData.h SOURCES resources/manual.txt)
target_link_libraries(SyntriClonePro PRIVATE XStudioManual)

# Sala XS-12 Turbo: el mismo procesador y panel que el VST3/Standalone, dentro de la app
target_sources(SyntriClonePro PRIVATE
    plugins/SP12Studio/src/plugin/Sp12Processor.cpp
    plugins/SP12Studio/src/plugin/Sp12Editor.cpp
    plugins/SP12Studio/src/plugin/Sp12Roms.cpp)
target_compile_definitions(SyntriClonePro PRIVATE XS12_EMBEDDED=1)
# Pestana XS-81 (caja de ritmos de 1981): el mismo procesador y panel que el VST3/Standalone
target_sources(SyntriClonePro PRIVATE
    plugins/XS81Studio/src/plugin/Xs81Processor.cpp
    plugins/XS81Studio/src/plugin/Xs81Editor.cpp
    plugins/XS81Studio/src/plugin/Xs81Roms.cpp)
target_compile_definitions(SyntriClonePro PRIVATE XS81_EMBEDDED=1)
# Pestana XS-50 (sintetizador lineal de 1987): el mismo procesador y panel que el VST3/Standalone
target_sources(SyntriClonePro PRIVATE
    plugins/XS50Studio/src/plugin/Xs50Processor.cpp
    plugins/XS50Studio/src/plugin/Xs50Editor.cpp)
target_compile_definitions(SyntriClonePro PRIVATE XS50_EMBEDDED=1)
# Pestana XS-01 (mini sintetizador analogico de 1982)
target_sources(SyntriClonePro PRIVATE
    plugins/XS01Studio/src/plugin/Xs01Processor.cpp
    plugins/XS01Studio/src/plugin/Xs01Editor.cpp)
target_compile_definitions(SyntriClonePro PRIVATE XS01_EMBEDDED=1)
# Pestana KINGSTON (estacion de trabajo de reggae digital y dancehall)
target_sources(SyntriClonePro PRIVATE
    plugins/KingstonStudio/src/plugin/KingstonProcessor.cpp
    plugins/KingstonStudio/src/plugin/LiveRack.cpp
    plugins/KingstonStudio/src/plugin/RomWaves.cpp
    plugins/KingstonStudio/src/plugin/RiddimSounds.cpp plugins/KingstonStudio/src/plugin/Kits.cpp
    plugins/KingstonStudio/src/plugin/RiddimPrograms.cpp plugins/KingstonStudio/src/plugin/SamplerRiddims.cpp plugins/KingstonStudio/src/plugin/KitMachines.cpp plugins/KingstonStudio/src/plugin/AsrRiddim.cpp plugins/KingstonStudio/src/plugin/MpcDisk.cpp
    plugins/KingstonStudio/src/plugin/EmuSounds.cpp
    plugins/KingstonStudio/src/plugin/Recreate.cpp
    plugins/RomStudio/src/plugin/RomProcessors.cpp
    plugins/RomStudio/src/plugin/RomPanels.cpp
    plugins/RomStudio/src/plugin/Emulators.cpp
    plugins/RomStudio/src/core/EmuBank.cpp
    plugins/RomStudio/src/core/RiddimKit.cpp
    plugins/RomStudio/src/core/E2Bank.cpp
    plugins/RomStudio/src/core/E2Machine.cpp
    plugins/RomStudio/src/core/E3Audio.cpp
    plugins/RomStudio/src/core/E3Machine.cpp
    plugins/RomStudio/src/core/Ns32016.cpp
    plugins/RomStudio/src/core/Hd6303.cpp
    plugins/RomStudio/src/core/Dx100Machine.cpp
    plugins/RomStudio/src/core/Tr707Machine.cpp
    plugins/RomStudio/src/core/Mcs51.cpp
    plugins/RomStudio/src/core/M68000.cpp
    plugins/RomStudio/src/core/PhattMachine.cpp
    plugins/RomStudio/src/core/Sh2Board.cpp
    plugins/RomStudio/src/core/TglChip.cpp
    plugins/RomStudio/src/core/TritonFx.cpp
    plugins/RomStudio/src/core/TritonMachine.cpp
    plugins/RomStudio/src/core/TritonAudio.cpp
    plugins/RomStudio/src/core/TritonExtras.cpp
    plugins/RomStudio/src/core/TritonWaves.cpp
    plugins/RomStudio/src/core/ProteusMachine.cpp
    plugins/RomStudio/src/core/ProteusWaves.cpp
    plugins/RomStudio/src/core/Mcs96.cpp
    plugins/RomStudio/src/core/U110Machine.cpp
    plugins/RomStudio/src/core/U110Waves.cpp
    plugins/RomStudio/src/core/X86.cpp
    plugins/RomStudio/src/core/I186.cpp
    plugins/RomStudio/src/core/Mpc60Machine.cpp
    plugins/RomStudio/src/core/Mpc60Disk.cpp
    plugins/RomStudio/src/core/M1Machine.cpp
    plugins/RomStudio/src/core/M1Fx.cpp
    plugins/RomStudio/src/core/M1Waves.cpp
    plugins/RomStudio/src/core/Hr16Machine.cpp
    plugins/RomStudio/src/core/ymfm/ymfm_opm.cpp
    plugins/RomStudio/src/plugin/HybridProcessor.cpp
    plugins/RomStudio/src/plugin/HybridLibrary.cpp
    plugins/RomStudio/src/plugin/HybridPanel.cpp
    plugins/RomStudio/src/plugin/HybridScreen.cpp
    plugins/RomStudio/src/plugin/HybridPages.cpp
    plugins/RomStudio/src/core/HybridMachine.cpp
    plugins/RomStudio/src/core/HybridFiles.cpp
    plugins/RomStudio/src/core/HybridFx.cpp
    plugins/RomStudio/src/core/HybridFxTable.cpp
    plugins/RomStudio/src/core/HybridFxAsr.cpp
    plugins/RomStudio/src/core/HybridBrain.cpp
    plugins/KingstonStudio/src/plugin/KingstonEditor.cpp)
target_compile_definitions(SyntriClonePro PRIVATE KINGSTON_EMBEDDED=1)
# Pestanas B-16 (cinta de 16 pistas) y CONSOLA 1604
target_sources(SyntriClonePro PRIVATE
    plugins/B16Studio/src/plugin/B16Processor.cpp
    plugins/B16Studio/src/plugin/B16Editor.cpp
    plugins/Mixer1604/src/plugin/MixerProcessor.cpp
    plugins/Mixer1604/src/plugin/MixerEditor.cpp)
target_compile_definitions(SyntriClonePro PRIVATE B16_EMBEDDED=1)

target_link_libraries(SyntriClonePro
    PRIVATE
        asr10emu
        sp12emu
        xs81emu
        xs50core
        xs01core
        kingstoncore
        b16core
        mixer1604core
        KingstonData
        KingstonReal
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_audio_devices
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        )

# ---------------------------------------------------------------------------
# Pruebas numericas del DSP (no forman parte del instalador)
# ---------------------------------------------------------------------------
option(SYNTRI_BUILD_TESTS "Compilar las pruebas del DSP" ON)
if(SYNTRI_BUILD_TESTS)
    juce_add_console_app(SyntriDspTests PRODUCT_NAME "SyntriDspTests")
    juce_generate_juce_header(SyntriDspTests)
    target_sources(SyntriDspTests PRIVATE
        tests/DspTests.cpp
        src/dsp/ClassicDsp.cpp
        src/dsp/StemSeparator.cpp
        src/core/ControlSurface.cpp
        src/dsp/Processors.cpp
        src/dsp/NoiseReduction.cpp
        src/core/Processing.cpp
        src/core/Session.cpp
        src/core/MidiClip.cpp
        src/core/LivePreview.cpp
        src/ui/ParamDialog.cpp
        src/fx/rtconsole/RtDsp.cpp
        src/fx/rtconsole/RtNative.cpp
        src/fx/rtconsole/RtConsole.cpp src/fx/rtconsole/RtTape.cpp)
    target_include_directories(SyntriDspTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    if (MSVC)
        target_link_options(SyntriDspTests PRIVATE /STACK:67108864)
    endif()
    target_compile_definitions(SyntriDspTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(SyntriDspTests PRIVATE juce::juce_dsp juce::juce_audio_devices juce::juce_audio_formats juce::juce_gui_basics
        PUBLIC juce::juce_recommended_config_flags)
endif()

if(SYNTRI_BUILD_TESTS)
    juce_add_console_app(SyntriSeqTests PRODUCT_NAME "SyntriSeqTests")
    juce_generate_juce_header(SyntriSeqTests)
    file(GLOB SYNTRI_SEQ_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/seq/*.cpp")
    target_sources(SyntriSeqTests PRIVATE tests/SeqTests.cpp ${SYNTRI_SEQ_SOURCES} "${PM_SOURCE_DIR}/PMEngine.cpp" "${PM_SOURCE_DIR}/PMPrograms.cpp" src/core/Processing.cpp src/ui/ParamDialog.cpp src/fx/rtconsole/RtDsp.cpp src/fx/rtconsole/RtNative.cpp src/fx/rtconsole/RtConsole.cpp src/fx/rtconsole/RtTape.cpp)
    if (MSVC)
        # main() de las pruebas crea varios motores en la pila: la pila por defecto de Windows (1 MB) se queda corta
        target_link_options(SyntriSeqTests PRIVATE /STACK:67108864)
    endif()
    target_include_directories(SyntriSeqTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" "${PM_SOURCE_DIR}")
    target_compile_definitions(SyntriSeqTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(SyntriSeqTests PRIVATE juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)

    # Plugin VST3 de prueba + prueba de extremo a extremo del host
    juce_add_plugin(SyntriTestGain
        PRODUCT_NAME "SyntriTestGain"
        COMPANY_NAME "SyntriClone Project"
        PLUGIN_MANUFACTURER_CODE Sycl
        PLUGIN_CODE Stg1
        FORMATS VST3
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    juce_generate_juce_header(SyntriTestGain)
    target_sources(SyntriTestGain PRIVATE tests/plugin/TestGainPlugin.cpp)
    target_compile_definitions(SyntriTestGain PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(SyntriTestGain PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

    juce_add_plugin(SyntriTestSynth
        PRODUCT_NAME "SyntriTestSynth"
        COMPANY_NAME "SyntriClone Project"
        BUNDLE_ID "com.syntriclone.testsynth"
        PLUGIN_MANUFACTURER_CODE Sycl
        PLUGIN_CODE Sts1
        FORMATS VST3
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    juce_generate_juce_header(SyntriTestSynth)
    target_sources(SyntriTestSynth PRIVATE tests/plugin/TestSynthPlugin.cpp)
    target_compile_definitions(SyntriTestSynth PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(SyntriTestSynth PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

    juce_add_console_app(SyntriHostTests PRODUCT_NAME "SyntriHostTests")
    juce_generate_juce_header(SyntriHostTests)
    target_sources(SyntriHostTests PRIVATE tests/HostTests.cpp src/core/PluginHost.cpp src/fx/NativeInstrumentPlugin.cpp src/core/PluginPresets.cpp src/core/WaveDocument.cpp src/fx/NativeInserts.cpp src/fx/ProInserts.cpp src/fx/VintageInserts.cpp src/fx/DubUnit.cpp src/fx/InsertEditor.cpp src/ui/HardwareLook.cpp src/core/XtrakerEngine.cpp src/ui/xtraker/XtrakerSession.cpp src/fx/rtconsole/RtDsp.cpp src/fx/rtconsole/RtNative.cpp src/fx/rtconsole/RtConsole.cpp src/fx/rtconsole/RtTape.cpp
        src/ui/rtconsole/RtConsoleView.cpp src/ui/rtconsole/RtWidgets.cpp src/ui/rtconsole/RtOffline.cpp src/ui/rtconsole/RtDigitalDesk.cpp src/fx/ChromaInsert.cpp ${CHROMA_CORE_SOURCES} "${PM_SOURCE_DIR}/PMEngine.cpp" "${PM_SOURCE_DIR}/PMPrograms.cpp" "${PM_SOURCE_DIR}/PMPanel.cpp" src/fx/VocalStudioInsert.cpp ${VS_CORE_SOURCES}
        ${SYNTRI_SEQ_SOURCES} src/core/Processing.cpp src/ui/ParamDialog.cpp)
    target_include_directories(SyntriHostTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CHROMA_SOURCE_DIR}" "${PM_SOURCE_DIR}" "${VS_SOURCE_DIR}")
    if (MSVC)
        # main() de las pruebas reune muchos motores en la pila (cada VocalStudio/ChromaSuite usa cientos de KB)
        target_link_options(SyntriHostTests PRIVATE /STACK:67108864)
    endif()
    target_compile_definitions(SyntriHostTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1)
    target_link_libraries(SyntriHostTests PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_extra juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags)
    add_dependencies(SyntriHostTests SyntriTestGain_VST3 SyntriTestSynth_VST3)
endif()
