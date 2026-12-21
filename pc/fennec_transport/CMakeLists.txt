add_library(fennec_transport STATIC
    src/rfcomm_transport.cpp
    src/frame_writer.cpp
    src/lan/lan_discovery_codec.cpp
    src/lan/lan_discovery_limiter.cpp
    src/lan/lan_pairing_code.cpp
    src/lan/lan_device_book.cpp
    src/lan/lan_auth_limiter.cpp
    src/lan/lan_addresses.cpp
    src/lan/tcp_transport.cpp
    include/fennec/transport/rfcomm_transport.h
    include/fennec/transport/frame_writer.h
    include/fennec/transport/lan/lan_discovery_codec.h
    include/fennec/transport/lan/lan_discovery_limiter.h
    include/fennec/transport/lan/lan_pairing_code.h
    include/fennec/transport/lan/lan_device_book.h
    include/fennec/transport/lan/lan_auth_limiter.h
    include/fennec/transport/lan/lan_addresses.h
    include/fennec/transport/lan/tcp_transport.h
)
target_include_directories(fennec_transport PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(fennec_transport PUBLIC
    fennec_protocol Qt6::Core Qt6::Bluetooth Qt6::Network)
target_compile_features(fennec_transport PUBLIC cxx_std_20)
if(MSVC)
    target_compile_options(fennec_transport PRIVATE /W4 /WX)
endif()