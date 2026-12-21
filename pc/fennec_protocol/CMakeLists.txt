add_library(fennec_protocol STATIC
    src/codec.cpp
    src/codec_detail.cpp
    src/codec_system.cpp
    src/codec_input.cpp
    src/codec_chat.cpp
    src/codec_audio.cpp
    src/codec_clipboard.cpp
    src/codec_folders.cpp
    src/codec_sync.cpp
    src/codec_taskbar_tile.cpp
    src/frame_reader.cpp
    src/text_splitter.cpp
    src/tile_document.cpp
)
target_include_directories(fennec_protocol PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(fennec_protocol PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(fennec_protocol PRIVATE /W4 /WX)
endif()