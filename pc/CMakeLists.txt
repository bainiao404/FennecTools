cmake_minimum_required(VERSION 3.25)

# Single source of truth for the product version (shared with the Android build).
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/../VERSION" FENNEC_VERSION LIMIT_COUNT 1)
string(STRIP "${FENNEC_VERSION}" FENNEC_VERSION)
if(NOT FENNEC_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "Invalid VERSION file: '${FENNEC_VERSION}'")
endif()

project(FennecTools VERSION ${FENNEC_VERSION} LANGUAGES CXX C)

# Product identity: the only place branding strings are defined. Templates and
# packaging scripts must not hardcode names.
set(FENNEC_PRODUCT_DISPLAY "FennecTools")
set(FENNEC_COMPANY "FennecTools")
set(FENNEC_EXE_NAME "FennecTools")
set(FENNEC_MANIFEST_NAME "FennecTools.Agent")
set(FENNEC_VERSION_COMMA
    "${PROJECT_VERSION_MAJOR},${PROJECT_VERSION_MINOR},${PROJECT_VERSION_PATCH},0")
set(FENNEC_VERSION_QUAD "${PROJECT_VERSION}.0")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets Network Bluetooth Svg Sql)
qt_standard_project_setup()
set(CMAKE_AUTORCC ON)

# Version/identity metadata is generated from VERSION so the executable
# resources, manifest, package script and --version output cannot drift.
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/fennec_ui/agent.rc.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/agent.rc" @ONLY)
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/fennec_ui/app.manifest.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/app.manifest" @ONLY)

if(MSVC)
    add_compile_options(
        $<$<COMPILE_LANGUAGE:CXX>:/utf-8>
        $<$<COMPILE_LANGUAGE:CXX>:/permissive->
        $<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus>)
endif()

enable_testing()

# Dependency order: protocol <- transport <- domain <- platform/host <- ui;
# addon APIs and third-party libs are built first.
add_subdirectory(fennec_widget_api)
add_subdirectory(fennec_addon_api)
add_subdirectory(third_party)
add_subdirectory(fennec_favicon)
add_subdirectory(fennec_protocol)
add_subdirectory(fennec_transport)
add_subdirectory(fennec_domain)
add_subdirectory(fennec_platform)
add_subdirectory(fennec_host)
add_subdirectory(fennec_addon_host)
add_subdirectory(fennec_addon_negone)
add_subdirectory(fennec_cli)
add_subdirectory(fennec_ui)
add_subdirectory(fennec_tests)

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME layer_guard
        COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_layers.py" --strict)
    set_tests_properties(layer_guard PROPERTIES LABELS "unit;architecture")
endif()

