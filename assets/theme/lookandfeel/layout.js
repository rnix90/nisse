// SPDX-License-Identifier: GPL-2.0-or-later
// The nisse default panel (ledger N-109), shipped as contents/layouts/org.kde.plasma.desktop-layout.js in both nisse
// looks. Based on Plasma's stock default panel (KDE, GPL-2.0-or-later): a bottom panel, the start button, pinned
// launchers, the task list, a separator, the tray, the clock and the show-desktop button. Differences from stock: the
// nisse AI panel app is pinned first, the virtual desktop pager and Discover are not shown, and the terminal is pinned.
// The file manager is pinned as a preferred:// entry so the default app chosen in N-507 flows through. No browser is pinned
// (N-508a); the installer lets the user tick more pins (N-508c).
var panel = new Panel
var panelScreen = panel.screen

panel.height = 2 * Math.ceil(gridUnit * 2.5 / 2)

// Restrict a horizontal panel to the width of a 21:9 monitor, as stock does.
const maximumAspectRatio = 21/9;
if (panel.formFactor === "horizontal") {
    const geo = screenGeometry(panelScreen);
    const maximumWidth = Math.ceil(geo.height * maximumAspectRatio);

    if (geo.width > maximumWidth) {
        panel.alignment = "center";
        panel.minimumLength = maximumWidth;
        panel.maximumLength = maximumWidth;
    }
}

var kickoff = panel.addWidget("org.kde.plasma.kickoff")
// the start button shows nisse's icon from the first login on: said here, not left to the look-and-feel's setup script, which did not hold after the first
// restart on a real install (Bert's install notes, N-901o: the KDE icon came back)
kickoff.currentConfigGroup = ["General"]
kickoff.writeConfig("icon", "start-here")
// The menu opens tall enough for its whole list of categories and one more. At Plasma's own first size (513 pixels at 100 percent) the last one missed
// by a pixel or two and the list got a scroll bar (found 2026-12-25). A person who resizes the menu keeps their size.
kickoff.currentConfigGroup = []
kickoff.writeConfig("popupHeight", gridUnit * 30)
kickoff.writeConfig("popupWidth", gridUnit * 36)

var tasks = panel.addWidget("org.kde.plasma.icontasks")
tasks.currentConfigGroup = ["General"]
tasks.writeConfig("launchers", [
    "applications:nisse-panel.desktop",
    "preferred://filemanager",
    "applications:org.kde.konsole.desktop",
    "applications:systemsettings.desktop"
])

panel.addWidget("org.kde.plasma.marginsseparator")
panel.addWidget("org.nisse.modetoggle") // the AI Native switch, from the nisse-shell package (N-940)
panel.addWidget("org.kde.plasma.systemtray")
panel.addWidget("org.kde.plasma.digitalclock")
panel.addWidget("org.kde.plasma.showdesktop")
