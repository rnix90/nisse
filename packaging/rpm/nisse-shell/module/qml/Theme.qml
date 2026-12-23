// SPDX-License-Identifier: GPL-2.0-or-later
pragma Singleton
import QtQuick

// The Ember palette (assets/palette/ember.json, the dark set) and the sizes of the AI Native shell. One accent: Ember, on actions and the focus; everything else is Ink and Paper.
QtObject {
    readonly property color base: "#1b2330"
    readonly property color surface: "#222c3b"
    readonly property color surface2: "#2b3749"
    readonly property color divider: "#354156"
    readonly property color outline: "#7a8699"
    readonly property color text: "#f6f2e9"
    readonly property color muted: "#aab1bd"
    readonly property color accent: "#e0623f"
    readonly property color accentHover: "#e37353"
    readonly property color accentPressed: "#bd573c"
    readonly property color textOnAccent: "#1b2330"
    readonly property color accentText: "#f28463"
    readonly property color alertText: "#ff7a88"
    readonly property color okText: "#58b983"

    // 48 dp is the touch size of the tablet launcher; on a desktop screen a little less is enough
    readonly property int target: 44
    readonly property int gap: 12
    readonly property int margin: 24
    readonly property int headingSize: 18
    readonly property int bodySize: 14
    readonly property int smallSize: 12
    readonly property int panelWidth: 420 // the pinned nisse panel (the third column)
    readonly property int appsWidth: 300
}
