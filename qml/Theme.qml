pragma Singleton
import QtQuick

QtObject {
    readonly property string fontFamily: "Inter"

    readonly property color accentGold: "#F8B368"
    readonly property color accentGoldBright: "#FFC98A"
    readonly property color accentOrange: "#F5A644"
    readonly property color accentCopper: "#E06C2B"
    readonly property color accentCopperDark: "#BE551E"
    readonly property color accentMint: "#74D4C0"

    readonly property color textPrimary: "#EDE8E3"
    readonly property color textBright: "#FFFFFF"
    readonly property color textSecondary: "#A89F95"
    readonly property color textMuted: "#7B8A85"
    readonly property color textLight: "#DEE3E0"

    readonly property color barBg: Qt.rgba(12/255, 16/255, 14/255, 0.90)
    readonly property color sidebarBg: Qt.rgba(12/255, 16/255, 14/255, 0.78)
    readonly property color glassBg: Qt.rgba(18/255, 24/255, 21/255, 0.82)
    readonly property color glassBgHover: Qt.rgba(28/255, 38/255, 32/255, 0.94)
    readonly property color tileBg: Qt.rgba(22/255, 30/255, 26/255, 0.82)
    readonly property color tileBgHover: Qt.rgba(34/255, 46/255, 39/255, 0.94)
    readonly property color transferBg: Qt.rgba(20/255, 28/255, 24/255, 0.90)

    readonly property color glassBorder: Qt.rgba(1, 1, 1, 0.12)
    readonly property color glassBorderSubtle: Qt.rgba(1, 1, 1, 0.08)
    readonly property color glassBorderHover: Qt.rgba(245/255, 166/255, 68/255, 0.55)
    readonly property color windowBorder: Qt.rgba(1, 1, 1, 0.14)
}
