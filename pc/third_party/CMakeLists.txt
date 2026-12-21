set(MINIZ_SOURCES
    miniz/miniz.c
    miniz/miniz_tdef.c
    miniz/miniz_tinfl.c
    miniz/miniz_zip.c
)
set_source_files_properties(${MINIZ_SOURCES} PROPERTIES LANGUAGE CXX)

add_library(quickjs STATIC
    quickjs/quickjs.c
    quickjs/dtoa.c
    quickjs/libregexp.c
    quickjs/libunicode.c
)
target_include_directories(quickjs PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/quickjs")
set_target_properties(quickjs PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
target_compile_definitions(quickjs PRIVATE
    _GNU_SOURCE WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0601)
if(MSVC)
    target_compile_options(quickjs PRIVATE /W0 /experimental:c11atomics)
endif()

add_library(miniz STATIC ${MINIZ_SOURCES})
target_include_directories(miniz PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/miniz")
if(MSVC)
    target_compile_options(miniz PRIVATE /W3)
endif()