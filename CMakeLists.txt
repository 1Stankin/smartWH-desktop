cmake_minimum_required(VERSION 3.16)

project(smartWH-desktop VERSION 0.1 LANGUAGES CXX)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOUIC_SEARCH_PATHS "${CMAKE_CURRENT_SOURCE_DIR}/ui")
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets Network)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets Network)

set(PROJECT_SOURCES
    src/main.cpp
    resources.qrc
    ui/mainwindow.ui
    ui/homepage.ui
    ui/productspage.ui
    ui/mappage.ui
    ui/taskspage.ui
    ui/journalpage.ui
    ui/taskdialog.ui
    ui/confirmdialog.ui
    ui/settingsdialog.ui
    src/types.h
    src/domain.h
    src/domain.cpp
    src/jsoncodec.h
    src/jsoncodec.cpp
    src/appconfig.h
    src/appconfig.cpp
    src/apiclient.h
    src/apiclient.cpp
    src/theme.h
    src/theme.cpp
    src/models.h
    src/models.cpp
    src/services.h
    src/services.cpp
    src/mainwindow.h
    src/mainwindow.cpp
    src/homepage.h
    src/homepage.cpp
    src/productspage.h
    src/productspage.cpp
    src/mappage.h
    src/mappage.cpp
    src/warehouselayout.h
    src/warehouselayout.cpp
    src/taskspage.h
    src/taskspage.cpp
    src/journalpage.h
    src/journalpage.cpp
    src/dialogs.h
    src/dialogs.cpp
    src/maincontroller.h
    src/maincontroller.cpp
)

if(QT_VERSION_MAJOR GREATER_EQUAL 6)
    qt_add_executable(smartWH-desktop
        MANUAL_FINALIZATION
        ${PROJECT_SOURCES}
    )
else()
    add_executable(smartWH-desktop ${PROJECT_SOURCES})
endif()

target_include_directories(smartWH-desktop PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(smartWH-desktop PRIVATE
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Network
)

set_target_properties(smartWH-desktop PROPERTIES
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

include(GNUInstallDirs)
install(TARGETS smartWH-desktop
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(QT_VERSION_MAJOR EQUAL 6)
    qt_finalize_executable(smartWH-desktop)
endif()
