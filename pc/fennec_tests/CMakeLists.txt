add_library(fennec_native_widget_fixture MODULE
    fixtures/native_widget_fixture/native_widget_fixture.cpp
    fixtures/native_widget_fixture/provider.json
)
target_link_libraries(fennec_native_widget_fixture PRIVATE
    fennec_widget_api Qt6::Core Qt6::Widgets)
set_target_properties(fennec_native_widget_fixture PROPERTIES
    OUTPUT_NAME provider
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/widget-fixtures/native-demo"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/widget-fixtures/native-demo")

add_library(fennec_native_widget_bad_api MODULE
    fixtures/native_widget_bad_api/native_widget_bad_api.cpp
    fixtures/native_widget_bad_api/provider.json
)
target_link_libraries(fennec_native_widget_bad_api PRIVATE
    fennec_widget_api Qt6::Core Qt6::Widgets)
set_target_properties(fennec_native_widget_bad_api PROPERTIES
    OUTPUT_NAME provider
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/widget-fixtures/native-bad"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/widget-fixtures/native-bad")

add_library(fennec_addon_fixture MODULE
    fixtures/addon_fixture/fixture_addon.cpp
    fixtures/addon_fixture/fixture.json
)
target_include_directories(fennec_addon_fixture PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/addon_fixture")
target_link_libraries(fennec_addon_fixture PRIVATE
    fennec_addon_api Qt6::Core)
set_target_properties(fennec_addon_fixture PROPERTIES
    OUTPUT_NAME fixture
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/addons-test/com.fennectools.fixture"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/addons-test/com.fennectools.fixture")
if(MSVC)
    target_compile_options(fennec_addon_fixture PRIVATE /W4 /WX)
endif()

add_executable(fennec_tests
    main.cpp
    test_vectors.cpp
    sync_codec_test.cpp
    tile_codec_test.cpp
    tile_layout_test.cpp
    tile_session_test.cpp
    screen_time_test.cpp
    screen_time_controller_test.cpp
    settings_controller_test.cpp
    shared_files_controller_test.cpp
    tile_controller_test.cpp
    connection_controller_test.cpp
    file_transfer_controller_test.cpp
    frame_router_test.cpp
    platform_clipboard_test.cpp
    core_executor_test.cpp
    frame_writer_test.cpp
    inject_worker_test.cpp
    session_test.cpp
    hotkey_map_test.cpp
    link_runner_test.cpp
    agent_settings_test.cpp
    addon_manager_test.cpp
    favicon_api_test.cpp
    favicon_url_test.cpp
    favicon_cache_test.cpp
    favicon_service_test.cpp
    negone_layout_test.cpp
    negone_settings_test.cpp
    negone_todo_store_test.cpp
    system_metrics_test.cpp
    input_stats_monitor_test.cpp
    web_search_test.cpp
    widget_descriptor_store_test.cpp
    folder_items_test.cpp
    bookmark_model_test.cpp
    widget_package_test.cpp
    widget_package_state_test.cpp
    widget_package_importer_test.cpp
    native_widget_api_test.cpp
    quickjs_direct_test.cpp
    declarative_js_test.cpp
    declarative_file_bridge_test.cpp
    github_contrib_test.cpp
    lan_crypto_test.cpp
    lan_models_test.cpp
    lan_auth_test.cpp
    taskbar_model_test.cpp
    file_transfer_test.cpp
    message_service_test.cpp
    sqlite_message_repository_test.cpp
    sqlite_screen_time_repository_test.cpp
    chat_session_bridge_test.cpp
    clipboard_controller_test.cpp
    clipboard_table_store_test.cpp
    clipboard_thumbnail_test.cpp
    chat_controller_test.cpp
    thumbnail_service_test.cpp
    folder_session_test.cpp
    folder_sync_test.cpp
    audio_endpoints_test.cpp
    fuzz_test.cpp
    soak_test.cpp
    test_support.h
)
set_target_properties(fennec_tests PROPERTIES OUTPUT_NAME FennecToolsTests)
target_include_directories(fennec_tests PRIVATE
    "${CMAKE_SOURCE_DIR}/third_party"
    "${CMAKE_SOURCE_DIR}/third_party/quickjs"
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(fennec_tests PRIVATE
    fennec_addon_host fennec_favicon fennec_addon_negone_core
    fennec_protocol fennec_platform fennec_domain fennec_host fennec_widget_api
    Qt6::Core Qt6::Gui Qt6::Network psapi)
add_dependencies(fennec_tests fennec_addon_fixture fennec_native_widget_fixture
    fennec_native_widget_bad_api)
if(MSVC)
    target_link_options(fennec_tests PRIVATE /STACK:8388608)
endif()
target_compile_definitions(fennec_tests PRIVATE
    FENNEC_VECTORS_PATH="${CMAKE_SOURCE_DIR}/../docs/protocol/test-vectors.json"
    FENNEC_LAN_AUTH_PATH="${CMAKE_SOURCE_DIR}/../docs/protocol/lan-auth-vectors.json"
    FENNEC_LAN_DISCOVERY_PATH="${CMAKE_SOURCE_DIR}/../docs/protocol/lan-discovery-vectors.json"
    FENNEC_WIDGET_FIXTURES_PATH="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/widget_packages"
    FENNEC_NATIVE_FIXTURES_DIR="${CMAKE_BINARY_DIR}/bin/widget-fixtures"
)
if(MSVC)
    # doctest/Qt headers are third-party; keep warnings visible but do not fail the build.
    target_compile_options(fennec_tests PRIVATE /W4)
endif()

add_test(NAME protocol_tests COMMAND fennec_tests)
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