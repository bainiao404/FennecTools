cmake_minimum_required(VERSION 3.21)
project(qt_rfcomm_poc LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Bluetooth)
qt_standard_project_setup()

add_executable(qt_rfcomm_poc main.cpp)
target_link_libraries(qt_rfcomm_poc PRIVATE Qt6::Core Qt6::Bluetooth)
