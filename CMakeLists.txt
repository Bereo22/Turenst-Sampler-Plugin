cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum OS X deployment target")
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(Sampler VERSION 1.0.0)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set_property(GLOBAL PROPERTY USE_FOLDERS YES)
option(JUCE_ENABLE_MODULE_SOURCE_GROUPS "Enable Module Source Groups" ON)

set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 20)

# generate PDB/dSYM files for the Release build
if(MSVC)
    add_compile_options("$<$<NOT:$<CONFIG:Debug>>:/Zi>")
    add_link_options("$<$<NOT:$<CONFIG:Debug>>:/DEBUG>")
    add_link_options("$<$<NOT:$<CONFIG:Debug>>:/OPT:REF>")
    add_link_options("$<$<NOT:$<CONFIG:Debug>>:/OPT:ICF>")
else()
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -g")
    set(CMAKE_XCODE_ATTRIBUTE_GCC_GENERATE_DEBUGGING_SYMBOLS[variant=Release] "YES")
    set(CMAKE_XCODE_ATTRIBUTE_DEBUG_INFORMATION_FORMAT[variant=Release] "dwarf-with-dsym")
    set(CMAKE_XCODE_ATTRIBUTE_DEPLOYMENT_POSTPROCESSING[variant=Release] "YES")
endif()

# We're going to use CPM as our package manager to bring in JUCE
# Check to see if we have CPM installed already.  Bring it in if we don't.
set(CPM_DOWNLOAD_VERSION 0.34.0)
set(CPM_DOWNLOAD_LOCATION "${CMAKE_BINARY_DIR}/cmake/CPM_${CPM_DOWNLOAD_VERSION}.cmake")

if (NOT EXISTS ${CPM_DOWNLOAD_LOCATION})
    message(STATUS "Downloading CPM.cmake to ${CPM_DOWNLOAD_LOCATION}")
    file(DOWNLOAD https://github.com/cpm-cmake/CPM.cmake/releases/download/v${CPM_DOWNLOAD_VERSION}/CPM.cmake ${CPM_DOWNLOAD_LOCATION})
endif ()

include(${CPM_DOWNLOAD_LOCATION})

CPMAddPackage(NAME JUCE
    GITHUB_REPOSITORY juce-framework/JUCE
    GIT_TAG 8.0.8
)

juce_add_plugin(${PROJECT_NAME}
    COMPANY_NAME "Turkish Instruments"
    PLUGIN_MANUFACTURER_CODE TrIn
    PLUGIN_CODE TISm
    BUNDLE_ID "com.turkishinstruments.sampler"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    FORMATS AU VST3 Standalone
    PRODUCT_NAME "Turenst Sampler"
)

target_sources(${PROJECT_NAME} PRIVATE
        sources/PluginEditor.cpp
        sources/PluginEditor.h
        sources/InstrumentImageLoader.cpp
        sources/InstrumentImageLoader.h
        sources/PluginProcessor.cpp
        sources/PluginProcessor.h
)

juce_generate_juce_header(${PROJECT_NAME})

juce_add_binary_data(InstrumentImages NAMESPACE InstrumentImages SOURCES
    resources/instrument_oud.png
    resources/instrument_baglama.png
    resources/instrument_percussion.png
    resources/instrument_kanun.png
)

file(GLOB KANUN_WAV_FILES "${CMAKE_CURRENT_SOURCE_DIR}/sounds/kanun_sounds/*.wav")
if (NOT KANUN_WAV_FILES)
    message(FATAL_ERROR "No Kanun WAV files found in sounds/kanun_sounds — copy your new kanun samples there (e.g. a3.wav … d5.wav).")
endif()
juce_add_binary_data(KanunBinaryData NAMESPACE KanunBinaryData SOURCES ${KANUN_WAV_FILES})

file(GLOB UD_WAV_FILES "${CMAKE_CURRENT_SOURCE_DIR}/sounds/ud_sounds/*.wav")
juce_add_binary_data(UdBinaryData NAMESPACE UdBinaryData SOURCES ${UD_WAV_FILES})

file(GLOB PERC_WAV_FILES "${CMAKE_CURRENT_SOURCE_DIR}/sounds/percussion_sounds/*.wav")
juce_add_binary_data(PercBinaryData NAMESPACE PercBinaryData SOURCES ${PERC_WAV_FILES})

file(GLOB BAGLAMA_WAV_FILES "${CMAKE_CURRENT_SOURCE_DIR}/sounds/baglama_sounds/*.wav")
if (NOT BAGLAMA_WAV_FILES)
    message(FATAL_ERROR "No Baglama WAV files in sounds/baglama_sounds — run copy from Desktop or add baglama_000.wav …")
endif()
juce_add_binary_data(BaglamaBinaryData NAMESPACE BaglamaBinaryData SOURCES ${BAGLAMA_WAV_FILES})

target_compile_definitions(${PROJECT_NAME} PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_MODAL_LOOPS_PERMITTED=0
    DONT_SET_USING_JUCE_NAMESPACE=1
)

target_link_libraries(${PROJECT_NAME}
    PRIVATE
        InstrumentImages
        KanunBinaryData
        UdBinaryData
        PercBinaryData
        BaglamaBinaryData
        juce::juce_animation
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce_recommended_warning_flags
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
)

foreach(_target ${PROJECT_NAME}_Standalone ${PROJECT_NAME}_VST3 ${PROJECT_NAME}_AU)
    if(TARGET ${_target})
        target_link_libraries(${_target} PRIVATE InstrumentImages KanunBinaryData UdBinaryData PercBinaryData BaglamaBinaryData)
    endif()
endforeach()

# MSVC /OPT:REF can drop unreferenced translation units in static libs; JUCE BinaryData blobs must stay linked.
if(MSVC)
    foreach(_target ${PROJECT_NAME}_VST3 ${PROJECT_NAME}_Standalone ${PROJECT_NAME}_AU)
        if(TARGET ${_target})
            target_link_options(${_target} PRIVATE
                "/WHOLEARCHIVE:$<TARGET_FILE:InstrumentImages>"
                "/WHOLEARCHIVE:$<TARGET_FILE:KanunBinaryData>"
                "/WHOLEARCHIVE:$<TARGET_FILE:UdBinaryData>"
                "/WHOLEARCHIVE:$<TARGET_FILE:PercBinaryData>"
                "/WHOLEARCHIVE:$<TARGET_FILE:BaglamaBinaryData>")
        endif()
    endforeach()
endif()
