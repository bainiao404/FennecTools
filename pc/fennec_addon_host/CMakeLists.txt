add_library(fennec_addon_host STATIC
    src/addon_manager.cpp
    include/fennec/addon_host/addon_manager.h
)
target_include_directories(fennec_addon_host PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(fennec_addon_host PUBLIC
    fennec_addon_api Qt6::Core Qt6::Widgets)
target_compile_features(fennec_addon_host PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(fennec_addon_host PRIVATE /W4 /WX)
endif()