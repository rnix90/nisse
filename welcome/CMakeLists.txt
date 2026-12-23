# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.21)
project(nisse-welcome VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 QuickTest Test)
qt_standard_project_setup(REQUIRES 6.5)

# The logic of the Claude Code setup window and of when it opens by itself, with no window in it (N-515c).
add_library(nisse-welcome-core STATIC src/ClaudeSetup.h src/ClaudeSetup.cpp src/ProviderSetup.h src/ProviderSetup.cpp src/Policy.h src/Policy.cpp)
target_include_directories(nisse-welcome-core PUBLIC src)
target_link_libraries(nisse-welcome-core PUBLIC Qt6::Core)

qt_add_executable(nisse-welcome src/main.cpp)
qt_add_qml_module(nisse-welcome
    URI Nisse.Welcome
    VERSION 1.0
    QML_FILES qml/Main.qml qml/ClaudeSetupView.qml qml/ProviderSetupView.qml qml/ProviderPickerView.qml qml/EmberButton.qml qml/Tour.qml qml/TourView.qml qml/tour.js
)
target_link_libraries(nisse-welcome PRIVATE nisse-welcome-core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2)
install(TARGETS nisse-welcome RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

enable_testing()
add_executable(tst_claudesetup tests/tst_claudesetup.cpp)
target_compile_definitions(tst_claudesetup PRIVATE FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
target_link_libraries(tst_claudesetup PRIVATE nisse-welcome-core Qt6::Test)
add_test(NAME tst_claudesetup COMMAND tst_claudesetup)
set_tests_properties(tst_claudesetup PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(tst_providersetup tests/tst_providersetup.cpp)
target_compile_definitions(tst_providersetup PRIVATE FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
target_link_libraries(tst_providersetup PRIVATE nisse-welcome-core Qt6::Test)
add_test(NAME tst_providersetup COMMAND tst_providersetup)
set_tests_properties(tst_providersetup PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(tst_policy tests/tst_policy.cpp)
target_link_libraries(tst_policy PRIVATE nisse-welcome-core Qt6::Test)
add_test(NAME tst_policy COMMAND tst_policy)
set_tests_properties(tst_policy PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The window's content for every state (QuickTest, offscreen).
add_executable(tst_view tests/tst_view_main.cpp)
target_compile_definitions(tst_view PRIVATE QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")
target_link_libraries(tst_view PRIVATE Qt6::QuickTest Qt6::Quick Qt6::QuickControls2)
add_test(NAME tst_view COMMAND tst_view)
set_tests_properties(tst_view PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
