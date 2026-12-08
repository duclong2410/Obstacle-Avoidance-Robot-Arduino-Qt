cmake_minimum_required(VERSION 3.16)
project(ObstacleUltrasonicRobotFinal LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets SerialPort)

qt_add_executable(RobotTichHopQt WIN32
    src/manual_main.cpp
    src/manualwindow.cpp
    src/manualwindow.h
)

# Font Be Vietnam Pro đóng gói vào trong file .exe
qt_add_resources(RobotTichHopQt "fonts"
    PREFIX "/"
    FILES
        fonts/BeVietnamPro-Regular.ttf
        fonts/BeVietnamPro-Medium.ttf
        fonts/BeVietnamPro-SemiBold.ttf
        fonts/BeVietnamPro-Bold.ttf
)

target_link_libraries(RobotTichHopQt PRIVATE Qt6::Widgets Qt6::SerialPort)
