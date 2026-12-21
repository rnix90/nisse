# SPDX-FileCopyrightText: 2026 nisse
# SPDX-License-Identifier: GPL-2.0-or-later

# nisse's tests of nisse's code in this fork (N-306e). Upstream has none.
find_package(Qt6 ${QT_MIN_VERSION} NO_MODULE REQUIRED COMPONENTS Core Test)

add_executable(choiceset_test
    choiceset_test.cpp
    ${CMAKE_SOURCE_DIR}/src/auth/choiceset.cpp
)
target_include_directories(choiceset_test PRIVATE ${CMAKE_SOURCE_DIR}/src/auth)
target_link_libraries(choiceset_test PRIVATE Qt6::Core Qt6::Test)
add_test(NAME choiceset_test COMMAND choiceset_test)

# N-517b: the root helper's import from another nisse
add_executable(machineimport_test
    machineimport_test.cpp
    ${CMAKE_SOURCE_DIR}/src/auth/machineimport.cpp
)
target_include_directories(machineimport_test PRIVATE ${CMAKE_SOURCE_DIR}/src/auth)
target_link_libraries(machineimport_test PRIVATE Qt6::Core Qt6::Test)
add_test(NAME machineimport_test COMMAND machineimport_test)

# N-518d: the root helper's Unlock with This Computer's Chip (nisse-tpm-unlock enable)
add_executable(tpmunlock_test
    tpmunlock_test.cpp
    ${CMAKE_SOURCE_DIR}/src/auth/tpmunlock.cpp
)
target_include_directories(tpmunlock_test PRIVATE ${CMAKE_SOURCE_DIR}/src/auth)
target_link_libraries(tpmunlock_test PRIVATE Qt6::Core Qt6::Test)
add_test(NAME tpmunlock_test COMMAND tpmunlock_test)

add_executable(choiceslisting_test
    choiceslisting_test.cpp
    ${CMAKE_SOURCE_DIR}/modules/choicesutil/choiceslisting.cpp
)
target_include_directories(choiceslisting_test PRIVATE ${CMAKE_SOURCE_DIR}/modules/choicesutil)
target_link_libraries(choiceslisting_test PRIVATE Qt6::Core Qt6::Test)
add_test(NAME choiceslisting_test COMMAND choiceslisting_test)

add_executable(launcherlisting_test
    launcherlisting_test.cpp
    ${CMAKE_SOURCE_DIR}/modules/choicesutil/launcherlisting.cpp
)
target_include_directories(launcherlisting_test PRIVATE ${CMAKE_SOURCE_DIR}/modules/choicesutil)
target_link_libraries(launcherlisting_test PRIVATE Qt6::Core Qt6::Test KF6::ConfigCore)
add_test(NAME launcherlisting_test COMMAND launcherlisting_test)

add_executable(extraslisting_test
    extraslisting_test.cpp
    ${CMAKE_SOURCE_DIR}/modules/choicesutil/extraslisting.cpp
)
target_include_directories(extraslisting_test PRIVATE ${CMAKE_SOURCE_DIR}/modules/choicesutil)
target_link_libraries(extraslisting_test PRIVATE Qt6::Core Qt6::Test)
add_test(NAME extraslisting_test COMMAND extraslisting_test)

# N-901j: the queue behind ChoicesUtil::applyChoice
add_executable(applyqueue_test
    applyqueue_test.cpp
    ${CMAKE_SOURCE_DIR}/modules/choicesutil/applyqueue.cpp
)
target_include_directories(applyqueue_test PRIVATE ${CMAKE_SOURCE_DIR}/modules/choicesutil)
target_link_libraries(applyqueue_test PRIVATE Qt6::Core Qt6::Test)
add_test(NAME applyqueue_test COMMAND applyqueue_test)
