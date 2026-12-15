# ChromaSuite: multiefecto de 4 modulos (VST3 + Standalone).
# Se puede compilar solo (cmake -S plugins/ChromaSuite -B build-chroma) o dentro de XStudio Suite.
cmake_minimum_required(VERSION 3.22)

if(NOT TARGET juce::juce_audio_utils)
    project(ChromaSuite VERSION 1.0.0 LANGUAGES C CXX)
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

set(CHROMA_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Source" CACHE INTERNAL "")
set(CHROMA_CORE_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/ChromaDSP.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/ChromaEngine.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/ChromaEditor.cpp" CACHE INTERNAL "")

juce_add_plugin(ChromaSuite
    PRODUCT_NAME "ChromaSuite"
    COMPANY_NAME "XStudio Suite Project"
    BUNDLE_ID "org.xstudio.chromasuite"
    PLUGIN_MANUFACTURER_CODE Xstd
    PLUGIN_CODE Chrm
    FORMATS VST3 Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Modulation Delay Reverb
    COPY_PLUGIN_AFTER_BUILD FALSE)
juce_generate_juce_header(ChromaSuite)
target_sources(ChromaSuite PRIVATE ${CHROMA_CORE_SOURCES} Source/PluginProcessor.cpp)
target_include_directories(ChromaSuite PRIVATE Source)
target_compile_definitions(ChromaSuite PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(ChromaSuite PRIVATE juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
