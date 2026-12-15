if(NOT TARGET juce::juce_audio_processors OR NOT TARGET juce::juce_gui_basics)
    message(FATAL_ERROR "la_aa_ui needs the JUCE targets; add JUCE before adding this folder.")
endif()

if(NOT DEFINED ANALOG_FRAMEWORK_DIR)
    get_filename_component(ANALOG_FRAMEWORK_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
endif()

set(LA_AA_ART_DIR "${CMAKE_CURRENT_LIST_DIR}/../artwork/flat-minimal/svg")

# generated/backplate.svg comes from tools/prepare_artwork.py, generated/loading_placeholder.*
# from tools/make_loading_placeholder.py.
juce_add_binary_data(la_aa_ui_art
    HEADER_NAME LevelerArtData.h
    NAMESPACE LevelerArtData
    SOURCES
        ${CMAKE_CURRENT_LIST_DIR}/generated/backplate.svg
        ${LA_AA_ART_DIR}/meter_plate.svg
        ${LA_AA_ART_DIR}/meter_needle.svg
        ${LA_AA_ART_DIR}/screw_sidechain.svg
        ${LA_AA_ART_DIR}/knob_primary.svg
        ${LA_AA_ART_DIR}/switch.svg
        ${CMAKE_CURRENT_LIST_DIR}/generated/loading_placeholder.png
        ${CMAKE_CURRENT_LIST_DIR}/generated/loading_placeholder.bmp)

add_subdirectory("${ANALOG_FRAMEWORK_DIR}/plugins/common/ui" analog_ui_shared)

add_library(la_aa_ui STATIC
    EarlyLoadingCover.cpp
    LoadingPlaceholder.cpp
    LevelerArt.cpp
    LevelerControls.cpp
    LevelerEditor.cpp
    LevelerFaceplate.cpp
    MeterView.cpp
    ParameterLink.cpp
    VuMeter.cpp)
set_target_properties(la_aa_ui la_aa_ui_art PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(la_aa_ui PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}"
    "${CMAKE_CURRENT_LIST_DIR}/.."
    "${ANALOG_FRAMEWORK_DIR}/plugins/common/shell")
target_compile_features(la_aa_ui PUBLIC cxx_std_20)
target_compile_definitions(la_aa_ui PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=$<PLATFORM_ID:Linux> JUCE_LOAD_CURL_SYMBOLS_LAZILY=1 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(la_aa_ui
    PUBLIC
        juce::juce_audio_processors
        juce::juce_gui_basics
        analog_ui_shared
    PRIVATE
        la_aa_ui_art
        juce::juce_recommended_config_flags)
