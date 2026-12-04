cmake_minimum_required(VERSION 3.25)

project(SimpleTouchAgent VERSION 0.44.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets Network Bluetooth Svg Sql)
qt_standard_project_setup()
set(CMAKE_AUTORCC ON)

if(MSVC)
    add_compile_options(/utf-8 /permissive- /Zc:__cplusplus)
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
    st_ui/connection_page.cpp
    st_ui/connection_page.h
    st_ui/tile_editor_page.cpp
    st_ui/tile_editor_page.h
    st_ui/screen_time_page.cpp
    st_ui/screen_time_page.h
    st_ui/input_heatmap_widgets.cpp
    st_ui/input_heatmap_widgets.h
    st_ui/ui.qrc
    st_ui/agent.rc
    st_ui/SimpleTouchAgent.manifest
)
target_link_libraries(st_agent_ui PRIVATE st_host st_platform st_domain st_transport Qt6::Widgets Qt6::Gui Qt6::Core Qt6::Network Qt6::Svg user32 psapi)
target_compile_features(st_agent_ui PRIVATE cxx_std_20)
target_compile_definitions(st_agent_ui PRIVATE ST_APP_VERSION="${PROJECT_VERSION}")
if(MSVC)
    target_compile_options(st_agent_ui PRIVATE /W4 /WX)
    # Release builds are GUI subsystem: no console window is ever created. Debug keeps
    # the console subsystem for logs. mainCRTStartup preserves the normal main() entry.
    target_link_options(st_agent_ui PRIVATE
        "$<$<NOT:$<CONFIG:Debug>>:/SUBSYSTEM:WINDOWS>"
        "$<$<NOT:$<CONFIG:Debug>>:/ENTRY:mainCRTStartup>")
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
    "${CMAKE_CURRENT_SOURCE_DIR}/st_tests"
)
target_link_libraries(st_tests PRIVATE st_protocol st_platform st_domain st_host Qt6::Core Qt6::Gui psapi)
target_compile_definitions(st_tests PRIVATE
    ST_VECTORS_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../docs/protocol/test-vectors.json"
    ST_LAN_AUTH_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../docs/protocol/lan-auth-vectors.json"
    ST_LAN_DISCOVERY_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../docs/protocol/lan-discovery-vectors.json"
)
if(MSVC)
    # doctest/Qt headers are third-party; keep warnings visible but do not fail the build.
    target_compile_options(st_tests PRIVATE /W4)
endif()

enable_testing()
add_test(NAME protocol_tests COMMAND st_tests)
set_tests_properties(protocol_tests PROPERTIES LABELS "unit;protocol")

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