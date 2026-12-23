// SPDX-License-Identifier: GPL-2.0-or-later
// The AI Native shell's first layout (N-940): a slim bar along the bottom and the three-column containment as the desktop. The bar is nisse's own (not Plasma's
// stock panel template): the system tray and the clock; the mode toggle is added with the containment's widgets (docs/superpowers/plans/2026-12-23-ai-native-shell.md).
var panel = new Panel
panel.location = "bottom"
panel.height = 2 * Math.ceil(gridUnit * 2.5 / 2)

panel.addWidget("org.kde.plasma.marginsseparator")
panel.addWidget("org.kde.plasma.systemtray")
panel.addWidget("org.kde.plasma.digitalclock")

var desktopsArray = desktopsForActivity(currentActivity());
for (var j = 0; j < desktopsArray.length; j++) {
    desktopsArray[j].wallpaperPlugin = "org.kde.image";
}
