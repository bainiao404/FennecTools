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

add_library(fennec_widget_api INTERFACE)
target_include_directories(fennec_widget_api INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/fennec_widget_api/include")
target_link_libraries(fennec_widget_api INTERFACE Qt6::Core)
target_compile_features(fennec_widget_api INTERFACE cxx_std_20)

add_library(fennec_addon_api INTERFACE)
target_include_directories(fennec_addon_api INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/fennec_addon_api/include")
target_link_libraries(fennec_addon_api INTERFACE Qt6::Core)
target_compile_features(fennec_addon_api INTERFACE cxx_std_20)

add_library(fennec_favicon STATIC
    fennec_favicon/include/fennec/favicon/favicon_url.h
    fennec_favicon/include/fennec/favicon/favicon_cache.h
    fennec_favicon/include/fennec/favicon/favicon_service.h
    fennec_favicon/src/favicon_url.cpp
    fennec_favicon/src/favicon_cache.cpp
    fennec_favicon/src/favicon_service.cpp
)
target_include_directories(fennec_favicon PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/fennec_favicon/include")
target_link_libraries(fennec_favicon PUBLIC
    fennec_addon_api Qt6::Core Qt6::Gui Qt6::Network)
target_compile_features(fennec_favicon PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(fennec_favicon PRIVATE /W4 /WX)
endif()

if(MSVC)
    add_compile_options(
        $<$<COMPILE_LANGUAGE:CXX>:/utf-8>
        $<$<COMPILE_LANGUAGE:CXX>:/permissive->
        $<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus>)
endif()

add_library(fennec_protocol STATIC
    fennec_protocol/src/codec.cpp
    fennec_protocol/src/frame_reader.cpp
    fennec_protocol/src/text_splitter.cpp
    fennec_protocol/src/tile_document.cpp
)
target_include_directories(fennec_protocol PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/fennec_protocol/include")
target_compile_features(fennec_protocol PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(fennec_protocol PRIVATE /W4 /WX)
endif()

add_library(fennec_transport STATIC
    fennec_transport/src/rfcomm_transport.cpp
    fennec_transport/src/frame_writer.cpp
    fennec_transport/src/lan/lan_discovery_codec.cpp
    fennec_transport/src/lan/lan_discovery_limiter.cpp
    fennec_transport/src/lan/lan_pairing_code.cpp
    fennec_transport/src/lan/lan_device_book.cpp
    fennec_transport/src/lan/lan_auth_limiter.cpp
    fennec_transport/src/lan/lan_addresses.cpp
    fennec_transport/src/lan/tcp_transport.cpp
    fennec_transport/include/fennec/transport/rfcomm_transport.h
    fennec_transport/include/fennec/transport/frame_writer.h
    fennec_transport/include/fennec/transport/lan/lan_discovery_codec.h
    fennec_transport/include/fennec/transport/lan/lan_discovery_limiter.h
    fennec_transport/include/fennec/transport/lan/lan_pairing_code.h
    fennec_transport/include/fennec/transport/lan/lan_device_book.h
    fennec_transport/include/fennec/transport/lan/lan_auth_limiter.h
    fennec_transport/include/fennec/transport/lan/lan_addresses.h
    fennec_transport/include/fennec/transport/lan/tcp_transport.h
)
target_include_directories(fennec_transport PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/fennec_transport/include")
target_link_libraries(fennec_transport PUBLIC fennec_protocol Qt6::Core Qt6::Bluetooth Qt6::Network)
target_compile_features(fennec_transport PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(fennec_transport PRIVATE /W4 /WX)
endif()

add_library(fennec_domain STATIC
    fennec_domain/src/session.cpp
    fennec_domain/src/core_executor.cpp
    fennec_domain/src/inject_worker.cpp
    fennec_domain/src/hotkey_map.cpp
    fennec_domain/src/app_paths.cpp
    fennec_domain/src/agent_settings.cpp
    fennec_domain/src/taskbar/taskbar_model.cpp
    fennec_domain/src/attachments/attachment_transfer_service.cpp
    fennec_domain/src/messages/message_service.cpp
    fennec_domain/src/messages/chat_session_bridge.cpp
    fennec_domain/src/folders/folder_session.cpp
    fennec_domain/src/folders/folder_sync_models.cpp
    fennec_domain/src/folders/folder_sync_worker.cpp
    fennec_domain/src/folders/folder_sync_session.cpp
    fennec_domain/src/tiles/tile_layout.cpp
    fennec_domain/src/tiles/tile_session.cpp
    fennec_domain/src/screen_time/screen_time_tracker.cpp
    fennec_domain/src/screen_time/screen_time_limit_evaluator.cpp
    fennec_domain/src/screen_time/screen_time_break_evaluator.cpp
    fennec_domain/src/clipboard/clipboard_session.cpp
    fennec_domain/src/audio/audio_session.cpp
    fennec_domain/src/input/input_session.cpp
    fennec_domain/src/taskbar/taskbar_session.cpp
    fennec_domain/include/fennec/domain/screen_time/screen_time_model.h
    fennec_domain/include/fennec/domain/screen_time/screen_time_tracker.h
    fennec_domain/include/fennec/domain/screen_time/screen_time_limit_evaluator.h
    fennec_domain/include/fennec/domain/screen_time/screen_time_break_evaluator.h
    fennec_domain/include/fennec/domain/session.h
    fennec_domain/include/fennec/domain/frame_router.h
    fennec_domain/include/fennec/domain/clipboard/clipboard_session.h
    fennec_domain/include/fennec/domain/audio/audio_session.h
    fennec_domain/include/fennec/domain/input/input_session.h
    fennec_domain/include/fennec/domain/taskbar/taskbar_session.h
    fennec_domain/include/fennec/domain/ports/i_message_sender.h
    fennec_domain/include/fennec/domain/ports/i_clipboard_table_link.h
    fennec_domain/include/fennec/domain/core_executor.h
    fennec_domain/include/fennec/domain/inject_worker.h
    fennec_domain/include/fennec/domain/config/hotkey_map.h
    fennec_domain/include/fennec/domain/config/app_paths.h
    fennec_domain/include/fennec/domain/config/agent_settings.h
)
target_include_directories(fennec_domain PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/fennec_domain/include")
target_link_libraries(fennec_domain PUBLIC fennec_protocol Qt6::Core)
target_compile_features(fennec_domain PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(fennec_domain PRIVATE /W4 /WX)
endif()

add_library(fennec_platform STATIC
    fennec_platform/src/windows_input_injector.cpp
    fennec_platform/src/clipboard_image.cpp
    fennec_platform/src/windows_clipboard.cpp
    fennec_platform/include/fennec/platform/windows_clipboard.h
    fennec_platform/src/taskbar_probe.cpp
    fennec_platform/include/fennec/platform/taskbar_probe.h
    fennec_platform/src/audio_probe.cpp
    fennec_platform/include/fennec/platform/audio_probe.h
    fennec_platform/src/audio_endpoints.cpp
    fennec_platform/include/fennec/platform/audio_endpoints.h
    fennec_platform/src/audio_route.cpp
    fennec_platform/include/fennec/platform/audio_route.h
    fennec_platform/src/audio_decode.cpp
    fennec_platform/src/audio_capture.cpp
    fennec_platform/include/fennec/platform/audio_capture.h
    fennec_platform/src/audio_mic.cpp
    fennec_platform/include/fennec/platform/audio_mic.h
    fennec_platform/src/lan_crypto.cpp
    fennec_platform/include/fennec/platform/audio_decode.h
    fennec_platform/src/input_probe.cpp
    fennec_platform/include/fennec/platform/input_probe.h
    fennec_platform/src/windows_clipboard_port.cpp
    fennec_platform/include/fennec/platform/windows_clipboard_port.h
    fennec_platform/src/windows_taskbar_service.cpp
    fennec_platform/include/fennec/platform/windows_taskbar_service.h
    fennec_platform/src/folder_shell.cpp
    fennec_platform/src/folder_watcher.cpp
    fennec_platform/include/fennec/platform/folder_shell.h
    fennec_platform/include/fennec/platform/folder_watcher.h
    fennec_platform/src/tile_actions.cpp
    fennec_platform/include/fennec/platform/tile_actions.h
    fennec_platform/src/tile_icons.cpp
    fennec_platform/include/fennec/platform/tile_icons.h
    fennec_platform/src/tile_apps.cpp
    fennec_platform/include/fennec/platform/tile_apps.h
    fennec_platform/src/vigem_gamepad.cpp
    fennec_platform/include/fennec/platform/vigem_gamepad.h
    fennec_platform/src/desktop_monitor.cpp
    fennec_platform/include/fennec/platform/desktop_monitor.h
    fennec_platform/src/input_stats_monitor.cpp
    fennec_platform/include/fennec/platform/input_stats_monitor.h
)
target_include_directories(fennec_platform PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/fennec_platform/include")
target_link_libraries(fennec_platform PUBLIC fennec_domain Qt6::Gui shell32 dwmapi ole32 propsys user32 gdi32
    mfplat mf mfuuid bcrypt wtsapi32 version uuid)
target_compile_definitions(fennec_platform PRIVATE WIN32_LEAN_AND_MEAN)
target_compile_features(fennec_platform PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(fennec_platform PRIVATE /W4 /WX)
endif()

add_library(fennec_host STATIC
    fennec_host/src/connection/link_runner.cpp
    fennec_host/src/connection/frame_writer_sender.cpp
    fennec_host/src/app/app_controller.cpp
    fennec_host/src/connection/connection_controller.cpp
    fennec_host/src/files/file_transfer_controller.cpp
    fennec_host/src/clipboard/clipboard_controller.cpp
    fennec_host/src/clipboard/clipboard_table_store.cpp
    fennec_host/src/clipboard/clipboard_table_sync.cpp
    fennec_host/src/clipboard/clipboard_thumbnail_cache.cpp
    fennec_host/src/screen_time/screen_time_controller.cpp
    fennec_host/src/settings/settings_controller.cpp
    fennec_host/src/files/shared_files_controller.cpp
    fennec_host/src/tiles/tile_controller.cpp
    fennec_host/src/connection/lan_auth.cpp
    fennec_host/src/connection/lan_server.cpp
    fennec_host/src/connection/lan_discovery_responder.cpp
    fennec_host/src/connection/lan_session_runner.cpp
    fennec_host/src/audio/audio_stream_service.cpp
    fennec_host/src/audio/mic_stream_service.cpp
    fennec_host/src/chat/sqlite_message_repository.cpp
    fennec_host/src/chat/thumbnail_service.cpp
    fennec_host/src/chat/chat_controller.cpp
    fennec_host/src/screen_time/sqlite_screen_time_repository.cpp
    fennec_host/src/screen_time/screen_time_service.cpp
    fennec_host/include/fennec/host/chat/chat_controller.h
    fennec_host/include/fennec/host/connection/connection_controller.h
    fennec_host/include/fennec/host/files/file_transfer_controller.h
    fennec_host/include/fennec/host/clipboard/clipboard_controller.h
    fennec_host/include/fennec/host/clipboard/clipboard_table_store.h
    fennec_host/include/fennec/host/clipboard/clipboard_table_sync.h
    fennec_host/include/fennec/host/clipboard/clipboard_thumbnail_cache.h
    fennec_host/include/fennec/host/screen_time/screen_time_controller.h
    fennec_host/include/fennec/host/settings/settings_controller.h
    fennec_host/include/fennec/host/files/shared_files_controller.h
    fennec_host/include/fennec/host/tiles/tile_controller.h
    fennec_host/include/fennec/host/chat/sqlite_message_repository.h
    fennec_host/include/fennec/host/chat/thumbnail_service.h
    fennec_host/include/fennec/host/screen_time/sqlite_screen_time_repository.h
    fennec_host/include/fennec/host/screen_time/screen_time_service.h
    fennec_host/include/fennec/host/connection/link_runner.h
    fennec_host/include/fennec/host/connection/frame_writer_sender.h
    fennec_host/include/fennec/host/app/app_controller.h
    fennec_host/include/fennec/host/audio/audio_stream_service.h
    fennec_host/include/fennec/host/audio/mic_stream_service.h
    fennec_host/include/fennec/host/connection/lan_auth.h
    fennec_host/include/fennec/host/connection/lan_server.h
    fennec_host/include/fennec/host/connection/lan_discovery_responder.h
    fennec_host/include/fennec/host/connection/lan_session_runner.h
)
target_include_directories(fennec_host PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/fennec_host/include")
target_link_libraries(fennec_host PUBLIC fennec_domain fennec_transport fennec_platform Qt6::Core Qt6::Bluetooth
    Qt6::Sql Qt6::Gui)
target_compile_features(fennec_host PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(fennec_host PRIVATE /W4 /WX)
endif()

add_library(fennec_addon_host STATIC
    fennec_addon_host/addon_manager.cpp
    fennec_addon_host/include/fennec/addon_host/addon_manager.h
)
target_include_directories(fennec_addon_host PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/fennec_addon_host/include")
target_link_libraries(fennec_addon_host PUBLIC fennec_addon_api Qt6::Core Qt6::Widgets)
target_compile_features(fennec_addon_host PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(fennec_addon_host PRIVATE /W4 /WX)
endif()

set(MINIZ_SOURCES
    third_party/miniz/miniz.c
    third_party/miniz/miniz_tdef.c
    third_party/miniz/miniz_tinfl.c
    third_party/miniz/miniz_zip.c
)
set_source_files_properties(${MINIZ_SOURCES} PROPERTIES LANGUAGE CXX)
add_library(quickjs STATIC
    third_party/quickjs/quickjs.c
    third_party/quickjs/dtoa.c
    third_party/quickjs/libregexp.c
    third_party/quickjs/libunicode.c
)
target_include_directories(quickjs PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/quickjs")
set_target_properties(quickjs PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
target_compile_definitions(quickjs PRIVATE
    _GNU_SOURCE WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0601)
if(MSVC)
    target_compile_options(quickjs PRIVATE /W0 /experimental:c11atomics)
endif()

add_library(miniz STATIC ${MINIZ_SOURCES})
target_include_directories(miniz PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/miniz")
if(MSVC)
    target_compile_options(miniz PRIVATE /W3)
endif()

add_library(fennec_addon_negone_core STATIC
    fennec_addon_negone/negone_layout.cpp
    fennec_addon_negone/negone_layout.h
    fennec_addon_negone/negone_settings.cpp
    fennec_addon_negone/negone_settings.h
    fennec_addon_negone/github_contrib.cpp
    fennec_addon_negone/github_contrib.h
    fennec_addon_negone/system_metrics.cpp
    fennec_addon_negone/system_metrics.h
    fennec_addon_negone/web_search.cpp
    fennec_addon_negone/web_search.h
    fennec_addon_negone/bookmark_model.cpp
    fennec_addon_negone/bookmark_model.h
    fennec_addon_negone/todo_store.cpp
    fennec_addon_negone/todo_store.h
    fennec_addon_negone/folder_items.cpp
    fennec_addon_negone/folder_items.h
    fennec_addon_negone/widget_descriptor.h
    fennec_addon_negone/widget_descriptor_store.cpp
    fennec_addon_negone/widget_descriptor_store.h
    fennec_addon_negone/widget_catalog.cpp
    fennec_addon_negone/widget_catalog.h
    fennec_addon_negone/widget_package_manifest.cpp
    fennec_addon_negone/widget_package_manifest.h
    fennec_addon_negone/widget_package_state.cpp
    fennec_addon_negone/widget_package_state.h
    fennec_addon_negone/widget_package_importer.cpp
    fennec_addon_negone/widget_package_importer.h
    fennec_addon_negone/declarative_js_runtime.cpp
    fennec_addon_negone/declarative_js_runtime.h
    fennec_addon_negone/declarative_file_bridge.cpp
    fennec_addon_negone/declarative_file_bridge.h
)
target_include_directories(fennec_addon_negone_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/fennec_addon_negone")
target_link_libraries(fennec_addon_negone_core PUBLIC Qt6::Core Qt6::Gui Qt6::Sql)
if(WIN32)
    target_link_libraries(fennec_addon_negone_core PUBLIC pdh dxgi iphlpapi)
endif()
target_link_libraries(fennec_addon_negone_core PRIVATE miniz quickjs)
target_compile_features(fennec_addon_negone_core PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(fennec_addon_negone_core PRIVATE /W4 /WX)
endif()

add_library(fennec_addon_negone MODULE
    fennec_addon_negone/negone_addon.cpp
    fennec_addon_negone/negone_addon.h
    fennec_addon_negone/panel_window.cpp
    fennec_addon_negone/panel_window.h
    fennec_addon_negone/hotkey.cpp
    fennec_addon_negone/hotkey.h
    fennec_addon_negone/settings_widget.cpp
    fennec_addon_negone/settings_widget.h
    fennec_addon_negone/widget_context.h
    fennec_addon_negone/widget_provider.h
    fennec_addon_negone/widget_registry.cpp
    fennec_addon_negone/widget_registry.h
    fennec_addon_negone/widget_builtin_providers.cpp
    fennec_addon_negone/widget_builtin_providers.h
    fennec_addon_negone/declarative_widget_provider.cpp
    fennec_addon_negone/declarative_widget_provider.h
    fennec_addon_negone/native_widget_provider.cpp
    fennec_addon_negone/native_widget_provider.h
    fennec_addon_negone/widget_package_manager.cpp
    fennec_addon_negone/widget_package_manager.h
    fennec_addon_negone/widget_package_dialog.cpp
    fennec_addon_negone/widget_package_dialog.h
    fennec_addon_negone/declarative_widget_view.cpp
    fennec_addon_negone/declarative_widget_view.h
    fennec_addon_negone/declarative_ui_renderer.cpp
    fennec_addon_negone/declarative_ui_renderer.h
    fennec_addon_negone/widget_config_dialog.cpp
    fennec_addon_negone/widget_config_dialog.h
    fennec_addon_negone/widgets_basic.cpp
    fennec_addon_negone/todo_content.cpp
    fennec_addon_negone/todo_content.h
    fennec_addon_negone/widgets_basic.h
    fennec_addon_negone/widgets_host.cpp
    fennec_addon_negone/widgets_host.h
    fennec_addon_negone/widgets_content.cpp
    fennec_addon_negone/widgets_content.h
    fennec_addon_negone/widgets_resources.cpp
    fennec_addon_negone/widgets_resources.h
    fennec_addon_negone/widgets_websearch.cpp
    fennec_addon_negone/widgets_websearch.h
    fennec_addon_negone/browser_catalog.cpp
    fennec_addon_negone/browser_catalog.h
    fennec_addon_negone/bookmark_sources.cpp
    fennec_addon_negone/bookmark_sources.h
    fennec_addon_negone/widgets_bookmarks.cpp
    fennec_addon_negone/widgets_bookmarks.h
    fennec_addon_negone/bookmark_icons.qrc
    fennec_addon_negone/media_worker.cpp
    fennec_addon_negone/media_worker.h
    fennec_addon_negone/widget_frame.cpp
    fennec_addon_negone/widget_frame.h
    fennec_addon_negone/grid_page.cpp
    fennec_addon_negone/grid_page.h
    fennec_addon_negone/widget_gallery.cpp
    fennec_addon_negone/widget_gallery.h
    fennec_addon_negone/negone.json
)
# C++/WinRT projection for SMTC ships with the Windows SDK (no NuGet dependency).
if(WIN32)
    set(FENNEC_CPPWINRT_INCLUDE
        "$ENV{WindowsSdkDir}Include/$ENV{WindowsSDKVersion}cppwinrt")
    if(NOT EXISTS "${FENNEC_CPPWINRT_INCLUDE}/winrt/base.h")
        file(GLOB FENNEC_CPPWINRT_CANDIDATES
            "C:/Program Files (x86)/Windows Kits/10/Include/*/cppwinrt")
        if(FENNEC_CPPWINRT_CANDIDATES)
            list(GET FENNEC_CPPWINRT_CANDIDATES 0 FENNEC_CPPWINRT_INCLUDE)
        else()
            message(FATAL_ERROR "Windows SDK C++/WinRT headers not found")
        endif()
    endif()
endif()
target_include_directories(fennec_addon_negone PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/fennec_addon_negone"
    ${FENNEC_CPPWINRT_INCLUDE})
target_link_libraries(fennec_addon_negone PRIVATE
    fennec_addon_api fennec_widget_api fennec_addon_negone_core miniz Qt6::Widgets Qt6::Gui
    Qt6::Core Qt6::Network shell32 user32 advapi32 windowsapp)
target_compile_features(fennec_addon_negone PRIVATE cxx_std_20)
set_target_properties(fennec_addon_negone PROPERTIES
    OUTPUT_NAME negone
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/addons/com.fennectools.negone"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/addons/com.fennectools.negone")
if(MSVC)
    target_compile_options(fennec_addon_negone PRIVATE /W4)
endif()

add_library(fennec_native_widget_fixture MODULE
    fennec_tests/fixtures/native_widget_fixture/native_widget_fixture.cpp
    fennec_tests/fixtures/native_widget_fixture/provider.json
)
target_link_libraries(fennec_native_widget_fixture PRIVATE fennec_widget_api Qt6::Core Qt6::Widgets)
set_target_properties(fennec_native_widget_fixture PROPERTIES
    OUTPUT_NAME provider
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/widget-fixtures/native-demo"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/widget-fixtures/native-demo")

add_library(fennec_native_widget_bad_api MODULE
    fennec_tests/fixtures/native_widget_bad_api/native_widget_bad_api.cpp
    fennec_tests/fixtures/native_widget_bad_api/provider.json
)
target_link_libraries(fennec_native_widget_bad_api PRIVATE fennec_widget_api Qt6::Core Qt6::Widgets)
set_target_properties(fennec_native_widget_bad_api PROPERTIES
    OUTPUT_NAME provider
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/widget-fixtures/native-bad"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/widget-fixtures/native-bad")

add_library(fennec_addon_fixture MODULE
    fennec_tests/fixtures/addon_fixture/fixture_addon.cpp
    fennec_tests/fixtures/addon_fixture/fixture.json
)
target_include_directories(fennec_addon_fixture PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/fennec_tests/fixtures/addon_fixture")
target_link_libraries(fennec_addon_fixture PRIVATE fennec_addon_api Qt6::Core)
set_target_properties(fennec_addon_fixture PROPERTIES
    OUTPUT_NAME fixture
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/addons-test/com.fennectools.fixture"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/addons-test/com.fennectools.fixture")
if(MSVC)
    target_compile_options(fennec_addon_fixture PRIVATE /W4 /WX)
endif()

add_executable(fennec_agent fennec_cli/main.cpp)
set_target_properties(fennec_agent PROPERTIES OUTPUT_NAME FennecToolsCli)
target_link_libraries(fennec_agent PRIVATE fennec_host fennec_platform fennec_domain fennec_transport Qt6::Core Qt6::Bluetooth xinput)
add_custom_command(TARGET fennec_agent POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/vigem/ViGEmClient.dll"
        "$<TARGET_FILE_DIR:fennec_agent>/ViGEmClient.dll")
target_compile_definitions(fennec_agent PRIVATE FENNEC_APP_VERSION="${PROJECT_VERSION}")
if(MSVC)
    target_compile_options(fennec_agent PRIVATE /W4 /WX)
endif()

add_executable(fennec_agent_ui
    fennec_ui/shell/main.cpp
    fennec_ui/shell/app_shell.cpp
    fennec_ui/shell/app_shell.h
    fennec_ui/shell/tray_host.cpp
    fennec_ui/shell/tray_host.h
    fennec_ui/shell/gate_window.cpp
    fennec_ui/shell/gate_window.h
    fennec_ui/components/widget_components.cpp
    fennec_ui/components/widget_components.h
    fennec_ui/pages/logs/logs_page.cpp
    fennec_ui/pages/logs/logs_page.h
    fennec_ui/pages/clipboard/clipboard_page.cpp
    fennec_ui/pages/clipboard/clipboard_page.h
    fennec_ui/pages/shared/shared_page.cpp
    fennec_ui/pages/shared/shared_page.h
    fennec_ui/pages/chat/chat_page.cpp
    fennec_ui/pages/chat/chat_page.h
    fennec_ui/pages/settings/settings_page.cpp
    fennec_ui/pages/settings/settings_page.h
    fennec_ui/components/addon_host_services.cpp
    fennec_ui/components/addon_host_services.h
    fennec_ui/pages/connection/connection_page.cpp
    fennec_ui/pages/connection/connection_page.h
    fennec_ui/pages/tile_editor/tile_editor_page.cpp
    fennec_ui/pages/tile_editor/tile_editor_page.h
    fennec_ui/pages/screen_time/screen_time_page.cpp
    fennec_ui/pages/screen_time/screen_time_page.h
    fennec_ui/components/input_heatmap_widgets.cpp
    fennec_ui/components/input_heatmap_widgets.h
    fennec_ui/ui.qrc
    "${CMAKE_CURRENT_BINARY_DIR}/generated/agent.rc"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/app.manifest"
)
set_target_properties(fennec_agent_ui PROPERTIES OUTPUT_NAME FennecTools)
target_include_directories(fennec_agent_ui PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/fennec_ui")
target_link_libraries(fennec_agent_ui PRIVATE fennec_addon_host fennec_favicon fennec_host fennec_platform fennec_domain fennec_transport Qt6::Widgets Qt6::Gui Qt6::Core Qt6::Network Qt6::Svg user32 psapi)
target_compile_features(fennec_agent_ui PRIVATE cxx_std_20)
target_compile_definitions(fennec_agent_ui PRIVATE FENNEC_APP_VERSION="${PROJECT_VERSION}")
if(MSVC)
    target_compile_options(fennec_agent_ui PRIVATE /W4 /WX)
    # Release builds are GUI subsystem: no console window is ever created. Debug keeps
    # the console subsystem for logs. mainCRTStartup preserves the normal main() entry.
    target_link_options(fennec_agent_ui PRIVATE
        "$<$<NOT:$<CONFIG:Debug>>:/SUBSYSTEM:WINDOWS>"
        "$<$<NOT:$<CONFIG:Debug>>:/ENTRY:mainCRTStartup>"
        /STACK:8388608)
endif()

add_executable(fennec_tests
    fennec_tests/main.cpp
    fennec_tests/test_vectors.cpp
    fennec_tests/sync_codec_test.cpp
    fennec_tests/tile_codec_test.cpp
    fennec_tests/tile_layout_test.cpp
    fennec_tests/tile_session_test.cpp
    fennec_tests/screen_time_test.cpp
    fennec_tests/screen_time_controller_test.cpp
    fennec_tests/settings_controller_test.cpp
    fennec_tests/shared_files_controller_test.cpp
    fennec_tests/tile_controller_test.cpp
    fennec_tests/connection_controller_test.cpp
    fennec_tests/file_transfer_controller_test.cpp
    fennec_tests/frame_router_test.cpp
    fennec_tests/platform_clipboard_test.cpp
    fennec_tests/core_executor_test.cpp
    fennec_tests/frame_writer_test.cpp
    fennec_tests/inject_worker_test.cpp
    fennec_tests/session_test.cpp
    fennec_tests/hotkey_map_test.cpp
    fennec_tests/link_runner_test.cpp
    fennec_tests/agent_settings_test.cpp
    fennec_tests/addon_manager_test.cpp
    fennec_tests/favicon_api_test.cpp
    fennec_tests/favicon_url_test.cpp
    fennec_tests/favicon_cache_test.cpp
    fennec_tests/favicon_service_test.cpp
    fennec_tests/negone_layout_test.cpp
    fennec_tests/negone_settings_test.cpp
    fennec_tests/negone_todo_store_test.cpp
    fennec_tests/system_metrics_test.cpp
    fennec_tests/input_stats_monitor_test.cpp
    fennec_tests/web_search_test.cpp
    fennec_tests/widget_descriptor_store_test.cpp
    fennec_tests/folder_items_test.cpp
    fennec_tests/bookmark_model_test.cpp
    fennec_tests/widget_package_test.cpp
    fennec_tests/widget_package_state_test.cpp
    fennec_tests/widget_package_importer_test.cpp
    fennec_tests/native_widget_api_test.cpp
    fennec_tests/quickjs_direct_test.cpp
    fennec_tests/declarative_js_test.cpp
    fennec_tests/declarative_file_bridge_test.cpp
    fennec_tests/github_contrib_test.cpp
    fennec_tests/lan_crypto_test.cpp
    fennec_tests/lan_models_test.cpp
    fennec_tests/lan_auth_test.cpp
    fennec_tests/taskbar_model_test.cpp
    fennec_tests/file_transfer_test.cpp
    fennec_tests/message_service_test.cpp
    fennec_tests/sqlite_message_repository_test.cpp
    fennec_tests/sqlite_screen_time_repository_test.cpp
    fennec_tests/chat_session_bridge_test.cpp
    fennec_tests/clipboard_controller_test.cpp
    fennec_tests/clipboard_table_store_test.cpp
    fennec_tests/clipboard_thumbnail_test.cpp
    fennec_tests/chat_controller_test.cpp
    fennec_tests/thumbnail_service_test.cpp
    fennec_tests/folder_session_test.cpp
    fennec_tests/folder_sync_test.cpp
    fennec_tests/audio_endpoints_test.cpp
    fennec_tests/fuzz_test.cpp
    fennec_tests/soak_test.cpp
    fennec_tests/test_support.h
)
set_target_properties(fennec_tests PROPERTIES OUTPUT_NAME FennecToolsTests)
target_include_directories(fennec_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/quickjs"
    "${CMAKE_CURRENT_SOURCE_DIR}/fennec_tests"
)
target_link_libraries(fennec_tests PRIVATE fennec_addon_host fennec_favicon fennec_addon_negone_core
    fennec_protocol fennec_platform fennec_domain fennec_host fennec_widget_api Qt6::Core Qt6::Gui
    Qt6::Network psapi)
add_dependencies(fennec_tests fennec_addon_fixture fennec_native_widget_fixture
    fennec_native_widget_bad_api)
if(MSVC)
    target_link_options(fennec_tests PRIVATE /STACK:8388608)
endif()
target_compile_definitions(fennec_tests PRIVATE
    FENNEC_VECTORS_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../docs/protocol/test-vectors.json"
    FENNEC_LAN_AUTH_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../docs/protocol/lan-auth-vectors.json"
    FENNEC_LAN_DISCOVERY_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../docs/protocol/lan-discovery-vectors.json"
    FENNEC_WIDGET_FIXTURES_PATH="${CMAKE_CURRENT_SOURCE_DIR}/fennec_tests/fixtures/widget_packages"
    FENNEC_NATIVE_FIXTURES_DIR="${CMAKE_BINARY_DIR}/bin/widget-fixtures"
)
if(MSVC)
    # doctest/Qt headers are third-party; keep warnings visible but do not fail the build.
    target_compile_options(fennec_tests PRIVATE /W4)
endif()

enable_testing()
add_test(NAME protocol_tests COMMAND fennec_tests)
set_tests_properties(protocol_tests PROPERTIES LABELS "unit;protocol")

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME layer_guard
        COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_layers.py" --strict)
    set_tests_properties(layer_guard PROPERTIES LABELS "unit;architecture")
endif()

# CTest runs without the developer's PATH: prepend the Qt DLL directory explicitly.
get_target_property(_qt_core_location Qt6::Core IMPORTED_LOCATION_RELEASE)
if(NOT _qt_core_location)
    get_target_property(_qt_core_location Qt6::Core IMPORTED_LOCATION)
endif()
if(_qt_core_location)
    get_filename_component(_qt_bin_dir "${_qt_core_location}" DIRECTORY)
    get_filename_component(_qt_root_dir "${_qt_bin_dir}" DIRECTORY)
    set(_qt_plugins_dir "${_qt_root_dir}/plugins")
    set_tests_properties(protocol_tests PROPERTIES
        ENVIRONMENT_MODIFICATION
        "PATH=path_list_prepend:${_qt_bin_dir};QT_PLUGIN_PATH=path_list_prepend:${_qt_plugins_dir}")
endif()