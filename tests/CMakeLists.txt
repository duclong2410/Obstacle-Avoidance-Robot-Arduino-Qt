find_package(Qt6 REQUIRED COMPONENTS Test)

add_executable(test_regression
    test_regression.cpp
    ${CMAKE_SOURCE_DIR}/src/robotcontrolwindow.cpp
    ${CMAKE_SOURCE_DIR}/src/robotcontrolwindow.h
)

target_include_directories(test_regression PRIVATE ${CMAKE_SOURCE_DIR}/src)

qt_add_resources(test_regression "fonts"
    PREFIX "/"
    BASE "${CMAKE_SOURCE_DIR}"
    FILES
        ${CMAKE_SOURCE_DIR}/fonts/BeVietnamPro-Regular.ttf
        ${CMAKE_SOURCE_DIR}/fonts/BeVietnamPro-Medium.ttf
        ${CMAKE_SOURCE_DIR}/fonts/BeVietnamPro-SemiBold.ttf
        ${CMAKE_SOURCE_DIR}/fonts/BeVietnamPro-Bold.ttf
)

target_link_libraries(test_regression PRIVATE Qt6::Widgets Qt6::SerialPort Qt6::Test)

add_test(NAME RobotControlRegressionTests COMMAND test_regression)
