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

add_library(kingstoncore STATIC src/core/Engine.cpp src/core/Fm.cpp src/core/Json.cpp src/core/Samples.cpp)
if(TARGET xs50core)
    target_link_libraries(kingstoncore PUBLIC xs50core)
else()
    target_sources(kingstoncore PRIVATE ../XS50Studio/src/core/D50Data.cpp)
endif()
target_include_directories(kingstoncore PUBLIC src)
target_compile_features(kingstoncore PUBLIC cxx_std_20)
target_compile_definitions(kingstoncore PUBLIC _USE_MATH_DEFINES NOMINMAX)
set_target_properties(kingstoncore PROPERTIES POSITION_INDEPENDENT_CODE ON)

# riddims y presets de fabrica (los genera tools/riddims.py)
file(GLOB KINGSTON_RIDDIMS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/riddims/*.json")
juce_add_binary_data(KingstonData HEADER_NAME "KingstonData.h" NAMESPACE KingstonData SOURCES ${KINGSTON_RIDDIMS})
set_target_properties(KingstonData PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_executable(KingstonTests tests/KingstonTests.cpp)
target_link_libraries(KingstonTests PRIVATE kingstoncore)
target_compile_definitions(KingstonTests PRIVATE KINGSTON_RIDDIMS="${CMAKE_CURRENT_SOURCE_DIR}/riddims")

juce_add_plugin(KingstonStudio
    PRODUCT_NAME "Kingston 90s Workstation"
    COMPANY_NAME "XStudio Suite Project"
    BUNDLE_ID "org.xstudio.kingston"
    PLUGIN_MANUFACTURER_CODE Xstd
    PLUGIN_CODE Kg90
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Para grabar muestras en el sampler"
    VST3_CATEGORIES Instrument Synth Sampler
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(KingstonStudio)
target_sources(KingstonStudio PRIVATE src/plugin/KingstonProcessor.cpp src/plugin/KingstonEditor.cpp)
target_include_directories(KingstonStudio PRIVATE src)
target_compile_definitions(KingstonStudio PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(KingstonStudio PRIVATE kingstoncore KingstonData juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

# pruebas del procesador entero (grabar, borrar, note repeat, sampler, MIDI, proyectos, pistas WAV)
juce_add_console_app(KingstonPluginTests PRODUCT_NAME "KingstonPluginTests")
juce_generate_juce_header(KingstonPluginTests)
target_sources(KingstonPluginTests PRIVATE tests/KingstonPluginTests.cpp src/plugin/KingstonProcessor.cpp src/plugin/KingstonEditor.cpp)
target_include_directories(KingstonPluginTests PRIVATE src)
target_compile_definitions(KingstonPluginTests PRIVATE KINGSTON_EMBEDDED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1)
target_link_libraries(KingstonPluginTests PRIVATE kingstoncore KingstonData juce::juce_audio_utils juce::juce_recommended_config_flags)
