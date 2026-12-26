# Consola 1604: mesa de 16 canales y 4 subgrupos (circuitos del manual de servicio de la Mackie CR1604-VLZ). VST3 + Standalone y pestana en XStudio.
# Tambien compila solo, sin el resto del repositorio:  cmake -S plugins/Mixer1604 -B build-1604 && cmake --build build-1604 --config Release
cmake_minimum_required(VERSION 3.22)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
    endif()
    project(Consola1604 VERSION 1.0.0 LANGUAGES C CXX)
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

add_library(mixer1604core STATIC src/core/Mixer.cpp)
target_include_directories(mixer1604core PUBLIC src)
target_compile_features(mixer1604core PUBLIC cxx_std_20)
set_target_properties(mixer1604core PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_executable(MixerTests tests/MixerTests.cpp)
target_link_libraries(MixerTests PRIVATE mixer1604core)
target_compile_definitions(MixerTests PRIVATE _USE_MATH_DEFINES)

juce_add_plugin(Consola1604
    PRODUCT_NAME "Consola 1604"
    COMPANY_NAME "XStudio Suite Project"
    BUNDLE_ID "org.xstudio.consola1604"
    PLUGIN_MANUFACTURER_CODE Xstd
    PLUGIN_CODE X164
    FORMATS VST3 Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES Fx Tools
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(Consola1604)
target_sources(Consola1604 PRIVATE src/plugin/MixerProcessor.cpp src/plugin/MixerEditor.cpp)
target_include_directories(Consola1604 PRIVATE src)
target_compile_definitions(Consola1604 PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_FILTER_WINDOW_USE_KIOSK_MODE=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_USE_MP3AUDIOFORMAT=1)
target_link_libraries(Consola1604 PRIVATE mixer1604core juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
