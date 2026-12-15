# VocalStudio Pro: suite de procesamiento vocal (VST3 + Standalone) con hosting de VST3 externos.
# Se puede compilar solo (cmake -S plugins/VocalStudio -B build-vs) o dentro de XStudio Suite.
cmake_minimum_required(VERSION 3.22)

if(NOT TARGET juce::juce_audio_utils)
    project(VocalStudio VERSION 1.0.0 LANGUAGES C CXX)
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

set(VS_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Source" CACHE INTERNAL "")
set(VS_CORE_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/VSDSP.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/VSPitch.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/VSEngine.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/VSPresets.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/VSHosting.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/VSPanel.cpp" CACHE INTERNAL "")

juce_add_plugin(VocalStudio
    PRODUCT_NAME "VocalStudio Pro"
    COMPANY_NAME "XStudio Suite Project"
    BUNDLE_ID "org.xstudio.vocalstudio"
    PLUGIN_MANUFACTURER_CODE Xstd
    PLUGIN_CODE Vcls
    FORMATS VST3 Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "VocalStudio Pro necesita el microfono para procesar tu voz."
    VST3_CATEGORIES Fx Dynamics EQ
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(VocalStudio)
target_sources(VocalStudio PRIVATE ${VS_CORE_SOURCES} Source/PluginProcessor.cpp)
target_include_directories(VocalStudio PRIVATE Source)
target_compile_definitions(VocalStudio PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_PLUGINHOST_VST3=1 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1)
target_link_libraries(VocalStudio PRIVATE juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
