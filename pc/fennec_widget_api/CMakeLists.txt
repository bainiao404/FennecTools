add_library(fennec_widget_api INTERFACE)
target_include_directories(fennec_widget_api INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(fennec_widget_api INTERFACE Qt6::Core)
target_compile_features(fennec_widget_api INTERFACE cxx_std_20)