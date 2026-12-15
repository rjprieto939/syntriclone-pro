# PolyMemory: sintetizador analogico virtual de 6 voces / 18 osciladores (VST3 + Standalone).
# Se puede compilar solo (cmake -S plugins/PolyMemory -B build-pm) o dentro de XStudio Suite.
cmake_minimum_required(VERSION 3.22)

if(NOT TARGET juce::juce_audio_utils)
    project(PolyMemory VERSION 1.0.0 LANGUAGES C CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
    endif()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.17-security
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(PM_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Source" CACHE INTERNAL "")
set(PM_CORE_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/PMEngine.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/PMPrograms.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/PMPanel.cpp" CACHE INTERNAL "")

juce_add_plugin(PolyMemory
    PRODUCT_NAME "PolyMemory"
    COMPANY_NAME "XStudio Suite Project"
    BUNDLE_ID "org.xstudio.polymemory"
    PLUGIN_MANUFACTURER_CODE Xstd
    PLUGIN_CODE Pmem
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Instrument Synth
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(PolyMemory)
target_sources(PolyMemory PRIVATE ${PM_CORE_SOURCES} Source/PluginProcessor.cpp)
target_include_directories(PolyMemory PRIVATE Source)
target_compile_definitions(PolyMemory PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(PolyMemory PRIVATE juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
