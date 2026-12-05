# Epsilon Candy - CMake build (CI and alternative to the Projucer project).
#   cmake -B build -DEPSILON_CANDY_BUILD_TESTS=ON && cmake --build build --config Release
# Expects JUCE 9.0.5 in ./JUCE (bundled in the Projucer ZIP, fetched by CI).
cmake_minimum_required(VERSION 3.22)
project(EpsilonCandy VERSION 1.0.1 LANGUAGES C CXX)

set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
add_subdirectory(JUCE EXCLUDE_FROM_ALL)

set(EPSILON_CANDY_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND EPSILON_CANDY_FORMATS AU)
endif()

juce_add_plugin(EpsilonCandy
    VERSION 1.0.1
    COMPANY_NAME "Epsilon Sounds"
    COMPANY_WEBSITE "https://github.com/Epsilonmuz"
    BUNDLE_ID com.epsilonsounds.candy
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Epsi
    PLUGIN_CODE Ecdy
    FORMATS ${EPSILON_CANDY_FORMATS}
    VST3_CATEGORIES Fx Delay
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    PRODUCT_NAME "Epsilon Candy"
    DESCRIPTION "Ear candy on every turnaround")
juce_generate_juce_header(EpsilonCandy)

target_sources(EpsilonCandy PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_include_directories(EpsilonCandy PRIVATE Source)
target_compile_features(EpsilonCandy PRIVATE cxx_std_17)
target_compile_definitions(EpsilonCandy PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(EpsilonCandy
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option(EPSILON_CANDY_BUILD_TESTS "Build the engine and processor tests" OFF)
if(EPSILON_CANDY_BUILD_TESTS)
    enable_testing()
    add_executable(EpsilonCandyEngineTests Tests/EngineTests.cpp)
    target_include_directories(EpsilonCandyEngineTests PRIVATE Source)
    target_compile_features(EpsilonCandyEngineTests PRIVATE cxx_std_17)
    add_test(NAME EpsilonCandyEngine COMMAND EpsilonCandyEngineTests)

    add_executable(EpsilonCandyProcessorTests Tests/ProcessorTests.cpp)
    target_compile_features(EpsilonCandyProcessorTests PRIVATE cxx_std_17)
    target_include_directories(EpsilonCandyProcessorTests PRIVATE Source JUCE/modules
        "${CMAKE_CURRENT_BINARY_DIR}/EpsilonCandy_artefacts/JuceLibraryCode")
    target_link_libraries(EpsilonCandyProcessorTests PRIVATE EpsilonCandy)
    add_test(NAME EpsilonCandyProcessor COMMAND EpsilonCandyProcessorTests editor-snapshot.png)
endif()
