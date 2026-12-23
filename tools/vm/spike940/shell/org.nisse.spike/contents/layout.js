// THROWAWAY spike. One slim panel (taskbar, tray, clock) from Plasma's own template, and the three-column containment on the desktop.
loadTemplate("org.kde.plasma.desktop.defaultPanel");
var desktopsArray = desktopsForActivity(currentActivity());
for (var j = 0; j < desktopsArray.length; j++) {
    desktopsArray[j].wallpaperPlugin = "org.kde.image";
}
