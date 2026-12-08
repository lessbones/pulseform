cmake_minimum_required(VERSION 3.22)
project(Pulseform VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(PULSEFORM_BUILD_APP "Build the native standalone application" ON)

add_library(pulseform_core src/core/Pattern.cpp src/core/Synth.cpp src/core/Engine.cpp)
target_include_directories(pulseform_core PUBLIC src)
set_target_properties(pulseform_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

include(CTest)
if(BUILD_TESTING)
    add_executable(pulseform_tests tests/CoreTests.cpp)
    target_link_libraries(pulseform_tests PRIVATE pulseform_core)
    add_test(NAME pulseform_core COMMAND pulseform_tests)
endif()

if(PULSEFORM_BUILD_APP)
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
    juce_add_gui_app(Pulseform
        PRODUCT_NAME Pulseform
        COMPANY_NAME Pulseform
        BUNDLE_ID org.pulseform.drums
    )
    target_sources(Pulseform PRIVATE src/app/Main.cpp src/app/Studio.cpp src/app/PatternFile.cpp)
    target_compile_definitions(Pulseform PRIVATE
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
endif()
