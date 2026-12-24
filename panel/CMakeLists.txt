# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.21)
project(nisse-panel VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 DBus Network QuickTest Test)
find_package(KF6IdleTime REQUIRED) # the panel tells the quiet updater when the person is away (N-704); kf6-kidletime-devel
find_package(LayerShellQt REQUIRED) # the sidebar is a layer-shell surface (N-415a); layer-shell-qt-devel in the build VM
qt_standard_project_setup(REQUIRES 6.5)

# N-925j: the Windows-style path translation is libnisse-pathview's, built into the panel from the same sources (one copy of the code)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../pathview ${CMAKE_CURRENT_BINARY_DIR}/pathview)

qt_add_executable(nisse-panel src/main.cpp)
qt_add_qml_module(nisse-panel
    URI Nisse.Panel
    VERSION 1.0
    QML_FILES qml/Main.qml qml/ChatView.qml qml/AuditView.qml qml/StatusBar.qml qml/ApprovalsView.qml qml/AnswerCard.qml qml/Words.js qml/SessionTabs.qml qml/RemoteSwitch.qml qml/KillSwitchBar.qml qml/ConfigView.qml qml/ConnectionBanner.qml qml/DevicesView.qml qml/SyncSwitch.qml qml/DesktopChange.qml qml/QrCode.qml qml/UndoView.qml qml/JobsView.qml qml/SecretsView.qml qml/SecretAsks.qml qml/SetupView.qml qml/ExportView.qml qml/TpmView.qml qml/ChoicesView.qml qml/NetworkDrivesView.qml qml/PageComboBox.qml qml/SectionHeading.qml qml/HelpButton.qml qml/SetupCard.qml
    SOURCES src/DaemonClient.h src/DaemonClient.cpp src/ApprovalNotifier.h src/ApprovalNotifier.cpp
            src/MicWatcher.h src/MicWatcher.cpp src/DesktopNotify.h src/DesktopNotify.cpp src/LauncherBadge.h src/LauncherBadge.cpp
            src/Sidebar.h src/Sidebar.cpp src/PanelService.h src/PanelService.cpp src/LayerShellDock.h src/LayerShellDock.cpp
            src/TrayState.h src/TrayState.cpp src/TrayItem.h src/TrayItem.cpp src/TrayCounts.h src/SecretStore.h src/SecretStore.cpp src/ChoiceStore.h src/ChoiceStore.cpp
            src/SetupText.h src/SetupText.cpp src/WindowsPaths.h src/WindowsPaths.cpp src/AiSetup.h src/AiSetup.cpp src/PrivateNetworkWatch.h src/PrivateNetworkWatch.cpp src/UpdateOffer.h src/UpdateOffer.cpp src/IdleReporter.h src/IdleReporter.cpp src/MachineExport.h src/MachineExport.cpp src/TpmUnlock.h src/TpmUnlock.cpp
)
target_link_libraries(nisse-panel PRIVATE nisse-pathview-static Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::DBus Qt6::Network LayerShellQt::Interface KF6::IdleTime)
install(TARGETS nisse-panel RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

enable_testing()
add_executable(tst_chat tests/tst_main.cpp)
target_compile_definitions(tst_chat PRIVATE QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")
target_link_libraries(tst_chat PRIVATE Qt6::QuickTest Qt6::Quick)
add_test(NAME tst_chat COMMAND tst_chat)
set_tests_properties(tst_chat PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The wheel under the styles an installed system can give the panel (N-306h): Plasma's Breeze, which is what it gets, adds
# a wheel handler to every drop-down; the desktop style turns wheelEnabled on.
foreach(style breeze desktop)
    add_test(NAME tst_wheel_${style} COMMAND tst_chat -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/tst_wheel.qml)
    set_tests_properties(tst_wheel_${style} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_CONTROLS_STYLE=org.kde.${style}")
    # the Choices section under the styles the panel really runs in (N-518b, N-518c: their dialogs fade out, so the test waits)
    add_test(NAME tst_choices_${style} COMMAND tst_chat -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/tst_choices.qml)
    set_tests_properties(tst_choices_${style} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_CONTROLS_STYLE=org.kde.${style}")
endforeach()

# N-929: the Network Drives part of Settings (Unix-like), over a stand-in store.
add_test(NAME tst_netdrives COMMAND tst_chat -input ${CMAKE_CURRENT_SOURCE_DIR}/tests/tst_netdrives.qml)
set_tests_properties(tst_netdrives PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The install choices as Settings reads and changes them (N-306h): scripts stand in for the programs.
add_executable(tst_choicestore tests/tst_choicestore.cpp src/ChoiceStore.cpp)
target_include_directories(tst_choicestore PRIVATE src)
target_link_libraries(tst_choicestore PRIVATE Qt6::Test Qt6::Core)
add_test(NAME tst_choicestore COMMAND tst_choicestore)

# N-925e: Windows-style paths in the AI's replies for the Windows-like experience.
add_executable(tst_windowspaths tests/tst_windowspaths.cpp src/WindowsPaths.cpp)
target_include_directories(tst_windowspaths PRIVATE src)
target_link_libraries(tst_windowspaths PRIVATE nisse-pathview-static Qt6::Test Qt6::Core)
add_test(NAME tst_windowspaths COMMAND tst_windowspaths)

# The sentence about the first-boot fetch of Claude Code, for each state the daemon reports (N-515d).
add_executable(tst_setuptext tests/tst_setuptext.cpp src/SetupText.cpp)
target_include_directories(tst_setuptext PRIVATE src)
target_link_libraries(tst_setuptext PRIVATE Qt6::Test Qt6::Core)
add_test(NAME tst_setuptext COMMAND tst_setuptext)

# N-928: the quiet look at the private network picked at setup, with a stand-in status command.
add_executable(tst_privatenetwork tests/tst_privatenetwork.cpp src/PrivateNetworkWatch.cpp)
target_include_directories(tst_privatenetwork PRIVATE src)
target_link_libraries(tst_privatenetwork PRIVATE Qt6::Test Qt6::Core)
add_test(NAME tst_privatenetwork COMMAND tst_privatenetwork)
set_tests_properties(tst_privatenetwork PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# N-515h: the card in the empty Chat area (Claude Code missing or signed out), with a fake claude and a fake opener.
add_executable(tst_aisetup tests/tst_aisetup.cpp src/AiSetup.cpp)
target_include_directories(tst_aisetup PRIVATE src)
target_link_libraries(tst_aisetup PRIVATE Qt6::Test Qt6::Core)
add_test(NAME tst_aisetup COMMAND tst_aisetup)

# The notification policy and the microphone check (plain Qt Test, no window).
add_executable(tst_notifier tests/tst_notifier.cpp src/ApprovalNotifier.cpp src/MicWatcher.cpp)
target_compile_definitions(tst_notifier PRIVATE FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
target_include_directories(tst_notifier PRIVATE src)
target_link_libraries(tst_notifier PRIVATE Qt6::Test Qt6::Core)
add_test(NAME tst_notifier COMMAND tst_notifier)
set_tests_properties(tst_notifier PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The taskbar badge message and its change-only sending (no bus needed).
# Export This Machine (N-517b): the passphrase on stdin, a USB stick suggested first.
add_executable(tst_machineexport tests/tst_machineexport.cpp src/MachineExport.cpp)
target_include_directories(tst_machineexport PRIVATE src)
target_link_libraries(tst_machineexport PRIVATE Qt6::Test Qt6::Core)
add_test(NAME tst_machineexport COMMAND tst_machineexport)
set_tests_properties(tst_machineexport PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Unlock with This Computer's Chip (N-518d): the state from status, on and off through pkexec, the passphrase on stdin.
add_executable(tst_tpmunlock tests/tst_tpmunlock.cpp src/TpmUnlock.cpp)
target_include_directories(tst_tpmunlock PRIVATE src)
target_link_libraries(tst_tpmunlock PRIVATE Qt6::Test Qt6::Core)
add_test(NAME tst_tpmunlock COMMAND tst_tpmunlock)
set_tests_properties(tst_tpmunlock PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The quiet updater's offer and the idle file (N-704).
add_executable(tst_updateoffer tests/tst_updateoffer.cpp src/UpdateOffer.cpp src/IdleReporter.cpp)
target_include_directories(tst_updateoffer PRIVATE src)
target_link_libraries(tst_updateoffer PRIVATE Qt6::Test Qt6::Core)
add_test(NAME tst_updateoffer COMMAND tst_updateoffer)
set_tests_properties(tst_updateoffer PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(tst_badge tests/tst_badge.cpp src/LauncherBadge.cpp)
target_include_directories(tst_badge PRIVATE src)
target_link_libraries(tst_badge PRIVATE Qt6::Test Qt6::Core Qt6::DBus)
add_test(NAME tst_badge COMMAND tst_badge)
set_tests_properties(tst_badge PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The desktop notice message and its "needs you" sound hint (no bus needed).
add_executable(tst_notify tests/tst_notify.cpp src/DesktopNotify.cpp)
target_include_directories(tst_notify PRIVATE src)
target_link_libraries(tst_notify PRIVATE Qt6::Test Qt6::Core Qt6::DBus)
add_test(NAME tst_notify COMMAND tst_notify)
set_tests_properties(tst_notify PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The sidebar rules (open, slide, edge dwell) and the single-instance control surface (no compositor, no bus needed).
add_executable(tst_sidebar tests/tst_sidebar.cpp src/Sidebar.cpp)
target_include_directories(tst_sidebar PRIVATE src)
target_link_libraries(tst_sidebar PRIVATE Qt6::Test Qt6::Core)
add_test(NAME tst_sidebar COMMAND tst_sidebar)
set_tests_properties(tst_sidebar PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The tray item's state mapping and wording (no bus, no window).
add_executable(tst_trayicon tests/tst_trayicon.cpp src/TrayState.cpp)
target_include_directories(tst_trayicon PRIVATE src)
target_link_libraries(tst_trayicon PRIVATE Qt6::Test Qt6::Core)
add_test(NAME tst_trayicon COMMAND tst_trayicon)
set_tests_properties(tst_trayicon PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The tray item and its menu on a private bus (run under dbus-run-session, so the person's own session bus is never touched).
add_executable(tst_trayitem tests/tst_trayitem.cpp src/TrayItem.cpp src/TrayState.cpp)
target_include_directories(tst_trayitem PRIVATE src)
target_link_libraries(tst_trayitem PRIVATE Qt6::Test Qt6::Core Qt6::DBus)
add_test(NAME tst_trayitem COMMAND dbus-run-session -- $<TARGET_FILE:tst_trayitem>)
set_tests_properties(tst_trayitem PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(tst_panelservice tests/tst_panelservice.cpp src/PanelService.cpp src/Sidebar.cpp)
target_include_directories(tst_panelservice PRIVATE src)
target_link_libraries(tst_panelservice PRIVATE Qt6::Test Qt6::Core Qt6::DBus)
add_test(NAME tst_panelservice COMMAND tst_panelservice)
set_tests_properties(tst_panelservice PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# A secret goes to nisse-secrets on its standard input, never through the daemon (N-706).
add_executable(tst_secretstore tests/tst_secretstore.cpp src/SecretStore.cpp)
target_include_directories(tst_secretstore PRIVATE src)
target_link_libraries(tst_secretstore PRIVATE Qt6::Test Qt6::Core)
add_test(NAME tst_secretstore COMMAND tst_secretstore)
set_tests_properties(tst_secretstore PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
