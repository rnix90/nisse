# SPDX-License-Identifier: GPL-2.0-or-later
# The Nisse.Shell QML module of the AI Native shell (N-940): the applications list, the inbox rows and the widget loader.
cmake_minimum_required(VERSION 3.21)
project(nisse-shell-module LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)
find_package(Qt6 REQUIRED COMPONENTS Core Qml Quick DBus Test)
find_package(KF6Config REQUIRED) # kf6-kconfig-devel: KDesktopFile reads the .desktop files

set(NISSE_SHELL_SOURCES src/AppsModel.cpp src/InboxModel.cpp src/DBusInboxSource.cpp src/WidgetLoader.cpp)

qt_add_qml_module(nisse_shell
    URI Nisse.Shell
    VERSION 1.0
    PLUGIN_TARGET nisse_shellplugin
    SOURCES ${NISSE_SHELL_SOURCES} src/AppsModel.h src/InboxModel.h src/DBusInboxSource.h src/WidgetLoader.h
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/Nisse/Shell
)
target_include_directories(nisse_shell PRIVATE src)
target_link_libraries(nisse_shell PRIVATE Qt6::Core Qt6::Qml Qt6::Quick Qt6::DBus KF6::ConfigCore)

set(NISSE_QML_DIR ${CMAKE_INSTALL_LIBDIR}/qt6/qml/Nisse/Shell)
install(TARGETS nisse_shell nisse_shellplugin LIBRARY DESTINATION ${NISSE_QML_DIR} RUNTIME DESTINATION ${NISSE_QML_DIR})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/Nisse/Shell/qmldir ${CMAKE_CURRENT_BINARY_DIR}/Nisse/Shell/nisse_shell.qmltypes DESTINATION ${NISSE_QML_DIR})

enable_testing()
foreach(t appsmodel widgetloader inboxmodel)
    add_executable(tst_${t} tests/tst_${t}.cpp ${NISSE_SHELL_SOURCES})
    target_include_directories(tst_${t} PRIVATE src)
    target_link_libraries(tst_${t} PRIVATE Qt6::Test Qt6::Core Qt6::Qml Qt6::DBus KF6::ConfigCore)
    add_test(NAME tst_${t} COMMAND tst_${t})
    set_tests_properties(tst_${t} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endforeach()
