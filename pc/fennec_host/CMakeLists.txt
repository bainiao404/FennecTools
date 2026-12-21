add_library(fennec_host STATIC
    src/connection/session_runner_base.cpp
    include/fennec/host/connection/session_runner_base.h
    src/connection/link_runner.cpp
    src/connection/frame_writer_sender.cpp
    src/app/app_controller.cpp
    src/connection/connection_controller.cpp
    src/files/file_transfer_controller.cpp
    src/clipboard/clipboard_controller.cpp
    src/clipboard/clipboard_table_store.cpp
    src/clipboard/clipboard_table_sync.cpp
    src/clipboard/clipboard_thumbnail_cache.cpp
    src/screen_time/screen_time_controller.cpp
    src/settings/settings_controller.cpp
    src/files/shared_files_controller.cpp
    src/tiles/tile_controller.cpp
    src/connection/lan_auth.cpp
    src/connection/lan_server.cpp
    src/connection/lan_discovery_responder.cpp
    src/connection/lan_session_runner.cpp
    src/audio/audio_stream_service.cpp
    src/audio/mic_stream_service.cpp
    src/chat/sqlite_message_repository.cpp
    src/chat/thumbnail_service.cpp
    src/chat/chat_controller.cpp
    src/screen_time/sqlite_screen_time_repository.cpp
    src/screen_time/screen_time_service.cpp
    include/fennec/host/chat/chat_controller.h
    include/fennec/host/connection/connection_controller.h
    include/fennec/host/files/file_transfer_controller.h
    include/fennec/host/clipboard/clipboard_controller.h
    include/fennec/host/clipboard/clipboard_table_store.h
    include/fennec/host/clipboard/clipboard_table_sync.h
    include/fennec/host/clipboard/clipboard_thumbnail_cache.h
    include/fennec/host/screen_time/screen_time_controller.h
    include/fennec/host/settings/settings_controller.h
    include/fennec/host/files/shared_files_controller.h
    include/fennec/host/tiles/tile_controller.h
    include/fennec/host/chat/sqlite_message_repository.h
    include/fennec/host/chat/thumbnail_service.h
    include/fennec/host/screen_time/sqlite_screen_time_repository.h
    include/fennec/host/screen_time/screen_time_service.h
    include/fennec/host/connection/link_runner.h
    include/fennec/host/connection/frame_writer_sender.h
    include/fennec/host/app/app_controller.h
    include/fennec/host/audio/audio_stream_service.h
    include/fennec/host/audio/mic_stream_service.h
    include/fennec/host/connection/lan_auth.h
    include/fennec/host/connection/lan_server.h
    include/fennec/host/connection/lan_discovery_responder.h
    include/fennec/host/connection/lan_session_runner.h
)
target_include_directories(fennec_host PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(fennec_host PUBLIC
    fennec_domain fennec_transport fennec_platform Qt6::Core Qt6::Bluetooth
    Qt6::Sql Qt6::Gui)
target_compile_features(fennec_host PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(fennec_host PRIVATE /W4 /WX)
endif()