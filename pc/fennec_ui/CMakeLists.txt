add_executable(fennec_agent_ui
    shell/main.cpp
    shell/app_shell.cpp
    shell/app_shell.h
    shell/tray_host.cpp
    shell/tray_host.h
    shell/gate_window.cpp
    shell/gate_window.h
    components/widget_components.cpp
    components/widget_components.h
    pages/logs/logs_page.cpp
    pages/logs/logs_page.h
    pages/clipboard/clipboard_page.cpp
    pages/clipboard/clipboard_page.h
    pages/shared/shared_page.cpp
    pages/shared/shared_page.h
    pages/chat/chat_page.cpp
    pages/chat/chat_page.h
    pages/settings/settings_page.cpp
    pages/settings/settings_page.h
    components/addon_host_services.cpp
    components/addon_host_services.h
    pages/connection/connection_page.cpp
    pages/connection/connection_page.h
    pages/tile_editor/tile_editor_page.cpp
    pages/tile_editor/tile_editor_page_state.cpp
    pages/tile_editor/tile_editor_page_actions.cpp
    pages/tile_editor/tile_editor_common.h
    pages/tile_editor/tile_editor_page.h
    pages/screen_time/screen_time_page.cpp
    pages/screen_time/screen_time_page_dialogs.cpp
    pages/screen_time/screen_time_common.h
    pages/screen_time/screen_time_page.h
    components/input_heatmap_widgets.cpp
    components/input_heatmap_widgets.h
    ui.qrc
    "${CMAKE_BINARY_DIR}/generated/agent.rc"
    "${CMAKE_BINARY_DIR}/generated/app.manifest"
)
set_target_properties(fennec_agent_ui PROPERTIES OUTPUT_NAME FennecTools)
target_include_directories(fennec_agent_ui PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(fennec_agent_ui PRIVATE
    fennec_addon_host fennec_favicon fennec_host fennec_platform fennec_domain
    fennec_transport Qt6::Widgets Qt6::Gui Qt6::Core Qt6::Network Qt6::Svg user32 psapi)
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