# KINGSTON 90s WORKSTATION: estacion de trabajo de reggae digital y dancehall. VST3 + Standalone y pestana en XStudio.
# Tambien compila sola, sin el resto del repositorio:  cmake -S plugins/KingstonStudio -B build-kingston && cmake --build build-kingston --config Release
cmake_minimum_required(VERSION 3.22)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
    endif()
    project(Kingston VERSION 1.0.0 LANGUAGES C CXX)
    if(APPLE)
        enable_language(OBJC OBJCXX)
    endif()
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.17-security
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# maquinas en vivo (ASR-10, SP-12 y DMX): los mismos emuladores del resto del repositorio
foreach(par "asr10emu:ASR10Studio" "sp1200emu:SP1200Studio" "sp12emu:SP12Studio" "xs81emu:XS81Studio" "xs50core:XS50Studio" "xs01core:XS01Studio")
    string(REPLACE ":" ";" par "${par}")
    list(GET par 0 nombre)
    list(GET par 1 carpeta)
    if(NOT TARGET ${nombre})
        add_subdirectory(../${carpeta} ${CMAKE_BINARY_DIR}/maquinas/${carpeta} EXCLUDE_FROM_ALL)
    endif()
endforeach()
set(LIVE_SOURCES src/plugin/LiveRack.cpp src/plugin/RomWaves.cpp src/plugin/RiddimSounds.cpp src/plugin/Kits.cpp src/plugin/RiddimPrograms.cpp src/plugin/SamplerRiddims.cpp src/plugin/KitMachines.cpp src/plugin/AsrRiddim.cpp src/plugin/MpcDisk.cpp src/plugin/EmuSounds.cpp src/plugin/Recreate.cpp)
# el cliente del motor de Xtraker (separar pistas) es el de XStudio; dentro de XStudio ya esta
set(XTRAKER_CLIENT ../../src/core/XtrakerEngine.cpp)
set(LIVE_MACHINE_SOURCES ${ASR_GUI_SOURCES})
foreach(f SP12Studio/src/plugin/Sp12Processor SP12Studio/src/plugin/Sp12Editor SP12Studio/src/plugin/Sp12Roms XS81Studio/src/plugin/Xs81Processor XS81Studio/src/plugin/Xs81Editor XS81Studio/src/plugin/Xs81Roms XS50Studio/src/plugin/Xs50Processor XS50Studio/src/plugin/Xs50Editor XS01Studio/src/plugin/Xs01Processor XS01Studio/src/plugin/Xs01Editor RomStudio/src/plugin/RomProcessors RomStudio/src/plugin/RomPanels RomStudio/src/plugin/Emulators RomStudio/src/core/EmuBank RomStudio/src/core/RiddimKit RomStudio/src/core/E2Bank RomStudio/src/core/E2Machine RomStudio/src/core/E3Audio RomStudio/src/core/E3Machine RomStudio/src/core/Ns32016 RomStudio/src/core/Hd6303 RomStudio/src/core/Dx100Machine RomStudio/src/core/Tr707Machine RomStudio/src/core/Mcs51 RomStudio/src/core/M68000 RomStudio/src/core/ProteusMachine RomStudio/src/core/PhattMachine RomStudio/src/core/Sh2Board RomStudio/src/core/TglChip RomStudio/src/core/TritonFx RomStudio/src/core/TritonMachine RomStudio/src/core/TritonAudio RomStudio/src/core/TritonExtras RomStudio/src/core/TritonWaves RomStudio/src/core/ProteusWaves RomStudio/src/core/Mcs96 RomStudio/src/core/U110Machine RomStudio/src/core/U110Waves RomStudio/src/core/X86 RomStudio/src/core/I186 RomStudio/src/core/Mpc60Machine RomStudio/src/core/Mpc60Disk RomStudio/src/core/M1Machine RomStudio/src/core/M1Fx RomStudio/src/core/M1Waves RomStudio/src/core/Hr16Machine RomStudio/src/core/ymfm/ymfm_opm
    RomStudio/src/plugin/HybridProcessor RomStudio/src/plugin/HybridLibrary RomStudio/src/plugin/HybridPanel RomStudio/src/plugin/HybridScreen RomStudio/src/plugin/HybridPages RomStudio/src/core/HybridMachine RomStudio/src/core/HybridFiles RomStudio/src/core/HybridFx RomStudio/src/core/HybridFxTable RomStudio/src/core/HybridFxAsr RomStudio/src/core/HybridBrain)
    list(APPEND LIVE_MACHINE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../${f}.cpp")
endforeach()

add_library(kingstoncore STATIC src/core/AkaiDisk.cpp src/core/AsrDisk.cpp src/core/Engine.cpp src/core/Fm.cpp src/core/FromRecord.cpp src/core/Listen.cpp src/core/D50Patches.cpp src/core/Json.cpp src/core/RealSounds.cpp src/core/RomPresets.cpp src/core/Samples.cpp src/core/SoundPack.cpp)
if(TARGET xs50core)
    target_link_libraries(kingstoncore PUBLIC xs50core)
else()
    target_sources(kingstoncore PRIVATE ../XS50Studio/src/core/D50Data.cpp ../XS50Studio/src/core/D50Synth.cpp ../XS50Studio/src/core/D50Presets.cpp)
endif()
target_include_directories(kingstoncore PUBLIC src PRIVATE ../XS50Studio/src/core)
target_link_libraries(kingstoncore PUBLIC asr10emu)
target_compile_features(kingstoncore PUBLIC cxx_std_20)
target_compile_definitions(kingstoncore PUBLIC _USE_MATH_DEFINES NOMINMAX)
set_target_properties(kingstoncore PROPERTIES POSITION_INDEPENDENT_CODE ON)

# riddims y presets de fabrica (los genera tools/riddims.py)
file(GLOB KINGSTON_RIDDIMS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/riddims/*.json")
juce_add_binary_data(KingstonData HEADER_NAME "KingstonData.h" NAMESPACE KingstonData SOURCES ${KINGSTON_RIDDIMS}
    skin/kingston_panel.jpg skin/kingston_piezas.png skin/RobotoCondensed-SemiBold.ttf skin/ShareTechMono-Regular.ttf)
set_target_properties(KingstonData PROPERTIES POSITION_INDEPENDENT_CODE ON)

# instrumentos reales grabados (los prepara tools/reales.py; licencias en reales/CREDITOS.txt)
file(GLOB KINGSTON_REALES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/reales/*.k9r")
juce_add_binary_data(KingstonReal HEADER_NAME "KingstonReal.h" NAMESPACE KingstonReal SOURCES ${KINGSTON_REALES})
set_target_properties(KingstonReal PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_executable(KingstonTests tests/KingstonTests.cpp)
target_link_libraries(KingstonTests PRIVATE kingstoncore)
target_compile_definitions(KingstonTests PRIVATE KINGSTON_RIDDIMS="${CMAKE_CURRENT_SOURCE_DIR}/riddims" KINGSTON_REALES="${CMAKE_CURRENT_SOURCE_DIR}/reales")

juce_add_plugin(KingstonStudio
    PRODUCT_NAME "Kingston 90s Workstation"
    COMPANY_NAME "XStudio Suite Project"
    BUNDLE_ID "org.xstudio.kingston"
    PLUGIN_MANUFACTURER_CODE Xstd
    PLUGIN_CODE Kg90
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Para grabar muestras en el sampler"
    VST3_CATEGORIES Instrument Synth Sampler
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(KingstonStudio)
target_sources(KingstonStudio PRIVATE src/plugin/KingstonProcessor.cpp src/plugin/KingstonEditor.cpp ${LIVE_SOURCES} ${XTRAKER_CLIENT} ${LIVE_MACHINE_SOURCES})
target_include_directories(KingstonStudio PRIVATE src ../RomStudio/src ../../src)
target_compile_definitions(KingstonStudio PUBLIC XS12_EMBEDDED=1 XS81_EMBEDDED=1 XS50_EMBEDDED=1 XS01_EMBEDDED=1 JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(KingstonStudio PRIVATE kingstoncore sp12emu xs81emu xs50core xs01core KingstonData KingstonReal juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

# pruebas del procesador entero (grabar, borrar, note repeat, sampler, MIDI, proyectos, pistas WAV)
juce_add_console_app(KingstonPluginTests PRODUCT_NAME "KingstonPluginTests")
juce_generate_juce_header(KingstonPluginTests)
target_sources(KingstonPluginTests PRIVATE tests/KingstonPluginTests.cpp src/plugin/KingstonProcessor.cpp src/plugin/KingstonEditor.cpp ${LIVE_SOURCES} ${XTRAKER_CLIENT} ${LIVE_MACHINE_SOURCES})
target_include_directories(KingstonPluginTests PRIVATE src ../RomStudio/src ../../src)
target_compile_definitions(KingstonPluginTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 KINGSTON_EMBEDDED=1 XS12_EMBEDDED=1 XS81_EMBEDDED=1 XS50_EMBEDDED=1 XS01_EMBEDDED=1 JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1)
if(MSVC)      # main junta muchos procesadores enteros: con 1 MB de pila no arranca
    target_link_options(KingstonPluginTests PRIVATE /STACK:67108864)
endif()
target_link_libraries(KingstonPluginTests PRIVATE kingstoncore sp12emu xs81emu xs50core xs01core KingstonData KingstonReal juce::juce_audio_utils juce::juce_recommended_config_flags)

# las maquinas clasicas sueltas (M1, TR-707, HR-16, MPC60, Proteus, U-110, DX100): un solo programa que mira con que nombre se abre
juce_add_plugin(MaquinasClasicas
    PRODUCT_NAME "Maquinas Clasicas"
    COMPANY_NAME "XStudio Suite Project"
    BUNDLE_ID "org.xstudio.maquinas"
    PLUGIN_MANUFACTURER_CODE Xstd
    PLUGIN_CODE XsMc
    FORMATS Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(MaquinasClasicas)
set(ROM_SOURCES ${LIVE_MACHINE_SOURCES})
list(FILTER ROM_SOURCES INCLUDE REGEX "/RomStudio/")
list(APPEND ROM_SOURCES ${XTRAKER_CLIENT})      # separar en stems, en la MPC HYBRID
target_sources(MaquinasClasicas PRIVATE ../RomStudio/src/plugin/RomApp.cpp src/plugin/RomWaves.cpp src/plugin/RiddimSounds.cpp src/plugin/Kits.cpp src/plugin/RiddimPrograms.cpp ${ROM_SOURCES})
target_include_directories(MaquinasClasicas PRIVATE src ../RomStudio/src ../../src)
target_compile_definitions(MaquinasClasicas PUBLIC JUCE_PLUGINHOST_VST3=1 ROMWAVES_FOLDER=1 JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(MaquinasClasicas PRIVATE kingstoncore KingstonData juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

# la Planet Phatt tambien como VST3 (6 salidas)
juce_add_plugin(PhattStudio
    PRODUCT_NAME "PLANET PHATT Studio"
    COMPANY_NAME "XStudio Suite Project"
    BUNDLE_ID "org.xstudio.phatt"
    PLUGIN_MANUFACTURER_CODE Xstd
    PLUGIN_CODE XsPh
    FORMATS VST3
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    VST3_CATEGORIES Instrument Synth
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(PhattStudio)
target_sources(PhattStudio PRIVATE ../RomStudio/src/plugin/PhattVst.cpp src/plugin/RomWaves.cpp src/plugin/RiddimSounds.cpp src/plugin/Kits.cpp src/plugin/RiddimPrograms.cpp ${ROM_SOURCES})
target_include_directories(PhattStudio PRIVATE src ../RomStudio/src ../../src)
target_compile_definitions(PhattStudio PUBLIC ROMWAVES_FOLDER=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(PhattStudio PRIVATE kingstoncore KingstonData juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

# y la Triton (6 salidas: L/R y las cuatro individuales)
juce_add_plugin(TritonStudio
    PRODUCT_NAME "TRITON Studio"
    COMPANY_NAME "XStudio Suite Project"
    BUNDLE_ID "org.xstudio.triton"
    PLUGIN_MANUFACTURER_CODE Xstd
    PLUGIN_CODE XsTr
    FORMATS VST3
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    VST3_CATEGORIES Instrument Synth
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(TritonStudio)
target_sources(TritonStudio PRIVATE ../RomStudio/src/plugin/TritonVst.cpp src/plugin/RomWaves.cpp src/plugin/RiddimSounds.cpp src/plugin/Kits.cpp src/plugin/RiddimPrograms.cpp ${ROM_SOURCES})
target_include_directories(TritonStudio PRIVATE src ../RomStudio/src ../../src)
target_compile_definitions(TritonStudio PUBLIC ROMWAVES_FOLDER=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(TritonStudio PRIVATE kingstoncore KingstonData juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

# la Emulator III (10 salidas: mezcla y cuatro grupos de canales)
juce_add_plugin(Emulator3Studio
    PRODUCT_NAME "EMULATOR III Studio"
    COMPANY_NAME "XStudio Suite Project"
    BUNDLE_ID "org.xstudio.emulator3"
    PLUGIN_MANUFACTURER_CODE Xstd
    PLUGIN_CODE XsE3
    FORMATS VST3
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    VST3_CATEGORIES Instrument Synth
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(Emulator3Studio)
target_sources(Emulator3Studio PRIVATE ../RomStudio/src/plugin/Emulator3Vst.cpp src/plugin/RomWaves.cpp src/plugin/RiddimSounds.cpp src/plugin/Kits.cpp src/plugin/RiddimPrograms.cpp ${ROM_SOURCES})
target_include_directories(Emulator3Studio PRIVATE src ../RomStudio/src ../../src)
target_compile_definitions(Emulator3Studio PUBLIC ROMWAVES_FOLDER=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Emulator3Studio PRIVATE kingstoncore KingstonData juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

# la Emulator II (10 salidas: mezcla y sus 8 canales por pares)
juce_add_plugin(Emulator2Studio
    PRODUCT_NAME "EMULATOR II Studio"
    COMPANY_NAME "XStudio Suite Project"
    BUNDLE_ID "org.xstudio.emulator2"
    PLUGIN_MANUFACTURER_CODE Xstd
    PLUGIN_CODE XsE2
    FORMATS VST3
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    VST3_CATEGORIES Instrument Synth
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(Emulator2Studio)
target_sources(Emulator2Studio PRIVATE ../RomStudio/src/plugin/Emulator2Vst.cpp src/plugin/RomWaves.cpp src/plugin/RiddimSounds.cpp src/plugin/Kits.cpp src/plugin/RiddimPrograms.cpp ${ROM_SOURCES})
target_include_directories(Emulator2Studio PRIVATE src ../RomStudio/src ../../src)
target_compile_definitions(Emulator2Studio PUBLIC ROMWAVES_FOLDER=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Emulator2Studio PRIVATE kingstoncore KingstonData juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

# y las demas clasicas, cada una con su VST3
foreach(par "M1Studio|M1 Studio|XsM1|M1|m1" "Tr707Studio|TR-707 Studio|Xs70|Tr707|tr707" "Hr16Studio|HR-16 Studio|Xs16|Hr16|hr16" "Mpc60Studio|MPC60 Studio|Xs60|Mpc60|mpc60" "ProteusStudio|PROTEUS Studio|XsPr|Proteus|proteus" "U110Studio|U-110 Studio|XsU1|U110|u110" "Dx100Studio|DX100 Studio|XsDx|Dx100|dx100" "HybridStudio|MPC HYBRID Studio|XsHy|Hybrid|hybrid")
    string(REPLACE "|" ";" par "${par}")
    list(GET par 0 t)
    list(GET par 1 nombre)
    list(GET par 2 codigo)
    list(GET par 3 maquina)
    list(GET par 4 id)
    juce_add_plugin(${t}
        PRODUCT_NAME "${nombre}"
        COMPANY_NAME "XStudio Suite Project"
        BUNDLE_ID "org.xstudio.${id}"
        PLUGIN_MANUFACTURER_CODE Xstd
        PLUGIN_CODE ${codigo}
        FORMATS VST3
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        VST3_CATEGORIES Instrument Synth
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    juce_generate_juce_header(${t})
    target_sources(${t} PRIVATE ../RomStudio/src/plugin/RomVst.cpp src/plugin/RomWaves.cpp src/plugin/RiddimSounds.cpp src/plugin/Kits.cpp src/plugin/RiddimPrograms.cpp ${ROM_SOURCES})
    target_include_directories(${t} PRIVATE src ../RomStudio/src ../../src)
    target_compile_definitions(${t} PUBLIC JUCE_PLUGINHOST_VST3=1 ROM_MACHINE=${maquina} ROMWAVES_FOLDER=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(${t} PRIVATE kingstoncore KingstonData juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
endforeach()
