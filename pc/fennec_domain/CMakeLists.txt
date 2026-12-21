add_library(fennec_domain STATIC
    src/session.cpp
    src/session/handlers_system.cpp
    src/session/handlers_input.cpp
    src/session/handlers_chat.cpp
    src/session/handlers_folder.cpp
    src/session/handlers_audio.cpp
    src/session/handlers_clipboard.cpp
    src/session/handlers_taskbar_tile.cpp
    src/core_executor.cpp
    src/inject_worker.cpp
    src/hotkey_map.cpp
    src/app_paths.cpp
    src/agent_settings.cpp
    src/taskbar/taskbar_model.cpp
    src/attachments/attachment_transfer_service.cpp
    src/messages/message_service.cpp
    src/messages/chat_session_bridge.cpp
    src/folders/folder_session.cpp
    src/folders/folder_sync_models.cpp
    src/folders/folder_sync_worker.cpp
    src/folders/folder_sync_session.cpp
    src/tiles/tile_layout.cpp
    src/tiles/tile_session.cpp
    src/screen_time/screen_time_tracker.cpp
    src/screen_time/screen_time_limit_evaluator.cpp
    src/screen_time/screen_time_break_evaluator.cpp
    src/audio/audio_session.cpp
    src/input/input_session.cpp
    src/taskbar/taskbar_session.cpp
    include/fennec/domain/screen_time/screen_time_model.h
    include/fennec/domain/screen_time/screen_time_tracker.h
    include/fennec/domain/screen_time/screen_time_limit_evaluator.h
    include/fennec/domain/screen_time/screen_time_break_evaluator.h
    include/fennec/domain/session.h
    include/fennec/domain/frame_router.h
    include/fennec/domain/audio/audio_session.h
    include/fennec/domain/input/input_session.h
    include/fennec/domain/taskbar/taskbar_session.h
    include/fennec/domain/ports/i_message_sender.h
    include/fennec/domain/ports/i_clipboard_table_link.h
    include/fennec/domain/core_executor.h
    include/fennec/domain/inject_worker.h
    include/fennec/domain/config/hotkey_map.h
    include/fennec/domain/config/app_paths.h
    include/fennec/domain/config/agent_settings.h
)
target_include_directories(fennec_domain PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(fennec_domain PUBLIC fennec_protocol Qt6::Core)
target_compile_features(fennec_domain PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(fennec_domain PRIVATE /W4 /WX)
endif()