pragma Singleton
import QtQuick

QtObject {
    // Warm dark graphite palette inspired by Claude Desktop
    readonly property color bgBase: "#141416"
    readonly property color bgSidebar: "#19191C"
    readonly property color bgSurface: "#1E1E22"
    readonly property color bgElevated: "#25252A"
    readonly property color bgHover: "#2D2D33"
    readonly property color bgCode: "#111113"
    readonly property color bgUserBubble: "#26262C"

    readonly property color borderSubtle: "#2E2E35"
    readonly property color borderFocus: "#4A4A55"

    readonly property color accent: "#D97757"
    readonly property color accentHover: "#E4886A"
    readonly property color accentMuted: "#3A251F"

    readonly property color textPrimary: "#ECECF1"
    readonly property color textSecondary: "#A1A1AA"
    readonly property color textMuted: "#71717A"

    readonly property color success: "#4ADE80"
    readonly property color warning: "#FBBF24"
    readonly property color danger: "#F87171"
    readonly property color info: "#60A5FA"

    readonly property string fontSans: "Inter, Noto Sans, sans-serif"
    readonly property string fontMono: "JetBrains Mono, Fira Code, monospace"

    readonly property int radiusSm: 6
    readonly property int radiusMd: 10
    readonly property int radiusLg: 14
}
