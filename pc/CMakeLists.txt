cmake_minimum_required(VERSION 3.25)

# Single source of truth for the product version (shared with the Android build).
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/../VERSION" FENNEC_VERSION LIMIT_COUNT 1)
string(STRIP "${FENNEC_VERSION}" FENNEC_VERSION)
if(NOT FENNEC_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "Invalid VERSION file: '${FENNEC_VERSION}'")
endif()

project(SimpleTouchAgent VERSION ${FENNEC_VERSION} LANGUAGES CXX C)

# Product identity: the only place branding strings are defined. Phase 1 flips
# these to FennecTools; templates and packaging scripts must not hardcode names.
set(FENNEC_PRODUCT_DISPLAY "SimpleTouch Agent")
set(FENNEC_COMPANY "SimpleTouch")
set(FENNEC_EXE_NAME "SimpleTouchAgent")
set(FENNEC_MANIFEST_NAME "SimpleTouch.Agent")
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
    "${CMAKE_CURRENT_SOURCE_DIR}/st_ui/agent.rc.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/agent.rc" @ONLY)
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/st_ui/app.manifest.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/app.manifest" @ONLY)

add_library(st_widget_api INTERFACE)
target_include_directories(st_widget_api INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/st_widget_api/include")
target_link_libraries(st_widget_api INTERFACE Qt6::Core)
target_compile_features(st_widget_api INTERFACE cxx_std_20)

add_library(st_addon_api INTERFACE)
target_include_directories(st_addon_api INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/st_addon_api/include")
target_link_libraries(st_addon_api INTERFACE Qt6::Core)
target_compile_features(st_addon_api INTERFACE cxx_std_20)

add_library(st_favicon STATIC
    st_favicon/include/st/favicon/favicon_url.h
    st_favicon/include/st/favicon/favicon_cache.h
    st_favicon/include/st/favicon/favicon_service.h
    st_favicon/src/favicon_url.cpp
    st_favicon/src/favicon_cache.cpp
    st_favicon/src/favicon_service.cpp
)
target_include_directories(st_favicon PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/st_favicon/include")
target_link_libraries(st_favicon PUBLIC
    st_addon_api Qt6::Core Qt6::Gui Qt6::Network)
target_compile_features(st_favicon PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(st_favicon PRIVATE /W4 /WX)
endif()

if(MSVC)
    add_compile_options(
        $<$<COMPILE_LANGUAGE:CXX>:/utf-8>
        $<$<COMPILE_LANGUAGE:CXX>:/permissive->
        $<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus>)
endif()

add_library(st_protocol STATIC
    st_protocol/src/codec.cpp
    st_protocol/src/frame_reader.cpp
    st_protocol/src/text_splitter.cpp
    st_protocol/src/tile_document.cpp
)
target_include_directories(st_protocol PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/st_protocol/include")
target_compile_features(st_protocol PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(st_protocol PRIVATE /W4 /WX)
endif()

add_library(st_transport STATIC
    st_transport/src/rfcomm_transport.cpp
    st_transport/src/frame_writer.cpp
    st_transport/src/lan/lan_discovery_codec.cpp
    st_transport/src/lan/lan_discovery_limiter.cpp
    st_transport/src/lan/lan_pairing_code.cpp
    st_transport/src/lan/lan_device_book.cpp
    st_transport/src/lan/lan_auth_limiter.cpp
    st_transport/src/lan/lan_addresses.cpp
    st_transport/src/lan/tcp_transport.cpp
    st_transport/include/st/transport/rfcomm_transport.h
    st_transport/include/st/transport/frame_writer.h
    st_transport/include/st/transport/lan/lan_discovery_codec.h
    st_transport/include/st/transport/lan/lan_discovery_limiter.h
    st_transport/include/st/transport/lan/lan_pairing_code.h
    st_transport/include/st/transport/lan/lan_device_book.h
    st_transport/include/st/transport/lan/lan_auth_limiter.h
    st_transport/include/st/transport/lan/lan_addresses.h
    st_transport/include/st/transport/lan/tcp_transport.h
)
target_include_directories(st_transport PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/st_transport/include")
target_link_libraries(st_transport PUBLIC st_protocol Qt6::Core Qt6::Bluetooth Qt6::Network)
target_compile_features(st_transport PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(st_transport PRIVATE /W4 /WX)
endif()

add_library(st_domain STATIC
    st_domain/src/session.cpp
    st_domain/src/core_executor.cpp
    st_domain/src/inject_worker.cpp
    st_domain/src/hotkey_map.cpp
    st_domain/src/app_paths.cpp
    st_domain/src/agent_settings.cpp
    st_domain/src/taskbar/taskbar_model.cpp
    st_domain/src/attachments/attachment_transfer_service.cpp
    st_domain/src/messages/message_service.cpp
    st_domain/src/messages/chat_session_bridge.cpp
    st_domain/src/folders/folder_session.cpp
    st_domain/src/folders/folder_sync_models.cpp
    st_domain/src/folders/folder_sync_worker.cpp
    st_domain/src/folders/folder_sync_session.cpp
    st_domain/src/tiles/tile_layout.cpp
    st_domain/src/tiles/tile_session.cpp
    st_domain/src/screen_time/screen_time_tracker.cpp
    st_domain/src/screen_time/screen_time_limit_evaluator.cpp
    st_domain/src/screen_time/screen_time_break_evaluator.cpp
    st_domain/src/clipboard/clipboard_session.cpp
    st_domain/src/audio/audio_session.cpp
    st_domain/src/input/input_session.cpp
    st_domain/src/taskbar/taskbar_session.cpp
    st_domain/include/st/domain/screen_time/screen_time_model.h
    st_domain/include/st/domain/screen_time/screen_time_tracker.h
    st_domain/include/st/domain/screen_time/screen_time_limit_evaluator.h
    st_domain/include/st/domain/screen_time/screen_time_break_evaluator.h
    st_domain/include/st/domain/session.h
    st_domain/include/st/domain/frame_router.h
    st_domain/include/st/domain/clipboard/clipboard_session.h
    st_domain/include/st/domain/audio/audio_session.h
    st_domain/include/st/domain/input/input_session.h
    st_domain/include/st/domain/taskbar/taskbar_session.h
    st_domain/include/st/domain/ports/i_message_sender.h
    st_domain/include/st/domain/ports/i_clipboard_table_link.h
    st_domain/include/st/domain/core_executor.h
    st_domain/include/st/domain/inject_worker.h
    st_domain/include/st/domain/config/hotkey_map.h
    st_domain/include/st/domain/config/app_paths.h
    st_domain/include/st/domain/config/agent_settings.h
)
target_include_directories(st_domain PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/st_domain/include")
target_link_libraries(st_domain PUBLIC st_protocol Qt6::Core)
target_compile_features(st_domain PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(st_domain PRIVATE /W4 /WX)
endif()

add_library(st_platform STATIC
    st_platform/src/windows_input_injector.cpp
    st_platform/src/clipboard_image.cpp
    st_platform/src/windows_clipboard.cpp
    st_platform/include/st/platform/windows_clipboard.h
    st_platform/src/taskbar_probe.cpp
    st_platform/include/st/platform/taskbar_probe.h
    st_platform/src/audio_probe.cpp
    st_platform/include/st/platform/audio_probe.h
    st_platform/src/audio_endpoints.cpp
    st_platform/include/st/platform/audio_endpoints.h
    st_platform/src/audio_route.cpp
    st_platform/include/st/platform/audio_route.h
    st_platform/src/audio_decode.cpp
    st_platform/src/audio_capture.cpp
    st_platform/include/st/platform/audio_capture.h
    st_platform/src/audio_mic.cpp
    st_platform/include/st/platform/audio_mic.h
    st_platform/src/lan_crypto.cpp
    st_platform/include/st/platform/audio_decode.h
    st_platform/src/input_probe.cpp
    st_platform/include/st/platform/input_probe.h
    st_platform/src/windows_clipboard_port.cpp
    st_platform/include/st/platform/windows_clipboard_port.h
    st_platform/src/windows_taskbar_service.cpp
    st_platform/include/st/platform/windows_taskbar_service.h
    st_platform/src/folder_shell.cpp
    st_platform/src/folder_watcher.cpp
    st_platform/include/st/platform/folder_shell.h
    st_platform/include/st/platform/folder_watcher.h
    st_platform/src/tile_actions.cpp
    st_platform/include/st/platform/tile_actions.h
    st_platform/src/tile_icons.cpp
    st_platform/include/st/platform/tile_icons.h
    st_platform/src/tile_apps.cpp
    st_platform/include/st/platform/tile_apps.h
    st_platform/src/vigem_gamepad.cpp
    st_platform/include/st/platform/vigem_gamepad.h
    st_platform/src/desktop_monitor.cpp
    st_platform/include/st/platform/desktop_monitor.h
    st_platform/src/input_stats_monitor.cpp
    st_platform/include/st/platform/input_stats_monitor.h
)
target_include_directories(st_platform PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/st_platform/include")
target_link_libraries(st_platform PUBLIC st_domain Qt6::Gui shell32 dwmapi ole32 propsys user32 gdi32
    mfplat mf mfuuid bcrypt wtsapi32 version uuid)
target_compile_definitions(st_platform PRIVATE WIN32_LEAN_AND_MEAN)
target_compile_features(st_platform PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(st_platform PRIVATE /W4 /WX)
endif()

add_library(st_host STATIC
    st_host/src/link_runner.cpp
    st_host/src/frame_writer_sender.cpp
    st_host/src/app_controller.cpp
    st_host/src/connection_controller.cpp
    st_host/src/file_transfer_controller.cpp
    st_host/src/clipboard_controller.cpp
    st_host/src/clipboard_table_store.cpp
    st_host/src/clipboard_table_sync.cpp
    st_host/src/clipboard_thumbnail_cache.cpp
    st_host/src/screen_time_controller.cpp
    st_host/src/settings_controller.cpp
    st_host/src/shared_files_controller.cpp
    st_host/src/tile_controller.cpp
    st_host/src/lan_auth.cpp
    st_host/src/lan_server.cpp
    st_host/src/lan_discovery_responder.cpp
    st_host/src/lan_session_runner.cpp
    st_host/src/audio_stream_service.cpp
    st_host/src/mic_stream_service.cpp
    st_host/src/chat/sqlite_message_repository.cpp
    st_host/src/chat/thumbnail_service.cpp
    st_host/src/chat/chat_controller.cpp
    st_host/src/screen_time/sqlite_screen_time_repository.cpp
    st_host/src/screen_time/screen_time_service.cpp
    st_host/include/st/host/chat/chat_controller.h
    st_host/include/st/host/connection_controller.h
    st_host/include/st/host/file_transfer_controller.h
    st_host/include/st/host/clipboard_controller.h
    st_host/include/st/host/clipboard_table_store.h
    st_host/include/st/host/clipboard_table_sync.h
    st_host/include/st/host/clipboard_thumbnail_cache.h
    st_host/include/st/host/screen_time_controller.h
    st_host/include/st/host/settings_controller.h
    st_host/include/st/host/shared_files_controller.h
    st_host/include/st/host/tile_controller.h
    st_host/include/st/host/chat/sqlite_message_repository.h
    st_host/include/st/host/chat/thumbnail_service.h
    st_host/include/st/host/screen_time/sqlite_screen_time_repository.h
    st_host/include/st/host/screen_time/screen_time_service.h
    st_host/include/st/host/link_runner.h
    st_host/include/st/host/frame_writer_sender.h
    st_host/include/st/host/app_controller.h
    st_host/include/st/host/audio_stream_service.h
    st_host/include/st/host/mic_stream_service.h
    st_host/include/st/host/lan_auth.h
    st_host/include/st/host/lan_server.h
    st_host/include/st/host/lan_discovery_responder.h
    st_host/include/st/host/lan_session_runner.h
)
target_include_directories(st_host PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/st_host/include")
target_link_libraries(st_host PUBLIC st_domain st_transport st_platform Qt6::Core Qt6::Bluetooth
    Qt6::Sql Qt6::Gui)
target_compile_features(st_host PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(st_host PRIVATE /W4 /WX)
endif()

add_library(st_addon_host STATIC
    st_addon_host/addon_manager.cpp
    st_addon_host/include/st/addon_host/addon_manager.h
)
target_include_directories(st_addon_host PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/st_addon_host/include")
target_link_libraries(st_addon_host PUBLIC st_addon_api Qt6::Core Qt6::Widgets)
target_compile_features(st_addon_host PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(st_addon_host PRIVATE /W4 /WX)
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

add_library(st_addon_negone_core STATIC
    st_addon_negone/negone_layout.cpp
    st_addon_negone/negone_layout.h
    st_addon_negone/negone_settings.cpp
    st_addon_negone/negone_settings.h
    st_addon_negone/github_contrib.cpp
    st_addon_negone/github_contrib.h
    st_addon_negone/system_metrics.cpp
    st_addon_negone/system_metrics.h
    st_addon_negone/web_search.cpp
    st_addon_negone/web_search.h
    st_addon_negone/bookmark_model.cpp
    st_addon_negone/bookmark_model.h
    st_addon_negone/todo_store.cpp
    st_addon_negone/todo_store.h
    st_addon_negone/folder_items.cpp
    st_addon_negone/folder_items.h
    st_addon_negone/widget_descriptor.h
    st_addon_negone/widget_descriptor_store.cpp
    st_addon_negone/widget_descriptor_store.h
    st_addon_negone/widget_catalog.cpp
    st_addon_negone/widget_catalog.h
    st_addon_negone/widget_package_manifest.cpp
    st_addon_negone/widget_package_manifest.h
    st_addon_negone/widget_package_state.cpp
    st_addon_negone/widget_package_state.h
    st_addon_negone/widget_package_importer.cpp
    st_addon_negone/widget_package_importer.h
    st_addon_negone/declarative_js_runtime.cpp
    st_addon_negone/declarative_js_runtime.h
    st_addon_negone/declarative_file_bridge.cpp
    st_addon_negone/declarative_file_bridge.h
)
target_include_directories(st_addon_negone_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/st_addon_negone")
target_link_libraries(st_addon_negone_core PUBLIC Qt6::Core Qt6::Gui Qt6::Sql)
if(WIN32)
    target_link_libraries(st_addon_negone_core PUBLIC pdh dxgi iphlpapi)
endif()
target_link_libraries(st_addon_negone_core PRIVATE miniz quickjs)
target_compile_features(st_addon_negone_core PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(st_addon_negone_core PRIVATE /W4 /WX)
endif()

add_library(st_addon_negone MODULE
    st_addon_negone/negone_addon.cpp
    st_addon_negone/negone_addon.h
    st_addon_negone/panel_window.cpp
    st_addon_negone/panel_window.h
    st_addon_negone/hotkey.cpp
    st_addon_negone/hotkey.h
    st_addon_negone/settings_widget.cpp
    st_addon_negone/settings_widget.h
    st_addon_negone/widget_context.h
    st_addon_negone/widget_provider.h
    st_addon_negone/widget_registry.cpp
    st_addon_negone/widget_registry.h
    st_addon_negone/widget_builtin_providers.cpp
    st_addon_negone/widget_builtin_providers.h
    st_addon_negone/declarative_widget_provider.cpp
    st_addon_negone/declarative_widget_provider.h
    st_addon_negone/native_widget_provider.cpp
    st_addon_negone/native_widget_provider.h
    st_addon_negone/widget_package_manager.cpp
    st_addon_negone/widget_package_manager.h
    st_addon_negone/widget_package_dialog.cpp
    st_addon_negone/widget_package_dialog.h
    st_addon_negone/declarative_widget_view.cpp
    st_addon_negone/declarative_widget_view.h
    st_addon_negone/declarative_ui_renderer.cpp
    st_addon_negone/declarative_ui_renderer.h
    st_addon_negone/widget_config_dialog.cpp
    st_addon_negone/widget_config_dialog.h
    st_addon_negone/widgets_basic.cpp
    st_addon_negone/todo_content.cpp
    st_addon_negone/todo_content.h
    st_addon_negone/widgets_basic.h
    st_addon_negone/widgets_host.cpp
    st_addon_negone/widgets_host.h
    st_addon_negone/widgets_content.cpp
    st_addon_negone/widgets_content.h
    st_addon_negone/widgets_resources.cpp
    st_addon_negone/widgets_resources.h
    st_addon_negone/widgets_websearch.cpp
    st_addon_negone/widgets_websearch.h
    st_addon_negone/browser_catalog.cpp
    st_addon_negone/browser_catalog.h
    st_addon_negone/bookmark_sources.cpp
    st_addon_negone/bookmark_sources.h
    st_addon_negone/widgets_bookmarks.cpp
    st_addon_negone/widgets_bookmarks.h
    st_addon_negone/bookmark_icons.qrc
    st_addon_negone/media_worker.cpp
    st_addon_negone/media_worker.h
    st_addon_negone/widget_frame.cpp
    st_addon_negone/widget_frame.h
    st_addon_negone/grid_page.cpp
    st_addon_negone/grid_page.h
    st_addon_negone/widget_gallery.cpp
    st_addon_negone/widget_gallery.h
    st_addon_negone/negone.json
)
# C++/WinRT projection for SMTC ships with the Windows SDK (no NuGet dependency).
if(WIN32)
    set(ST_CPPWINRT_INCLUDE
        "$ENV{WindowsSdkDir}Include/$ENV{WindowsSDKVersion}cppwinrt")
    if(NOT EXISTS "${ST_CPPWINRT_INCLUDE}/winrt/base.h")
        file(GLOB ST_CPPWINRT_CANDIDATES
            "C:/Program Files (x86)/Windows Kits/10/Include/*/cppwinrt")
        if(ST_CPPWINRT_CANDIDATES)
            list(GET ST_CPPWINRT_CANDIDATES 0 ST_CPPWINRT_INCLUDE)
        else()
            message(FATAL_ERROR "Windows SDK C++/WinRT headers not found")
        endif()
    endif()
endif()
target_include_directories(st_addon_negone PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/st_addon_negone"
    ${ST_CPPWINRT_INCLUDE})
target_link_libraries(st_addon_negone PRIVATE
    st_addon_api st_widget_api st_addon_negone_core miniz Qt6::Widgets Qt6::Gui
    Qt6::Core Qt6::Network shell32 user32 advapi32 windowsapp)
target_compile_features(st_addon_negone PRIVATE cxx_std_20)
set_target_properties(st_addon_negone PROPERTIES
    OUTPUT_NAME negone
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/addons/com.simpletouch.negone"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/addons/com.simpletouch.negone")
if(MSVC)
    target_compile_options(st_addon_negone PRIVATE /W4)
endif()

add_library(st_native_widget_fixture MODULE
    st_tests/fixtures/native_widget_fixture/native_widget_fixture.cpp
    st_tests/fixtures/native_widget_fixture/provider.json
)
target_link_libraries(st_native_widget_fixture PRIVATE st_widget_api Qt6::Core Qt6::Widgets)
set_target_properties(st_native_widget_fixture PROPERTIES
    OUTPUT_NAME provider
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/widget-fixtures/native-demo"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/widget-fixtures/native-demo")

add_library(st_native_widget_bad_api MODULE
    st_tests/fixtures/native_widget_bad_api/native_widget_bad_api.cpp
    st_tests/fixtures/native_widget_bad_api/provider.json
)
target_link_libraries(st_native_widget_bad_api PRIVATE st_widget_api Qt6::Core Qt6::Widgets)
set_target_properties(st_native_widget_bad_api PROPERTIES
    OUTPUT_NAME provider
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/widget-fixtures/native-bad"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/widget-fixtures/native-bad")

add_library(st_addon_fixture MODULE
    st_tests/fixtures/addon_fixture/fixture_addon.cpp
    st_tests/fixtures/addon_fixture/fixture.json
)
target_include_directories(st_addon_fixture PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/st_tests/fixtures/addon_fixture")
target_link_libraries(st_addon_fixture PRIVATE st_addon_api Qt6::Core)
set_target_properties(st_addon_fixture PROPERTIES
    OUTPUT_NAME fixture
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/addons-test/com.simpletouch.fixture"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/addons-test/com.simpletouch.fixture")
if(MSVC)
    target_compile_options(st_addon_fixture PRIVATE /W4 /WX)
endif()

add_executable(st_agent st_cli/main.cpp)
target_link_libraries(st_agent PRIVATE st_host st_platform st_domain st_transport Qt6::Core Qt6::Bluetooth xinput)
add_custom_command(TARGET st_agent POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/vigem/ViGEmClient.dll"
        "$<TARGET_FILE_DIR:st_agent>/ViGEmClient.dll")
target_compile_definitions(st_agent PRIVATE ST_APP_VERSION="${PROJECT_VERSION}")
if(MSVC)
    target_compile_options(st_agent PRIVATE /W4 /WX)
endif()

add_executable(st_agent_ui
    st_ui/main.cpp
    st_ui/app_shell.cpp
    st_ui/app_shell.h
    st_ui/tray_host.cpp
    st_ui/tray_host.h
    st_ui/gate_window.cpp
    st_ui/gate_window.h
    st_ui/widget_components.cpp
    st_ui/widget_components.h
    st_ui/logs_page.cpp
    st_ui/logs_page.h
    st_ui/clipboard_page.cpp
    st_ui/clipboard_page.h
    st_ui/shared_page.cpp
    st_ui/shared_page.h
    st_ui/chat_page.cpp
    st_ui/chat_page.h
    st_ui/settings_page.cpp
    st_ui/settings_page.h
    st_ui/addon_host_services.cpp
    st_ui/addon_host_services.h
    st_ui/connection_page.cpp
    st_ui/connection_page.h
    st_ui/tile_editor_page.cpp
    st_ui/tile_editor_page.h
    st_ui/screen_time_page.cpp
    st_ui/screen_time_page.h
    st_ui/input_heatmap_widgets.cpp
    st_ui/input_heatmap_widgets.h
    st_ui/ui.qrc
    "${CMAKE_CURRENT_BINARY_DIR}/generated/agent.rc"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/app.manifest"
)
target_link_libraries(st_agent_ui PRIVATE st_addon_host st_favicon st_host st_platform st_domain st_transport Qt6::Widgets Qt6::Gui Qt6::Core Qt6::Network Qt6::Svg user32 psapi)
target_compile_features(st_agent_ui PRIVATE cxx_std_20)
target_compile_definitions(st_agent_ui PRIVATE ST_APP_VERSION="${PROJECT_VERSION}")
if(MSVC)
    target_compile_options(st_agent_ui PRIVATE /W4 /WX)
    # Release builds are GUI subsystem: no console window is ever created. Debug keeps
    # the console subsystem for logs. mainCRTStartup preserves the normal main() entry.
    target_link_options(st_agent_ui PRIVATE
        "$<$<NOT:$<CONFIG:Debug>>:/SUBSYSTEM:WINDOWS>"
        "$<$<NOT:$<CONFIG:Debug>>:/ENTRY:mainCRTStartup>"
        /STACK:8388608)
endif()

add_executable(st_tests
    st_tests/main.cpp
    st_tests/test_vectors.cpp
    st_tests/sync_codec_test.cpp
    st_tests/tile_codec_test.cpp
    st_tests/tile_layout_test.cpp
    st_tests/tile_session_test.cpp
    st_tests/screen_time_test.cpp
    st_tests/screen_time_controller_test.cpp
    st_tests/settings_controller_test.cpp
    st_tests/shared_files_controller_test.cpp
    st_tests/tile_controller_test.cpp
    st_tests/connection_controller_test.cpp
    st_tests/file_transfer_controller_test.cpp
    st_tests/frame_router_test.cpp
    st_tests/platform_clipboard_test.cpp
    st_tests/core_executor_test.cpp
    st_tests/frame_writer_test.cpp
    st_tests/inject_worker_test.cpp
    st_tests/session_test.cpp
    st_tests/hotkey_map_test.cpp
    st_tests/link_runner_test.cpp
    st_tests/agent_settings_test.cpp
    st_tests/addon_manager_test.cpp
    st_tests/favicon_api_test.cpp
    st_tests/favicon_url_test.cpp
    st_tests/favicon_cache_test.cpp
    st_tests/favicon_service_test.cpp
    st_tests/negone_layout_test.cpp
    st_tests/negone_settings_test.cpp
    st_tests/negone_todo_store_test.cpp
    st_tests/system_metrics_test.cpp
    st_tests/input_stats_monitor_test.cpp
    st_tests/web_search_test.cpp
    st_tests/widget_descriptor_store_test.cpp
    st_tests/folder_items_test.cpp
    st_tests/bookmark_model_test.cpp
    st_tests/widget_package_test.cpp
    st_tests/widget_package_state_test.cpp
    st_tests/widget_package_importer_test.cpp
    st_tests/native_widget_api_test.cpp
    st_tests/quickjs_direct_test.cpp
    st_tests/declarative_js_test.cpp
    st_tests/declarative_file_bridge_test.cpp
    st_tests/github_contrib_test.cpp
    st_tests/lan_crypto_test.cpp
    st_tests/lan_models_test.cpp
    st_tests/lan_auth_test.cpp
    st_tests/taskbar_model_test.cpp
    st_tests/file_transfer_test.cpp
    st_tests/message_service_test.cpp
    st_tests/sqlite_message_repository_test.cpp
    st_tests/sqlite_screen_time_repository_test.cpp
    st_tests/chat_session_bridge_test.cpp
    st_tests/clipboard_controller_test.cpp
    st_tests/clipboard_table_store_test.cpp
    st_tests/clipboard_thumbnail_test.cpp
    st_tests/chat_controller_test.cpp
    st_tests/thumbnail_service_test.cpp
    st_tests/folder_session_test.cpp
    st_tests/folder_sync_test.cpp
    st_tests/audio_endpoints_test.cpp
    st_tests/fuzz_test.cpp
    st_tests/soak_test.cpp
    st_tests/test_support.h
)
target_include_directories(st_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/quickjs"
    "${CMAKE_CURRENT_SOURCE_DIR}/st_tests"
)
target_link_libraries(st_tests PRIVATE st_addon_host st_favicon st_addon_negone_core
    st_protocol st_platform st_domain st_host st_widget_api Qt6::Core Qt6::Gui
    Qt6::Network psapi)
add_dependencies(st_tests st_addon_fixture st_native_widget_fixture
    st_native_widget_bad_api)
if(MSVC)
    target_link_options(st_tests PRIVATE /STACK:8388608)
endif()
target_compile_definitions(st_tests PRIVATE
    ST_VECTORS_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../docs/protocol/test-vectors.json"
    ST_LAN_AUTH_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../docs/protocol/lan-auth-vectors.json"
    ST_LAN_DISCOVERY_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../docs/protocol/lan-discovery-vectors.json"
    ST_WIDGET_FIXTURES_PATH="${CMAKE_CURRENT_SOURCE_DIR}/st_tests/fixtures/widget_packages"
    ST_NATIVE_FIXTURES_DIR="${CMAKE_BINARY_DIR}/bin/widget-fixtures"
)
if(MSVC)
    # doctest/Qt headers are third-party; keep warnings visible but do not fail the build.
    target_compile_options(st_tests PRIVATE /W4)
endif()

enable_testing()
add_test(NAME protocol_tests COMMAND st_tests)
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