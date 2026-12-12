cmake_minimum_required(VERSION 3.25)

project(MagicDealr VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Statically link the MSVC runtime so the .vst3 runs on machines without the VC++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version")
endif()

option(MAGIC_DEALR_COPY_PLUGIN "Copy the VST3 to the system plug-in folder after building" OFF)
option(MAGIC_DEALR_BUILD_PLUGIN "Build the VST3 / Standalone plug-in" ON)
option(MAGIC_DEALR_BUILD_TESTS "Build the DSP test runner" ON)
option(MAGIC_DEALR_BUILD_TOOLS "Build developer tools (UI snapshot renderer)" OFF)

set(MAGIC_DEALR_JUCE_TAG "8.0.15" CACHE STRING "JUCE git tag to fetch")

# ---------------------------------------------------------------------------
# JUCE: use a local checkout if JUCE_DIR is given, otherwise fetch it.
# ---------------------------------------------------------------------------
if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        ${MAGIC_DEALR_JUCE_TAG}
        GIT_SHALLOW    TRUE
        GIT_PROGRESS   TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# ---------------------------------------------------------------------------
# melatonin_blur: fast cached drop / inner shadows for the depth system (Source/ui/DepthPainter).
# ---------------------------------------------------------------------------
set(MAGIC_DEALR_MELATONIN_BLUR_TAG "v1.4" CACHE STRING "melatonin_blur git tag to fetch")
if(DEFINED MELATONIN_BLUR_DIR AND EXISTS "${MELATONIN_BLUR_DIR}/CMakeLists.txt")
    add_subdirectory("${MELATONIN_BLUR_DIR}" "${CMAKE_BINARY_DIR}/melatonin_blur")
else()
    include(FetchContent)
    FetchContent_Declare(melatonin_blur
        GIT_REPOSITORY https://github.com/sudara/melatonin_blur.git
        GIT_TAG        ${MAGIC_DEALR_MELATONIN_BLUR_TAG}
        GIT_SHALLOW    TRUE
        GIT_PROGRESS   TRUE
        SOURCE_DIR     ${CMAKE_BINARY_DIR}/_deps/melatonin_blur)   # JUCE needs the folder named after the module
    FetchContent_MakeAvailable(melatonin_blur)
endif()

# ---------------------------------------------------------------------------
# Signalsmith Stretch (MIT): spectral pitch shifting for the Pitch module.
# SYSTEM keeps its headers out of our warning flags.
# ---------------------------------------------------------------------------
include(FetchContent)
FetchContent_Declare(signalsmith-stretch
    GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
    GIT_TAG        1.4.0
    GIT_SHALLOW    TRUE
    SYSTEM)
FetchContent_MakeAvailable(signalsmith-stretch)

# ---------------------------------------------------------------------------
# Embedded data: presets, macro map and fonts.
# ---------------------------------------------------------------------------
juce_add_binary_data(MagicDealrData
    HEADER_NAME MagicDealrData.h
    NAMESPACE MagicDealrData
    SOURCES
        Resources/data/presets.json
        Resources/data/macros.json
        Resources/fonts/Poppins-Light.ttf
        Resources/fonts/Poppins-Regular.ttf
        Resources/fonts/Poppins-Medium.ttf)

# ---------------------------------------------------------------------------
# The plug-in
# ---------------------------------------------------------------------------
set(MAGIC_DEALR_DSP_SOURCES
    Source/dsp/Modules.cpp
    Source/dsp/FxChain.cpp
    Source/dsp/ColorEffects.cpp
    Source/dsp/SpaceEffects.cpp
    Source/dsp/MovementEffects.cpp
    Source/dsp/Library.cpp)

set(MAGIC_DEALR_PLUGIN_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/PresetManager.cpp
    Source/ui/CustomLookAndFeel.cpp
    Source/ui/Widgets.cpp
    Source/ui/ChainStrip.cpp
    Source/ui/FxColours.cpp
    Source/ui/SignalFlow.cpp
    Source/ui/MatterVisualizer.cpp
    Source/ui/MatterScene.cpp
    Source/ui/Panels.cpp
    Source/ui/DepthPainter.cpp
    Source/ui/ShadowLayer.cpp
    Source/ui/CircuitBoard.cpp)

if(MAGIC_DEALR_BUILD_PLUGIN)
juce_add_plugin(MagicDealr
    PRODUCT_NAME                "Magic Dealr"
    COMPANY_NAME                "w Dealr"
    COMPANY_COPYRIGHT           "w Dealr"
    BUNDLE_ID                   "com.wdealr.magicdealr"
    PLUGIN_MANUFACTURER_CODE    Wdlr
    PLUGIN_CODE                 Mgdl
    DESCRIPTION                 "Multiefectos creativo: color, espacio y movimiento para cualquier sonido"
    FORMATS                     VST3 Standalone
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES             Fx
    COPY_PLUGIN_AFTER_BUILD     ${MAGIC_DEALR_COPY_PLUGIN})

target_sources(MagicDealr PRIVATE ${MAGIC_DEALR_DSP_SOURCES} ${MAGIC_DEALR_PLUGIN_SOURCES})
target_include_directories(MagicDealr PRIVATE Source)

# The UI text is Spanish (UTF-8 sources): tell MSVC, which otherwise reads the system code page.
target_compile_options(MagicDealr PUBLIC $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

target_compile_definitions(MagicDealr PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(MagicDealr
    PRIVATE
        MagicDealrData
        melatonin_blur
        signalsmith-stretch
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_opengl
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
endif()

# ---------------------------------------------------------------------------
# DSP tests (console app, no GUI) - run with ctest
# ---------------------------------------------------------------------------
if(MAGIC_DEALR_BUILD_TESTS)
    enable_testing()
    juce_add_console_app(MagicDealrTests PRODUCT_NAME "MagicDealrTests")
    target_sources(MagicDealrTests PRIVATE tests/DspTests.cpp ${MAGIC_DEALR_DSP_SOURCES} ${MAGIC_DEALR_PLUGIN_SOURCES})
    target_include_directories(MagicDealrTests PRIVATE Source)
    target_compile_options(MagicDealrTests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    target_compile_definitions(MagicDealrTests PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
    target_compile_definitions(MagicDealrTests PRIVATE JucePlugin_Name="Magic Dealr" JucePlugin_VersionString="0.1.0")
    target_link_libraries(MagicDealrTests
        PRIVATE MagicDealrData melatonin_blur signalsmith-stretch juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_opengl
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    add_test(NAME Dsp COMMAND MagicDealrTests)
endif()

# ---------------------------------------------------------------------------
# Sound library: SpaceGen renders the impulse responses and textures (Source/dsp/SpaceLibrary.h) from
# physical models, straight into the plug-in bundles (VST3: Contents/Resources/MagicDealrLibrary,
# Standalone: next to the app). Files of the current library version are reused between builds.
# ---------------------------------------------------------------------------
juce_add_console_app(MagicDealrSpaceGen PRODUCT_NAME "MagicDealrSpaceGen")
target_sources(MagicDealrSpaceGen PRIVATE tools/SpaceGen.cpp)
target_include_directories(MagicDealrSpaceGen PRIVATE Source)
target_compile_definitions(MagicDealrSpaceGen PRIVATE JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
target_compile_options(MagicDealrSpaceGen PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
target_link_libraries(MagicDealrSpaceGen
    PRIVATE juce::juce_audio_formats juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags)

set(MAGIC_DEALR_LIBRARY_CACHE "${CMAKE_BINARY_DIR}/MagicDealrLibrary" CACHE PATH "Where the rendered sound library is kept between builds")
add_custom_target(MagicDealrLibrary
    COMMAND MagicDealrSpaceGen "${MAGIC_DEALR_LIBRARY_CACHE}"
    COMMENT "Rendering the Magic Dealr sound library"
    VERBATIM)

if(MAGIC_DEALR_BUILD_PLUGIN)
    add_dependencies(MagicDealr_VST3 MagicDealrLibrary)
    add_dependencies(MagicDealr_Standalone MagicDealrLibrary)
    add_custom_command(TARGET MagicDealr_VST3 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${MAGIC_DEALR_LIBRARY_CACHE}"
                "$<GENEX_EVAL:$<TARGET_PROPERTY:MagicDealr_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>/Contents/Resources/MagicDealrLibrary"
        VERBATIM)
    add_custom_command(TARGET MagicDealr_Standalone POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${MAGIC_DEALR_LIBRARY_CACHE}"
                "$<TARGET_FILE_DIR:MagicDealr_Standalone>/MagicDealrLibrary"
        VERBATIM)
endif()

# ---------------------------------------------------------------------------
# Developer tool: renders the editor to a PNG (used to check the UI headlessly)
# ---------------------------------------------------------------------------
if(MAGIC_DEALR_BUILD_TOOLS)
    juce_add_console_app(MagicDealrSnapshot PRODUCT_NAME "MagicDealrSnapshot")
    target_sources(MagicDealrSnapshot PRIVATE tools/Snapshot.cpp
        ${MAGIC_DEALR_DSP_SOURCES} ${MAGIC_DEALR_PLUGIN_SOURCES})
    target_include_directories(MagicDealrSnapshot PRIVATE Source)
    target_compile_options(MagicDealrSnapshot PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    target_compile_definitions(MagicDealrSnapshot PRIVATE
        JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0 MAGIC_DEALR_SNAPSHOT_TOOL=1
        JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Name="Magic Dealr" JucePlugin_VersionString="0.1.0")
    target_link_libraries(MagicDealrSnapshot
        PRIVATE MagicDealrData melatonin_blur signalsmith-stretch juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_opengl
        PUBLIC juce::juce_recommended_config_flags)
endif()
