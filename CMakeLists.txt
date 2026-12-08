cmake_minimum_required(VERSION 3.22)
project(Pulseform VERSION 0.2.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(PULSEFORM_BUILD_APP "Build the native standalone application" ON)
option(PULSEFORM_BUILD_VST3 "Build the Pulseform VST3 instrument" OFF)

add_library(pulseform_core src/core/Pattern.cpp src/core/Synth.cpp src/core/Engine.cpp)
target_include_directories(pulseform_core PUBLIC src)
set_target_properties(pulseform_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

include(CTest)
if(BUILD_TESTING)
    add_executable(pulseform_tests tests/CoreTests.cpp)
    target_link_libraries(pulseform_tests PRIVATE pulseform_core)
    add_test(NAME pulseform_core COMMAND pulseform_tests)
endif()

if(PULSEFORM_BUILD_APP OR PULSEFORM_BUILD_VST3)
    include(FetchContent)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    # JUCE 8.0.12, pinned to the release commit and archive hash.
    FetchContent_Declare(JUCE
        URL https://codeload.github.com/juce-framework/JUCE/tar.gz/29396c22c93392d6738e021b83196283d6e4d850
        URL_HASH SHA256=97cc01e0fe15278f6edadc895a3cf0aac2fd98bcd023823384d5ca7025beb91c
    )
    FetchContent_MakeAvailable(JUCE)
    if(BUILD_TESTING)
        add_executable(pulseform_file_tests tests/PatternFileTests.cpp src/app/PatternFile.cpp)
        target_link_libraries(pulseform_file_tests PRIVATE pulseform_core juce::juce_core)
        target_compile_definitions(pulseform_file_tests PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
        add_test(NAME pulseform_pattern_file COMMAND pulseform_file_tests)
    endif()
endif()

if(PULSEFORM_BUILD_APP)
    juce_add_gui_app(Pulseform
        PRODUCT_NAME Pulseform
        COMPANY_NAME Pulseform
        BUNDLE_ID org.pulseform.drums
        ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/resources/Pulseform.png"
    )
    target_sources(Pulseform PRIVATE src/app/Main.cpp src/app/Studio.cpp src/app/PatternFile.cpp src/app/AudioExport.cpp)
    target_compile_definitions(Pulseform PRIVATE
        PULSEFORM_VERSION="${PROJECT_VERSION}"
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=0
    )
    if(MSVC)
        target_compile_options(Pulseform PRIVATE /utf-8)
    endif()
    target_link_libraries(Pulseform PRIVATE pulseform_core
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )
    if(BUILD_TESTING)
        add_executable(pulseform_audio_export_tests tests/AudioExportTests.cpp src/app/AudioExport.cpp)
        target_link_libraries(pulseform_audio_export_tests PRIVATE pulseform_core juce::juce_audio_formats)
        target_compile_definitions(pulseform_audio_export_tests PRIVATE JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=0)
        add_test(NAME pulseform_audio_export COMMAND pulseform_audio_export_tests)
    endif()
endif()

if(PULSEFORM_BUILD_VST3)
    juce_add_plugin(PulseformPlugin
        PRODUCT_NAME Pulseform
        COMPANY_NAME Pulseform
        BUNDLE_ID org.pulseform.drums.vst3
        PLUGIN_MANUFACTURER_CODE Plsf
        PLUGIN_CODE Plfm
        FORMATS VST3
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Instrument Synth
    )
    target_sources(PulseformPlugin PRIVATE src/plugin/PluginProcessor.cpp src/app/Studio.cpp src/app/PatternFile.cpp src/app/AudioExport.cpp)
    target_compile_definitions(PulseformPlugin PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=0 JUCE_VST3_CAN_REPLACE_VST2=0
    )
    if(MSVC)
        target_compile_options(PulseformPlugin PRIVATE /utf-8)
    endif()
    target_link_libraries(PulseformPlugin PRIVATE pulseform_core
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )
    if(WIN32 AND BUILD_TESTING)
        add_executable(pulseform_vst3_smoke tests/Vst3Smoke.cpp)
        target_include_directories(pulseform_vst3_smoke PRIVATE
            "${juce_SOURCE_DIR}/modules/juce_audio_processors_headless/format_types/VST3_SDK")
        add_dependencies(pulseform_vst3_smoke PulseformPlugin_VST3)
        add_test(NAME pulseform_vst3_smoke COMMAND pulseform_vst3_smoke $<TARGET_FILE:PulseformPlugin_VST3>)
    endif()
endif()
