cmake_minimum_required(VERSION 3.21...3.30)
project(WinDrop LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

if(MSVC)
    add_compile_options(/Zc:__cplusplus /utf-8)
endif()

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(APP_RESOURCES
    resources.qrc
)

file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS
    source/*.h
    source/*.hpp
    source/*.cpp
)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Svg Network)
if(WIN32)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)
endif()
qt_standard_project_setup(REQUIRES 6.5)
qt_policy(SET QTP0004 NEW)

qt_add_executable(WinDrop ${APP_SOURCES} ${APP_RESOURCES})

set_source_files_properties(qml/Theme.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE
)

qt_add_qml_module(WinDrop
    URI WinDrop
    VERSION 1.0
    QML_FILES
        qml/Theme.qml
        qml/Main.qml
        qml/MobileMain.qml
        qml/components/WindropAutumnLogo.qml
        qml/components/AnimatedSegmentedControl.qml
        qml/components/ToggleSwitch.qml
        qml/components/IconActionButton.qml
        qml/components/TileActionButton.qml
        qml/components/DeviceCard.qml
        qml/components/TransferCard.qml
        qml/components/DropOverlay.qml
        qml/components/GlassDialog.qml
        qml/components/AuditLogDialog.qml
        qml/components/SmoothScrollHelper.qml
        qml/components/WinDropScrollBar.qml
        qml/components/PhotoAlbumGrid.qml
        qml/views/AuthView.qml
        qml/views/ReceiveView.qml
        qml/views/SendView.qml
        qml/views/ChatView.qml
        qml/views/MobileChatView.qml
        qml/views/SettingsView.qml
)

target_include_directories(WinDrop PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/source
    ${CMAKE_CURRENT_SOURCE_DIR}/source/backend
    ${CMAKE_CURRENT_SOURCE_DIR}/source/security
    ${CMAKE_CURRENT_SOURCE_DIR}/source/models
    ${CMAKE_CURRENT_SOURCE_DIR}/source/network
    ${CMAKE_CURRENT_SOURCE_DIR}/source/network/protocol
    ${CMAKE_CURRENT_SOURCE_DIR}/source/network/server
    ${CMAKE_CURRENT_SOURCE_DIR}/source/network/client
    ${CMAKE_CURRENT_SOURCE_DIR}/source/network/audit
)

target_link_libraries(WinDrop PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Svg
    Qt6::Network
)

if(NOT MSVC)
    target_compile_options(WinDrop PRIVATE
        $<$<CONFIG:Release>:-O3 -DNDEBUG -fno-math-errno>
    )
    target_link_options(WinDrop PRIVATE
        $<$<CONFIG:Release>:-s>
    )
endif()

if(WIN32)
    target_link_libraries(WinDrop PRIVATE Qt6::Widgets windowscodecs ole32)
    set_target_properties(WinDrop PROPERTIES
        WIN32_EXECUTABLE TRUE
    )
elseif(ANDROID)
    set_target_properties(WinDrop PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android"
        QT_ANDROID_MIN_SDK_VERSION 26
        QT_ANDROID_TARGET_SDK_VERSION 35
    )
endif()
