cmake_minimum_required(VERSION 3.22)

project(SyntriClonePro VERSION 0.1.0 LANGUAGES C CXX)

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
    PRODUCT_NAME      "SyntriClone Pro"
    COMPANY_NAME      "SyntriClone Project"
    BUNDLE_ID         "org.syntriclone.pro"
    VERSION           ${PROJECT_VERSION}
    ICON_BIG          "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon.png"
    MICROPHONE_PERMISSION_ENABLED TRUE)

juce_generate_juce_header(SyntriClonePro)

file(GLOB_RECURSE SYNTRI_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h")
target_sources(SyntriClonePro PRIVATE ${SYNTRI_SOURCES})
target_include_directories(SyntriClonePro PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")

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

target_link_libraries(SyntriClonePro
    PRIVATE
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
        src/dsp/Processors.cpp
        src/dsp/NoiseReduction.cpp
        src/core/Processing.cpp
        src/core/Session.cpp
        src/ui/ParamDialog.cpp)
    target_include_directories(SyntriDspTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_compile_definitions(SyntriDspTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(SyntriDspTests PRIVATE juce::juce_dsp juce::juce_audio_formats juce::juce_gui_basics
        PUBLIC juce::juce_recommended_config_flags)
endif()
