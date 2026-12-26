cmake_minimum_required(VERSION 3.22)
project(PorterStudio VERSION 0.5.0)

# Local fixes to JUCE, applied to the submodule if they aren't already:
# - CoreAudio could act on a device after it was gone when an output (e.g. Bluetooth
#   headphones) disconnected, and crash.
foreach(patch IN ITEMS juce-coreaudio-late-listener-callback.patch)
    set(patch_file "${CMAKE_CURRENT_SOURCE_DIR}/patches/${patch}")
    execute_process(COMMAND git apply --reverse --check "${patch_file}"
                    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/JUCE"
                    RESULT_VARIABLE already_applied OUTPUT_QUIET ERROR_QUIET)
    if(NOT already_applied EQUAL 0)
        execute_process(COMMAND git apply "${patch_file}"
                        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/JUCE"
                        RESULT_VARIABLE apply_result)
        if(NOT apply_result EQUAL 0)
            message(FATAL_ERROR "Couldn't apply patches/${patch} to JUCE")
        endif()
        message(STATUS "Applied patches/${patch} to JUCE")
    endif()
endforeach()

add_subdirectory(JUCE)

juce_add_gui_app(PorterStudio
    PRODUCT_NAME "PorterStudio"
    COMPANY_NAME "local"
    BUNDLE_ID com.local.porterstudio
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/AppIcon.png"   # drawn by Source/AppIcon.h (--render-icon)
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "PorterStudio records from your audio interface.")

target_sources(PorterStudio PRIVATE
    Source/Main.cpp
    Source/TapeEngine.cpp
    Source/LatencyCalibrator.cpp
    Source/TapeOverview.cpp
    Source/Metronome.cpp
    Source/ChannelDsp.cpp
    Source/CalibrationDialog.cpp
    Source/MainComponent.cpp
    Source/TapeEditing.cpp
    Source/TapeEditor.cpp
    Source/TapeLibrary.cpp
    Source/TapeRack.cpp
    Source/ArchiveCabinet.cpp
    Source/MasterRenderer.cpp)

target_compile_features(PorterStudio PRIVATE cxx_std_20)

target_compile_definitions(PorterStudio PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:PorterStudio,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:PorterStudio,JUCE_VERSION>")

target_link_libraries(PorterStudio
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Headless engine tests: cmake --build build --target EngineTests && ./build/EngineTests
juce_add_console_app(EngineTests PRODUCT_NAME "EngineTests")
target_sources(EngineTests PRIVATE Tests/EngineTests.cpp Source/TapeEngine.cpp Source/TapeEditing.cpp Source/LatencyCalibrator.cpp Source/TapeLibrary.cpp Source/TapeOverview.cpp Source/Metronome.cpp Source/ChannelDsp.cpp Source/MasterRenderer.cpp)
target_compile_features(EngineTests PRIVATE cxx_std_20)
target_compile_definitions(EngineTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(EngineTests PRIVATE juce::juce_audio_devices juce::juce_audio_formats
                      PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
