add_library(fennec_platform STATIC
    src/windows_input_injector.cpp
    src/clipboard_image.cpp
    src/windows_clipboard.cpp
    include/fennec/platform/windows_clipboard.h
    src/taskbar_probe.cpp
    include/fennec/platform/taskbar_probe.h
    src/audio_probe.cpp
    include/fennec/platform/audio_probe.h
    src/audio_endpoints.cpp
    include/fennec/platform/audio_endpoints.h
    src/audio_route.cpp
    include/fennec/platform/audio_route.h
    src/audio_decode.cpp
    src/audio_encoder.cpp
    src/audio_encoder.h
    src/audio_capture.cpp
    include/fennec/platform/audio_capture.h
    src/audio_mic.cpp
    include/fennec/platform/audio_mic.h
    src/lan_crypto.cpp
    include/fennec/platform/audio_decode.h
    src/input_probe.cpp
    include/fennec/platform/input_probe.h
    src/windows_clipboard_port.cpp
    include/fennec/platform/windows_clipboard_port.h
    src/windows_taskbar_service.cpp
    include/fennec/platform/windows_taskbar_service.h
    src/folder_shell.cpp
    src/folder_watcher.cpp
    include/fennec/platform/folder_shell.h
    include/fennec/platform/folder_watcher.h
    src/tile_actions.cpp
    include/fennec/platform/tile_actions.h
    src/tile_icons.cpp
    include/fennec/platform/tile_icons.h
    src/tile_apps.cpp
    include/fennec/platform/tile_apps.h
    src/vigem_gamepad.cpp
    include/fennec/platform/vigem_gamepad.h
    src/desktop_monitor.cpp
    include/fennec/platform/desktop_monitor.h
    src/input_stats_monitor.cpp
    include/fennec/platform/input_stats_monitor.h
)
target_include_directories(fennec_platform PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(fennec_platform PUBLIC
    fennec_domain Qt6::Gui shell32 dwmapi ole32 propsys user32 gdi32
    mfplat mf mfuuid bcrypt wtsapi32 version uuid)
target_compile_definitions(fennec_platform PRIVATE WIN32_LEAN_AND_MEAN)
target_compile_features(fennec_platform PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(fennec_platform PRIVATE /W4 /WX)
endif()