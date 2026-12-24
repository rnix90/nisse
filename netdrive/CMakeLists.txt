# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.21)
project(nisse-netdrive VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 QuickTest Test)
qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(nisse-netdrive src/main.cpp src/MountStore.h src/MountStore.cpp)
qt_add_qml_module(nisse-netdrive
    URI Nisse.NetDrive
    VERSION 1.0
    QML_FILES qml/Main.qml qml/MapDriveView.qml
)
target_include_directories(nisse-netdrive PRIVATE src)
target_link_libraries(nisse-netdrive PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2)
install(TARGETS nisse-netdrive RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

enable_testing()
# The store, with a script standing in for nisse-mounts.
add_executable(tst_mountstore tests/tst_mountstore.cpp src/MountStore.cpp)
target_include_directories(tst_mountstore PRIVATE src)
target_link_libraries(tst_mountstore PRIVATE Qt6::Test Qt6::Core)
add_test(NAME tst_mountstore COMMAND tst_mountstore)
set_tests_properties(tst_mountstore PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The window's content (QuickTest, offscreen).
add_executable(tst_view tests/tst_view_main.cpp)
target_compile_definitions(tst_view PRIVATE QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")
target_link_libraries(tst_view PRIVATE Qt6::QuickTest Qt6::Quick Qt6::QuickControls2)
add_test(NAME tst_view COMMAND tst_view)
set_tests_properties(tst_view PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
