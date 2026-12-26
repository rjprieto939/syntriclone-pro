# B-16: grabadora de cinta de 16 pistas en media pulgada (arquitectura de la Fostex B-16). VST3 + Standalone y pestana en XStudio.
# Tambien compila solo, sin el resto del repositorio:  cmake -S plugins/B16Studio -B build-b16 && cmake --build build-b16 --config Release
cmake_minimum_required(VERSION 3.22)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
    endif()
    project(B16 VERSION 1.0.0 LANGUAGES C CXX)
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

add_library(b16core STATIC src/core/TapeDsp.cpp src/core/Machine.cpp)
target_include_directories(b16core PUBLIC src)
target_compile_features(b16core PUBLIC cxx_std_20)
set_target_properties(b16core PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_executable(B16Tests tests/B16Tests.cpp)
target_link_libraries(B16Tests PRIVATE b16core)
target_compile_definitions(B16Tests PRIVATE _USE_MATH_DEFINES)

juce_add_plugin(B16Studio
    PRODUCT_NAME "B-16 Studio"
    COMPANY_NAME "XStudio Suite Project"
    BUNDLE_ID "org.xstudio.b16"
    PLUGIN_MANUFACTURER_CODE Xstd
    PLUGIN_CODE Xb16
    FORMATS VST3 Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Fx Distortion
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(B16Studio)
target_sources(B16Studio PRIVATE src/plugin/B16Processor.cpp src/plugin/B16Editor.cpp)
target_include_directories(B16Studio PRIVATE src)
target_compile_definitions(B16Studio PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_FILTER_WINDOW_USE_KIOSK_MODE=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_USE_MP3AUDIOFORMAT=1)
target_link_libraries(B16Studio PRIVATE b16core juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

# el procesador entero, solo y con la consola enchufada
if(NOT TARGET mixer1604core)
    add_subdirectory(../Mixer1604 ${CMAKE_CURRENT_BINARY_DIR}/Mixer1604)
endif()
juce_add_console_app(B16PluginTests PRODUCT_NAME "B16PluginTests")
juce_generate_juce_header(B16PluginTests)
target_sources(B16PluginTests PRIVATE tests/B16PluginTests.cpp src/plugin/B16Processor.cpp src/plugin/B16Editor.cpp ../Mixer1604/src/plugin/MixerProcessor.cpp ../Mixer1604/src/plugin/MixerEditor.cpp)
target_include_directories(B16PluginTests PRIVATE src)
target_compile_definitions(B16PluginTests PRIVATE B16_EMBEDDED=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1)
target_link_libraries(B16PluginTests PRIVATE b16core mixer1604core juce::juce_audio_utils juce::juce_recommended_config_flags)
if(MSVC)
    target_link_options(B16PluginTests PRIVATE /STACK:67108864)
endif()
