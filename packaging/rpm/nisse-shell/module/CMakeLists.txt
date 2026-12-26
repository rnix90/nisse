# SPDX-License-Identifier: GPL-2.0-or-later
# The Nisse.Shell QML module of the AI Native shell (N-940): the applications list, the inbox rows and the widget loader.
cmake_minimum_required(VERSION 3.21)
project(nisse-shell-module LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 DBus Test QuickTest)
find_package(KF6Config REQUIRED) # kf6-kconfig-devel: KDesktopFile reads the .desktop files

set(NISSE_SHELL_SOURCES src/AppsModel.cpp src/InboxModel.cpp src/DBusInboxSource.cpp src/WidgetLoader.cpp src/JobsModel.cpp src/ChangeController.cpp src/DBusChangeSource.cpp src/LookSettings.cpp src/WidgetChoices.cpp src/ScheduleModel.cpp src/DBusEntrySource.cpp)

set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(nisse_shell
    URI Nisse.Shell
    VERSION 1.0
    PLUGIN_TARGET nisse_shellplugin
    SOURCES ${NISSE_SHELL_SOURCES} src/AppsModel.h src/InboxModel.h src/DBusInboxSource.h src/WidgetLoader.h src/JobsModel.h src/ChangeController.h src/DBusChangeSource.h src/LookSettings.h src/WidgetChoices.h src/ScheduleModel.h src/DBusEntrySource.h
    QML_FILES qml/Theme.qml qml/NisseButton.qml qml/SectionHeading.qml qml/EmptyState.qml qml/ChangeThisBox.qml qml/KeepBar.qml qml/ToastRule.qml qml/ApplicationsColumn.qml qml/ActionsColumn.qml qml/ActivationsColumn.qml
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/Nisse/Shell
)
target_include_directories(nisse_shell PRIVATE src)
target_link_libraries(nisse_shell PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus KF6::ConfigCore)

# the plugin and the library are installed side by side in the module folder; the default rpath assumes the library is in /usr/lib64
set_target_properties(nisse_shellplugin nisse_shell PROPERTIES INSTALL_RPATH "$ORIGIN")
set(NISSE_QML_DIR ${CMAKE_INSTALL_LIBDIR}/qt6/qml/Nisse/Shell)
install(TARGETS nisse_shell nisse_shellplugin LIBRARY DESTINATION ${NISSE_QML_DIR} RUNTIME DESTINATION ${NISSE_QML_DIR})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/Nisse/Shell/qmldir ${CMAKE_CURRENT_BINARY_DIR}/Nisse/Shell/nisse_shell.qmltypes DESTINATION ${NISSE_QML_DIR})

enable_testing()
foreach(t appsmodel widgetloader inboxmodel jobsmodel changecontroller looksettings schedulemodel)
    add_executable(tst_${t} tests/tst_${t}.cpp tests/FakeInboxSource.h tests/FakeChangeSource.h tests/FakeEntrySource.h ${NISSE_SHELL_SOURCES})
    target_include_directories(tst_${t} PRIVATE src)
    target_link_libraries(tst_${t} PRIVATE Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::DBus KF6::ConfigCore)
    add_test(NAME tst_${t} COMMAND tst_${t})
    set_tests_properties(tst_${t} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endforeach()

# the QML tests: the real module (not a second copy of its classes) and the real widget files
add_executable(tst_widgets tests/tst_main.cpp tests/FakeInboxSource.h tests/FakeChangeSource.h tests/FakeEntrySource.h)
target_include_directories(tst_widgets PRIVATE src tests)
target_compile_definitions(tst_widgets PRIVATE
    NISSE_QML_BUILD_DIR="${CMAKE_CURRENT_BINARY_DIR}"
    NISSE_TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests"
    NISSE_WIDGETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../widgets"
    QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")
target_link_libraries(tst_widgets PRIVATE Qt6::QuickTest Qt6::Quick Qt6::Qml Qt6::DBus nisse_shell)
add_dependencies(tst_widgets nisse_shellplugin)
add_test(NAME tst_widgets COMMAND tst_widgets -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/tst_widgets.qml)
set_tests_properties(tst_widgets PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# N-940b: the title-bar watch button's KWin script, its logic run with stand-ins for KWin and the daemon
add_test(NAME tst_watchbutton COMMAND tst_widgets -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/tst_watchbutton.qml)
set_tests_properties(tst_watchbutton PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
