cmake_minimum_required(VERSION 3.21...3.30)
project(WinDrop LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_BUILD_TYPE Release)

if(MSVC)
    add_compile_options(/Zc:__cplusplus /utf-8)
endif()

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOUIC_SEARCH_PATHS 
    ${CMAKE_CURRENT_SOURCE_DIR}/source
    ${CMAKE_CURRENT_SOURCE_DIR}/source/ui
)

set(APP_RESOURCES
    resources.qrc
)

# Автоматический рекурсивный поиск всех исходников во всех подпапках source/
file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS
    source/*.h
    source/*.hpp
    source/*.cpp
)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Gui Svg Network)
qt_standard_project_setup()

qt_add_executable(WinDrop ${APP_SOURCES} ${APP_RESOURCES})

target_include_directories(WinDrop PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/source
    ${CMAKE_CURRENT_SOURCE_DIR}/source/ui
    ${CMAKE_CURRENT_SOURCE_DIR}/source/models
    ${CMAKE_CURRENT_SOURCE_DIR}/source/widgets
    ${CMAKE_CURRENT_SOURCE_DIR}/source/style
    ${CMAKE_CURRENT_SOURCE_DIR}/source/network
    ${CMAKE_CURRENT_SOURCE_DIR}/source/network/protocol
    ${CMAKE_CURRENT_SOURCE_DIR}/source/network/server
    ${CMAKE_CURRENT_SOURCE_DIR}/source/network/client
    ${CMAKE_CURRENT_SOURCE_DIR}/source/network/audit
)

target_link_libraries(WinDrop PRIVATE
    Qt6::Core
    Qt6::Widgets
    Qt6::Gui
    Qt6::Svg
    Qt6::Network
    ws2_32
)

set_target_properties(WinDrop PROPERTIES
    WIN32_EXECUTABLE TRUE
)
