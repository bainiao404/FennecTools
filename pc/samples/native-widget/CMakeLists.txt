cmake_minimum_required(VERSION 3.25)
project(native_hello_provider LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Widgets)
qt_standard_project_setup()

# Keep the sample relocatable: resolve the SDK relative to this source tree.
get_filename_component(FENNEC_WIDGET_API_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/../../fennec_widget_api/include" ABSOLUTE)

add_library(provider MODULE provider.cpp provider.json)
target_include_directories(provider PRIVATE "${FENNEC_WIDGET_API_DIR}")
target_link_libraries(provider PRIVATE Qt6::Core Qt6::Widgets)
set_target_properties(provider PROPERTIES
    PREFIX ""
    OUTPUT_NAME provider
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/provider"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/provider")

# Build with the same Qt/MSVC toolchain as FennecTools.
# Then copy provider.dll next to widget.json and restart the app.