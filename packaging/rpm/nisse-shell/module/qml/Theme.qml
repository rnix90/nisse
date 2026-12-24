// SPDX-License-Identifier: GPL-2.0-or-later
pragma Singleton
import QtQuick
import Nisse.Shell

// The Ember palette (assets/palette/ember.json, the dark set) and the sizes of the AI Native shell. One accent: Ember, on actions and the focus; everything else is Ink and Paper.
// The accent, the text sizes and the spacing follow the person's look file (Look, N-940g); without one they are exactly these.
QtObject {
    readonly property color base: "#1b2330"
    readonly property color surface: "#222c3b"
    readonly property color surface2: "#2b3749"
    readonly property color divider: "#354156"
    readonly property color outline: "#7a8699"
    readonly property color text: "#f6f2e9"
    readonly property color muted: "#aab1bd"
    readonly property color accent: Look.accent
    readonly property color accentHover: Look.accentHover
    readonly property color accentPressed: Look.accentPressed
    readonly property color textOnAccent: "#1b2330"
    readonly property color accentText: Look.accentText
    readonly property color alertText: "#ff7a88"
    readonly property color okText: "#58b983"

    // 48 dp is the touch size of the tablet launcher; on a desktop screen a little less is enough
    readonly property int target: 44
    readonly property int gap: Math.round(12 * Look.gapFactor)
    readonly property int margin: Math.round(24 * Look.gapFactor)
    readonly property int headingSize: Math.round(18 * Look.textScale)
    readonly property int bodySize: Math.round(14 * Look.textScale)
    readonly property int smallSize: Math.round(12 * Look.textScale)
}
