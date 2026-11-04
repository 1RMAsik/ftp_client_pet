cmake_minimum_required(VERSION 3.16)
project(FtpClientCoursework VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets Network)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets Network)

add_executable(ftp_client
    main.cpp
    mainwindow.h
    mainwindow.cpp
    ftpclient.h
    ftpclient.cpp
    ftpworker.h
    ftpworker.cpp
)

target_link_libraries(ftp_client PRIVATE
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Network
)

target_include_directories(ftp_client PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# Unit tests are built only when the Qt Test component is installed.
include(CTest)
if(BUILD_TESTING)
    find_package(Qt${QT_VERSION_MAJOR} COMPONENTS Test QUIET)
    if(TARGET Qt${QT_VERSION_MAJOR}::Test)
        add_executable(ftp_client_tests
            tests/tst_ftpclient.cpp
            ftpclient.h
            ftpclient.cpp
        )
        target_link_libraries(ftp_client_tests PRIVATE
            Qt${QT_VERSION_MAJOR}::Test
            Qt${QT_VERSION_MAJOR}::Network
        )
        add_test(NAME ftp_client_tests COMMAND ftp_client_tests)
    endif()
endif()
