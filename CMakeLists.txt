cmake_minimum_required(VERSION 3.24)

project(RainShell VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

if(WIN32)
    add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX)
endif()

list(APPEND CMAKE_PREFIX_PATH "C:/opt/Qt/6.5.3/msvc2019_64")

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets)
find_package(CURL CONFIG REQUIRED)

add_executable(RainShell WIN32
    src/ConnectionStore.cpp
    src/ConnectionStore.h
    src/MainWindow.cpp
    src/MainWindow.h
    src/RemoteFileClient.cpp
    src/RemoteFileClient.h
    src/TerminalWidget.cpp
    src/TerminalWidget.h
    src/Theme.cpp
    src/Theme.h
    src/main.cpp
)

target_link_libraries(RainShell PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    CURL::libcurl
)

if(WIN32)
    target_link_libraries(RainShell PRIVATE Crypt32)
endif()

install(TARGETS RainShell RUNTIME DESTINATION bin)
