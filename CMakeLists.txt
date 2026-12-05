cmake_minimum_required(VERSION 3.16)
# Override on the command line with: cmake -DAPP_VERSION=1.2.3 ...
set(APP_VERSION "0.1" CACHE STRING "Application version (MAJOR.MINOR[.PATCH])")
project(qtscreenrecorder VERSION ${APP_VERSION} LANGUAGES CXX)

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

# ---------------------------------------------------------------------------
# Install rules + .deb packaging (cmake --build build --target package)
# ---------------------------------------------------------------------------
include(GNUInstallDirs)
set(APP_ID io.github.srutz.qtscreenrecorder)

install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/${APP_ID}.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/${APP_ID}.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES packaging/${APP_ID}.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
foreach(sz 48 64 128 256 512)
    install(FILES packaging/icons/${sz}x${sz}/${APP_ID}.png
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${sz}x${sz}/apps)
endforeach()

set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME ${PROJECT_NAME})
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_CONTACT "srutz <https://github.com/srutz/qtscreenrecorder>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Wayland screen recorder for Linux")
set(CPACK_PACKAGE_DESCRIPTION
    "QtScreenRecorder records the screen, a window or a region on Linux Wayland desktops, using the desktop screen-cast portal and PipeWire, with optional audio and a built-in editor. It works on Linux with a Wayland session only; X11, Windows and macOS are not supported.")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE")
set(CPACK_DEBIAN_FILE_NAME ${PROJECT_NAME}_amd64.deb) # fixed name so releases/latest/download/ links work
set(CPACK_DEBIAN_PACKAGE_SECTION video)
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/srutz/qtscreenrecorder")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON) # Qt/X11/EGL libs are derived from the binary
# Runtime tools and plugins the app starts as child processes (not linked, so not auto-detected).
set(CPACK_DEBIAN_PACKAGE_DEPENDS
    "qt6-wayland, xdg-desktop-portal, gstreamer1.0-tools, gstreamer1.0-pipewire, gstreamer1.0-pulseaudio, gstreamer1.0-plugins-base, gstreamer1.0-plugins-good, gstreamer1.0-plugins-bad, gstreamer1.0-plugins-ugly, gstreamer1.0-libav")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS
    "ffmpeg, xdg-desktop-portal-gnome | xdg-desktop-portal-kde | xdg-desktop-portal-wlr")
include(CPack)
