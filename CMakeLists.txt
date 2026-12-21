cmake_minimum_required(VERSION 3.22)
project(Tracker VERSION 0.1.0)

add_subdirectory(JUCE)

juce_add_gui_app(Tracker
    PRODUCT_NAME "Tracker"
    COMPANY_NAME "local"
    BUNDLE_ID com.local.tracker
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Tracker records from your audio interface.")

target_sources(Tracker PRIVATE
    Source/Main.cpp
    Source/TapeEngine.cpp
    Source/LatencyCalibrator.cpp
    Source/CalibrationDialog.cpp
    Source/MainComponent.cpp
    Source/TapeLibrary.cpp
    Source/TapeRack.cpp)

target_compile_features(Tracker PRIVATE cxx_std_20)

target_compile_definitions(Tracker PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:Tracker,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:Tracker,JUCE_VERSION>")

target_link_libraries(Tracker
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Headless engine tests: cmake --build build --target EngineTests && ./build/EngineTests
juce_add_console_app(EngineTests PRODUCT_NAME "EngineTests")
target_sources(EngineTests PRIVATE Tests/EngineTests.cpp Source/TapeEngine.cpp Source/LatencyCalibrator.cpp Source/TapeLibrary.cpp)
target_compile_features(EngineTests PRIVATE cxx_std_20)
target_compile_definitions(EngineTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(EngineTests PRIVATE juce::juce_audio_devices juce::juce_audio_formats
                      PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
