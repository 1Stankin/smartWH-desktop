cmake_minimum_required(VERSION 3.16)

project(smartWH-desktop VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOUIC_SEARCH_PATHS "${CMAKE_CURRENT_SOURCE_DIR}/ui")
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(SMARTWH_ALLOW_LAN_HTTP "Allow unencrypted sign-in to private IPv4 addresses for local testing" OFF)
if(SMARTWH_ALLOW_LAN_HTTP)
    add_compile_definitions(SMARTWH_ALLOW_LAN_HTTP)
endif()

if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
endif()

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets Network)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets Network)

set(PROJECT_SOURCES
    src/main.cpp
    resources.qrc
    ui/accountdialog.ui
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
    src/datasetfile.h
    src/datasetfile.cpp
    src/accountdialog.cpp
    src/accountdialog.h
    src/apiclient.h
    src/apiclient.cpp
    src/theme.h
    src/theme.cpp
    src/themetransition.h
    src/themetransition.cpp
    src/models.h
    src/models.cpp
    src/services.h
    src/services.cpp
    src/mainwindow.h
    src/mainwindow.cpp
    src/employeespage.h
    src/employeespage.cpp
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

if(WIN32)
    enable_language(RC)
    target_sources(smartWH-desktop PRIVATE packaging/windows/application.rc)
    target_include_directories(smartWH-desktop PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows)
    target_link_libraries(smartWH-desktop PRIVATE shell32)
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

option(SMARTWH_BUILD_TESTS "Build desktop workflow tests" OFF)
if(SMARTWH_BUILD_TESTS)
    enable_testing()
    target_sources(smartWH-desktop PRIVATE tests/packagedfontcheck.cpp)
    target_include_directories(smartWH-desktop PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests)
    target_compile_definitions(smartWH-desktop PRIVATE SMARTWH_FONT_CHECK)
    add_test(NAME packagedfontcheck COMMAND smartWH-desktop --check-fonts)
    if(WIN32 AND Qt6_VERSION VERSION_GREATER_EQUAL "6.8")
        # Inspect the engine that shaped each glyph run, only in the font probe.
        target_link_libraries(smartWH-desktop PRIVATE Qt6::GuiPrivate)
        target_compile_definitions(smartWH-desktop PRIVATE SMARTWH_CHECK_DIRECTWRITE)
        set_tests_properties(packagedfontcheck PROPERTIES ENVIRONMENT
            "QT_QPA_PLATFORM=windows:fontengine=gdi:nodirectwrite")
    else()
        set_tests_properties(packagedfontcheck PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
    set_tests_properties(packagedfontcheck PROPERTIES TIMEOUT 30)
    find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Test)
    set(TEST_SOURCES ${PROJECT_SOURCES})
    list(REMOVE_ITEM TEST_SOURCES src/main.cpp)
    add_executable(operatorworkflowtest tests/operatorworkflowtest.cpp ${TEST_SOURCES})
    target_include_directories(operatorworkflowtest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(operatorworkflowtest PRIVATE
        Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Network
        Qt${QT_VERSION_MAJOR}::Test
    )
    add_executable(healthmonitor_test tests/healthmonitor_test.cpp src/apiclient.cpp src/appconfig.cpp)
    target_include_directories(healthmonitor_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(healthmonitor_test PRIVATE Qt${QT_VERSION_MAJOR}::Test Qt${QT_VERSION_MAJOR}::Network)
    add_test(NAME healthmonitor_test COMMAND healthmonitor_test)
    add_test(NAME operatorworkflowtest COMMAND operatorworkflowtest)
    add_test(NAME motion_high_dpi COMMAND operatorworkflowtest
        connectionStatusLivesInHomeHeading
        sidebarAdaptsAndRemembersWidePreference
        sidebarReversesFromCurrentWidthAndFinishesWithReducedMotion
        slidingSidebarKeepsContentAndIconsAligned
        themeTransitionKeepsTheVisibleFrameOnReversal
        themeTransitionFinishesOnResizeOrReducedMotion
        replacingNotificationReversesFadeAndRestartsLifetime
        motionKeepsWarehouseContext)
    # Exercise exact logical widths independently of the runner's display resolution.
    set_tests_properties(motion_high_dpi PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1.5" TIMEOUT 90)
    if(WIN32)
        add_test(NAME motion_windows_display COMMAND operatorworkflowtest
            sidebarUsesAvailableDesktopWidth
            themeTransitionKeepsTheVisibleFrameOnReversal
            themeTransitionFinishesOnResizeOrReducedMotion
            replacingNotificationReversesFadeAndRestartsLifetime
            motionKeepsWarehouseContext)
        set_tests_properties(motion_windows_display PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=windows;QT_SCALE_FACTOR=1.5" TIMEOUT 90)
    endif()
    set_tests_properties(operatorworkflowtest PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 120
    )
endif()
