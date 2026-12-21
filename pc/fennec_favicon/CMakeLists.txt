add_library(fennec_favicon STATIC
    include/fennec/favicon/favicon_url.h
    include/fennec/favicon/favicon_cache.h
    include/fennec/favicon/favicon_service.h
    src/favicon_url.cpp
    src/favicon_cache.cpp
    src/favicon_service.cpp
)
target_include_directories(fennec_favicon PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(fennec_favicon PUBLIC
    fennec_addon_api Qt6::Core Qt6::Gui Qt6::Network)
target_compile_features(fennec_favicon PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(fennec_favicon PRIVATE /W4 /WX)
endif()