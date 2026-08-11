cmake_minimum_required(VERSION 3.16)
project(OpenClassCamera VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(OpenCV REQUIRED)

add_executable(OpenClassCamera WIN32
    src/main.cpp
    src/MainWindow.cpp
    src/Icons.cpp
    src/CameraManager.cpp
    src/CameraView.cpp
    src/AnnotationScene.cpp
)

target_include_directories(OpenClassCamera PRIVATE src)

target_link_libraries(OpenClassCamera PRIVATE
    Qt6::Widgets
    ${OpenCV_LIBS}
)
