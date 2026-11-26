cmake_minimum_required(VERSION 3.21)
project(qt_ui_poc LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets)
qt_standard_project_setup()

add_executable(qt_ui_poc main.cpp)
target_link_libraries(qt_ui_poc PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
