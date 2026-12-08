cmake_minimum_required(VERSION 3.16)
project(ObstacleAvoidanceRobot VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets SerialPort)

qt_add_executable(ObstacleAvoidanceRobotQt WIN32
    src/main.cpp
    src/robotcontrolwindow.cpp
    src/robotcontrolwindow.h
)

# Bundle Be Vietnam Pro fonts for consistent cross-machine typography
qt_add_resources(ObstacleAvoidanceRobotQt "fonts"
    PREFIX "/"
    FILES
        fonts/BeVietnamPro-Regular.ttf
        fonts/BeVietnamPro-Medium.ttf
        fonts/BeVietnamPro-SemiBold.ttf
        fonts/BeVietnamPro-Bold.ttf
)

target_link_libraries(ObstacleAvoidanceRobotQt PRIVATE Qt6::Widgets Qt6::SerialPort)

option(BUILD_TESTING "Build automated Qt regression tests" OFF)
if(BUILD_TESTING)
    enable_testing()
    add_subdirectory(tests)
endif()
