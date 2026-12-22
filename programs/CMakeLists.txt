# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.21)
project(nisse-installed-programs VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 QuickTest Test)
qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(nisse-installed-programs src/main.cpp src/ProgramStore.h src/ProgramStore.cpp)
qt_add_qml_module(nisse-installed-programs
    URI Nisse.Programs
    VERSION 1.0
    QML_FILES qml/Main.qml qml/ProgramsView.qml
)
target_include_directories(nisse-installed-programs PRIVATE src)
target_link_libraries(nisse-installed-programs PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2)
install(TARGETS nisse-installed-programs RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

enable_testing()
# The store, with a script standing in for nisse-programs.
add_executable(tst_programstore tests/tst_programstore.cpp src/ProgramStore.cpp)
target_include_directories(tst_programstore PRIVATE src)
target_link_libraries(tst_programstore PRIVATE Qt6::Test Qt6::Core)
add_test(NAME tst_programstore COMMAND tst_programstore)
set_tests_properties(tst_programstore PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The window's content (QuickTest, offscreen).
add_executable(tst_view tests/tst_view_main.cpp)
target_compile_definitions(tst_view PRIVATE QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")
target_link_libraries(tst_view PRIVATE Qt6::QuickTest Qt6::Quick Qt6::QuickControls2)
add_test(NAME tst_view COMMAND tst_view)
set_tests_properties(tst_view PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
