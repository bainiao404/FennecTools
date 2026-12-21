add_executable(fennec_agent main.cpp)
set_target_properties(fennec_agent PROPERTIES OUTPUT_NAME FennecToolsCli)
target_link_libraries(fennec_agent PRIVATE
    fennec_host fennec_platform fennec_domain fennec_transport Qt6::Core Qt6::Bluetooth xinput)
add_custom_command(TARGET fennec_agent POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/vigem/ViGEmClient.dll"
        "$<TARGET_FILE_DIR:fennec_agent>/ViGEmClient.dll")
target_compile_definitions(fennec_agent PRIVATE FENNEC_APP_VERSION="${PROJECT_VERSION}")
if(MSVC)
    target_compile_options(fennec_agent PRIVATE /W4 /WX)
endif()