cmake_minimum_required(VERSION 3.25)

set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Oldest supported macOS")
# The plugin then runs on PCs without the Visual C++ runtime installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(asp_la_aa LANGUAGES C CXX)

# Lets the linker drop unused functions; Visual Studio projects leave this off.
if(MSVC)
    add_compile_options(/Gy)
endif()

option(ASP_BUILD_TESTS "Build the device tests (downloads Catch2)" OFF)

# The asp-framework repository, a git submodule in framework/.
set(ANALOG_FRAMEWORK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/framework")
if(NOT EXISTS "${ANALOG_FRAMEWORK_DIR}/core/CMakeLists.txt")
    message(FATAL_ERROR "framework/ is empty. Run: git submodule update --init --recursive")
endif()
include("${ANALOG_FRAMEWORK_DIR}/cmake/AspDependencies.cmake")
asp_find_juce()
asp_find_clap_juce_extensions()

# The framework's core library plus this repository's device model.
add_subdirectory("${ANALOG_FRAMEWORK_DIR}/core" core)
file(GLOB ASP_DEVICE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/core/devices/*/*.cpp")
target_sources(analog_core PRIVATE ${ASP_DEVICE_SOURCES})
target_include_directories(analog_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/core")

add_subdirectory(plugins/devices/la-aa)

if(ASP_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
