pragma Singleton
import QtQuick
import Folio.Ui

// Design tokens. Light and dark are two sets of the same names; nothing else in the UI hard-codes a colour.
QtObject {
    readonly property bool dark: ThemeState.dark

    // surfaces
    readonly property color bg: dark ? "#17181c" : "#f5f6f8"          // window
    readonly property color surface: dark ? "#1f2126" : "#ffffff"     // bars, panels, cards
    readonly property color surfaceAlt: dark ? "#272a31" : "#eef0f4"  // inputs, hovered rows
    readonly property color canvas: dark ? "#0f1013" : "#e3e6eb"      // behind the pages
    readonly property color border: dark ? "#30343c" : "#e0e3e9"
    readonly property color borderStrong: dark ? "#454a55" : "#c9ced8"
    // text
    readonly property color text: dark ? "#e8eaee" : "#1b1f27"
    readonly property color textMuted: dark ? "#8f97a6" : "#667085"
    readonly property color textDisabled: dark ? "#5b6270" : "#a4abb8"
    // brand accent (#2563eb light, #6b9bff dark)
    readonly property color accent: dark ? "#6b9bff" : "#2563eb"
    readonly property color accentText: dark ? "#0b1220" : "#ffffff"
    readonly property color accentSoft: dark ? Qt.rgba(0.42, 0.61, 1, 0.20) : Qt.rgba(0.145, 0.388, 0.922, 0.12)
    readonly property color danger: dark ? "#ff6b5e" : "#d92d20"
    readonly property color success: dark ? "#4ade80" : "#16a34a"
    readonly property color warning: dark ? "#fbbf24" : "#d97706"
    // interaction
    readonly property color hover: dark ? Qt.rgba(1, 1, 1, 0.07) : Qt.rgba(0, 0, 0, 0.055)
    readonly property color pressed: dark ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(0, 0, 0, 0.10)
    readonly property color scrim: dark ? Qt.rgba(0, 0, 0, 0.55) : Qt.rgba(0.07, 0.09, 0.13, 0.35)
    readonly property color shadow: dark ? Qt.rgba(0, 0, 0, 0.5) : Qt.rgba(0.07, 0.09, 0.16, 0.18)

    // metrics
    readonly property int radius: 8
    readonly property int radiusSmall: 6
    readonly property int s1: 4
    readonly property int s2: 8
    readonly property int s3: 12
    readonly property int s4: 16
    readonly property int s5: 24
    readonly property int s6: 32
    readonly property int controlHeight: 32
    readonly property int tabBarHeight: 40
    readonly property int modeBarHeight: 48
    readonly property int toolbarHeight: 44
    readonly property int statusBarHeight: 30
    readonly property int icon: 18

    // type
    readonly property int fontSize: 13
    readonly property int fontSmall: 12
    readonly property int fontLarge: 15
    readonly property int fontTitle: 22
    readonly property int fontHero: 30
    readonly property string fontFamily: Qt.application.font.family

    function mix(a, b, t) { return Qt.rgba(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1) }
}
