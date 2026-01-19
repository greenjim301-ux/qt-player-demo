cmake_minimum_required(VERSION 3.16)

project(qt-player-demo VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Quick Multimedia FFmpegMediaPluginImplPrivate MultimediaPrivate)

pkg_search_module(AVCODEC REQUIRED IMPORTED_TARGET libavcodec)
pkg_search_module(AVFORMAT REQUIRED IMPORTED_TARGET libavformat)
pkg_search_module(AVUTIL REQUIRED IMPORTED_TARGET libavutil)

qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(qt-player
    main.cpp
    blockque.cpp
    decodethread.cpp
    audiothread.cpp
)

qt_add_qml_module(qt-player
    URI qt-player-uri
    VERSION 1.0
    SOURCES
    decode.cpp
    QML_FILES
    Main.qml
    PlaybackSeekControl.qml
)

# Qt for iOS sets MACOSX_BUNDLE_GUI_IDENTIFIER automatically since Qt 6.1.
# If you are developing for iOS or macOS you should consider setting an
# explicit, fixed bundle identifier manually though.
set_target_properties(qt-player PROPERTIES
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

target_link_libraries(qt-player
    PRIVATE Qt6::Quick Qt6::Multimedia Qt6::FFmpegMediaPluginImplPrivate Qt6::MultimediaPrivate
    PkgConfig::AVCODEC PkgConfig::AVFORMAT PkgConfig::AVUTIL
)

include(GNUInstallDirs)
install(TARGETS qt-player
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
