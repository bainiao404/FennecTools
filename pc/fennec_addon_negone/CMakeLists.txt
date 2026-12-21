add_library(fennec_addon_negone_core STATIC
    negone_layout.cpp
    negone_layout.h
    negone_settings.cpp
    negone_settings.h
    github_contrib.cpp
    github_contrib.h
    system_metrics.cpp
    system_metrics.h
    web_search.cpp
    web_search.h
    bookmark_model.cpp
    bookmark_model.h
    todo_store.cpp
    todo_store.h
    folder_items.cpp
    folder_items.h
    widget_descriptor.h
    widget_descriptor_store.cpp
    widget_descriptor_store.h
    widget_catalog.cpp
    widget_catalog.h
    widget_package_manifest.cpp
    widget_package_manifest.h
    widget_package_state.cpp
    widget_package_state.h
    widget_package_importer.cpp
    widget_package_importer.h
    declarative_js_runtime.cpp
    declarative_js_runtime.h
    declarative_file_bridge.cpp
    declarative_file_bridge.h
)
target_include_directories(fennec_addon_negone_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(fennec_addon_negone_core PUBLIC
    Qt6::Core Qt6::Gui Qt6::Sql)
if(WIN32)
    target_link_libraries(fennec_addon_negone_core PUBLIC pdh dxgi iphlpapi)
endif()
target_link_libraries(fennec_addon_negone_core PRIVATE miniz quickjs)
target_compile_features(fennec_addon_negone_core PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(fennec_addon_negone_core PRIVATE /W4 /WX)
endif()

add_library(fennec_addon_negone MODULE
    negone_addon.cpp
    negone_addon.h
    panel_window.cpp
    panel_window.h
    hotkey.cpp
    hotkey.h
    settings_widget.cpp
    settings_widget.h
    widget_context.h
    widget_provider.h
    widget_registry.cpp
    widget_registry.h
    widget_builtin_providers.cpp
    widget_builtin_providers.h
    declarative_widget_provider.cpp
    declarative_widget_provider.h
    native_widget_provider.cpp
    native_widget_provider.h
    widget_package_manager.cpp
    widget_package_manager.h
    widget_package_dialog.cpp
    widget_package_dialog.h
    declarative_widget_view.cpp
    declarative_widget_view.h
    declarative_ui_renderer.cpp
    declarative_ui_renderer.h
    widget_config_dialog.cpp
    widget_config_dialog.h
    widgets_basic.cpp
    todo_content.cpp
    todo_content.h
    widgets_basic.h
    widgets_host.cpp
    widgets_host.h
    widgets_content.cpp
    widgets_content.h
    widgets_resources.cpp
    widgets_resources.h
    widgets_websearch.cpp
    widgets_websearch.h
    browser_catalog.cpp
    browser_catalog.h
    bookmark_sources.cpp
    bookmark_sources.h
    widgets_bookmarks.cpp
    widgets_bookmarks.h
    bookmark_icons.qrc
    media_worker.cpp
    media_worker.h
    widget_frame.cpp
    widget_frame.h
    grid_page.cpp
    grid_page.h
    widget_gallery.cpp
    widget_gallery.h
    negone.json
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
    "${CMAKE_CURRENT_SOURCE_DIR}"
    ${FENNEC_CPPWINRT_INCLUDE})
target_link_libraries(fennec_addon_negone PRIVATE
    fennec_addon_api fennec_widget_api fennec_addon_negone_core miniz
    Qt6::Widgets Qt6::Gui Qt6::Core Qt6::Network shell32 user32 advapi32 windowsapp)
target_compile_features(fennec_addon_negone PRIVATE cxx_std_20)
set_target_properties(fennec_addon_negone PROPERTIES
    OUTPUT_NAME negone
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/addons/com.fennectools.negone"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/addons/com.fennectools.negone")
if(MSVC)
    target_compile_options(fennec_addon_negone PRIVATE /W4)
endif()