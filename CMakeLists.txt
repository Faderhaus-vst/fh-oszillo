cmake_minimum_required(VERSION 3.22)

# Statische MSVC-Runtime: das Plugin braucht kein extra VC++-Redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" APP_VERSION LIMIT_COUNT 1)
string(STRIP "${APP_VERSION}" APP_VERSION)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")

project(PbOszillo VERSION ${APP_VERSION})

add_subdirectory(libs/JUCE)
include(dsys/DesignSystem.cmake)   # Designsystem; "design/" ist hier der freigegebene Entwurf
include(kit/PbKit.cmake)

# Schriften (OFL) und Metall-Texturen des Entwurfs
juce_add_binary_data(OszilloAssets HEADER_NAME OszilloAssets.h NAMESPACE OszilloAssets SOURCES
    Resources/fonts/BarlowSemiCondensed-Medium.ttf Resources/fonts/BarlowSemiCondensed-SemiBold.ttf
    Resources/fonts/BarlowSemiCondensed-Bold.ttf Resources/fonts/BarlowSemiCondensed-ExtraBold.ttf
    Resources/fonts/ShareTechMono-Regular.ttf Resources/textur-h.png Resources/textur-v.png)
set_target_properties(OszilloAssets PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

pb_add_plugin(PbOszillo
    NAME        "FH Oszillo"
    CODE        Oszl
    SYNTH
    CATEGORIES  Instrument Synth
    SOURCES     Source/Params.cpp Source/Presets.cpp Source/Packs.cpp Source/Processor.cpp
                Source/Dsp/Wavetables.cpp Source/Dsp/Filter.cpp Source/Dsp/Fx.cpp Source/Dsp/Engine.cpp
                Source/Ui/Look.cpp Source/Ui/Widgets.cpp Source/Ui/Pages.cpp Source/Ui/Editor.cpp
    STRINGS     Source/Strings.cpp)
target_link_libraries(PbOszillo PRIVATE OszilloAssets juce::juce_audio_processors)
if(MSVC)
    target_compile_options(PbOszillo PRIVATE /bigobj /fp:fast)
endif()

# Messprogramm (Kern, Processor, Zustand) und Bilder aller Seiten; HostCheck lädt das gebaute Bundle wie eine DAW
add_executable(PbOszilloTest Tests/OszilloTest.cpp)
add_executable(PbOszilloShots Tools/Shots.cpp)
# Schreibt die Presets des Packs "Night Shift" als Dateien (Repo oszillo-presets)
add_executable(PbOszilloStarterPack EXCLUDE_FROM_ALL Tools/StarterPack.cpp)
foreach(tool PbOszilloTest PbOszilloShots PbOszilloStarterPack)
    target_link_libraries(${tool} PRIVATE PbOszillo)
    target_compile_definitions(${tool} PRIVATE $<TARGET_PROPERTY:PbOszillo,COMPILE_DEFINITIONS>)
    target_include_directories(${tool} PRIVATE $<TARGET_PROPERTY:PbOszillo,INCLUDE_DIRECTORIES>)
    target_compile_features(${tool} PRIVATE cxx_std_17)
    if(MSVC)
        target_compile_options(${tool} PRIVATE /utf-8 /bigobj)
    endif()
endforeach()
add_test(NAME PbOszilloTest COMMAND PbOszilloTest)

juce_add_console_app(PbOszilloHostCheck PRODUCT_NAME "PbOszilloHostCheck")
target_sources(PbOszilloHostCheck PRIVATE Tests/HostCheck.cpp)
target_include_directories(PbOszilloHostCheck PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/kit)
target_compile_definitions(PbOszilloHostCheck PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(PbOszilloHostCheck PRIVATE juce::juce_audio_processors juce::juce_audio_formats juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
if(MSVC)
    target_compile_options(PbOszilloHostCheck PRIVATE /utf-8)
endif()
