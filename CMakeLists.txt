cmake_minimum_required(VERSION 3.16)
project(qtscreenrecorder VERSION 0.1 LANGUAGES CXX)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)


find_package(QT NAMES Qt6 REQUIRED COMPONENTS Widgets DBus)
find_package(Qt6 REQUIRED COMPONENTS Widgets DBus)

# Recursively find all .h and .hpp files in src/ and subdirectories  
file(GLOB_RECURSE PROJECT_SOURCES
    "src/*.h"
    "src/*.cpp"
    "src/*.qrc"
    "src/*.ui"
)

qt_add_executable(${PROJECT_NAME}
    MANUAL_FINALIZATION
    ${PROJECT_SOURCES}
)

target_compile_definitions(${PROJECT_NAME} PRIVATE PROJECT_VERSION_STRING="${PROJECT_VERSION}")
target_link_libraries(${PROJECT_NAME} PRIVATE Qt6::Widgets Qt6::DBus)

qt_finalize_executable(${PROJECT_NAME})
