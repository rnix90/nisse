# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.21)
project(nisse-pathview VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 REQUIRED COMPONENTS Core)
include(GNUInstallDirs)

# The same sources as a static library: the panel is built with its own copy of the code (it adds this directory), so there is one translation and no
# second package for the panel to wait for.
add_library(nisse-pathview-static STATIC src/pathview.h src/pathview.cpp)
target_compile_definitions(nisse-pathview-static PUBLIC NISSE_PATHVIEW_STATIC PRIVATE NISSE_PATHVIEW_BUILD)
target_include_directories(nisse-pathview-static PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(nisse-pathview-static PUBLIC Qt6::Core)
set_target_properties(nisse-pathview-static PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Only when this is the project being built (the nisse-pathview package), not when the panel adds it:
if(PROJECT_IS_TOP_LEVEL)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    # The shared library kf6-kio and Dolphin link against (N-925k, N-925l).
    add_library(nisse-pathview SHARED src/pathview.h src/pathview.cpp)
    target_compile_definitions(nisse-pathview PRIVATE NISSE_PATHVIEW_BUILD)
    target_include_directories(nisse-pathview PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/nisse>)
    target_link_libraries(nisse-pathview PUBLIC Qt6::Core)
    set_target_properties(nisse-pathview PROPERTIES VERSION ${PROJECT_VERSION} SOVERSION 0)

    install(TARGETS nisse-pathview LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(FILES src/pathview.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/nisse)
    configure_file(nisse-pathview.pc.in nisse-pathview.pc @ONLY)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/nisse-pathview.pc DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)

    set(CMAKE_AUTOMOC ON)
    enable_testing()
    add_executable(tst_pathview tests/tst_pathview.cpp)
    target_link_libraries(tst_pathview PRIVATE nisse-pathview Qt6::Test)
    add_test(NAME tst_pathview COMMAND tst_pathview)
    set_tests_properties(tst_pathview PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
