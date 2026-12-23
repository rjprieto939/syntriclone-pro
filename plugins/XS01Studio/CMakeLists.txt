# XS-01: mini sintetizador analogico de 1982 (arquitectura del Yamaha CS01). VST3 + Standalone y pestana en XStudio.
# Tambien compila solo, sin el resto del repositorio:  cmake -S plugins/XS01Studio -B build-xs01 && cmake --build build-xs01 --config Release
cmake_minimum_required(VERSION 3.22)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
    endif()
    project(XS01 VERSION 1.0.0 LANGUAGES C CXX)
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

add_library(xs01core STATIC src/dsp/Xs01Engine.cpp src/dsp/Xs01Presets.cpp)
target_include_directories(xs01core PUBLIC src)
target_compile_features(xs01core PUBLIC cxx_std_20)
set_target_properties(xs01core PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_executable(Xs01Tests tests/Xs01Tests.cpp)
target_link_libraries(Xs01Tests PRIVATE xs01core)
target_compile_definitions(Xs01Tests PRIVATE _USE_MATH_DEFINES)

juce_add_plugin(XS01Studio
    PRODUCT_NAME "XS-01"
    COMPANY_NAME "XStudio Suite Project"
    BUNDLE_ID "org.xstudio.xs01"
    PLUGIN_MANUFACTURER_CODE Xstd
    PLUGIN_CODE Xs01
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(XS01Studio)
target_sources(XS01Studio PRIVATE src/plugin/Xs01Processor.cpp src/plugin/Xs01Editor.cpp)
target_include_directories(XS01Studio PRIVATE src)
target_compile_definitions(XS01Studio PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(XS01Studio PRIVATE xs01core juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
