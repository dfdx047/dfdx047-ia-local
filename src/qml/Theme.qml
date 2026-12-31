// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

pragma Singleton
import QtQuick

QtObject {
    id: theme

    // Reactive theme configuration (synced live from AppSettings in Main.qml)
    property string mode: "liquid_glass"       // "liquid_glass" | "solid"
    property color accentBase: "#D97757"       // Customizable predominant accent
    property real glassOpacity: 0.78           // 0.45..0.95
    property bool windowBlurActive: false      // True only when KWin real blur-behind is active (GPU mode)

    readonly property bool isGlass: mode === "liquid_glass"

    readonly property var accentPresets: [
        { name: "Âmbar",    subtitle: "Terracota",    hex: "#D97757" },
        { name: "Gelo",     subtitle: "Azul Gelo",    hex: "#6CB6FF" },
        { name: "Safira",   subtitle: "Azul Profundo",hex: "#4F8CFF" },
        { name: "Esmeralda",subtitle: "Verde Claro",  hex: "#34D399" },
        { name: "Violeta",  subtitle: "Lavanda Suave",hex: "#A78BFA" },
        { name: "Quartzo",  subtitle: "Rosa Suave",   hex: "#F472B6" },
        { name: "Grafite",  subtitle: "Monocromático",hex: "#9CA3AF" }
    ]

    function clamp01(v) {
        return Math.max(0.0, Math.min(1.0, v));
    }

    function mixColor(c1, c2, t) {
        var a = Qt.color(c1);
        var b = Qt.color(c2);
        var k = clamp01(t);
        return Qt.rgba(
            a.r + (b.r - a.r) * k,
            a.g + (b.g - a.g) * k,
            a.b + (b.b - a.b) * k,
            1.0
        );
    }

    function withAlpha(c, alpha) {
        var col = Qt.color(c);
        return Qt.rgba(col.r, col.g, col.b, clamp01(alpha));
    }

    function relativeLuminance(c) {
        var col = Qt.color(c);
        function lin(ch) {
            return ch <= 0.03928 ? (ch / 12.92) : Math.pow((ch + 0.055) / 1.055, 2.4);
        }
        return 0.2126 * lin(col.r) + 0.7152 * lin(col.g) + 0.0722 * lin(col.b);
    }

    // Dynamic accent tokens (shared by both Liquid Glass and Solid themes)
    readonly property color accent: accentBase
    readonly property color accentHover: mixColor(accentBase, "#FFFFFF", 0.16)
    readonly property color accentText: relativeLuminance(accentBase) < 0.22
                                        ? mixColor(accentBase, "#FFFFFF", 0.32)
                                        : mixColor(accentBase, "#FFFFFF", 0.14)
    readonly property color accentMuted: isGlass
                                         ? withAlpha(mixColor("#161822", accentBase, 0.30), 0.56)
                                         : mixColor("#1B1B20", accentBase, 0.20)
    readonly property color accentBorder: isGlass
                                          ? withAlpha(mixColor("#2A2E3B", accentBase, 0.62), 0.68)
                                          : mixColor("#282830", accentBase, 0.45)
    readonly property color textOnAccent: relativeLuminance(accentBase) > 0.46 ? "#111216" : "#FFFFFF"

    // Atmospheric backdrop gradients (Liquid Glass)
    readonly property color bgCanvasTop: isGlass
                                         ? withAlpha(mixColor("#101218", accentBase, 0.075), windowBlurActive ? Math.max(0.76, glassOpacity) : 1.0)
                                         : "#161618"
    readonly property color bgCanvasMid: isGlass
                                         ? withAlpha(mixColor("#121319", accentBase, 0.038), windowBlurActive ? Math.max(0.80, glassOpacity + 0.04) : 1.0)
                                         : "#161618"
    readonly property color bgCanvasBottom: isGlass
                                            ? withAlpha(mixColor("#0C0D12", accentBase, 0.025), windowBlurActive ? Math.max(0.84, glassOpacity + 0.08) : 1.0)
                                            : "#161618"
    readonly property color glassTint: withAlpha(mixColor("#181B24", accentBase, 0.14), 0.14)
    readonly property color glassSpecular: withAlpha(mixColor("#FFFFFF", accentHover, 0.18), 0.17)
    readonly property color glassSpecularMid: Qt.rgba(1, 1, 1, 0.065)
    readonly property color glassSpecularBottom: Qt.rgba(0, 0, 0, 0.34)
    readonly property color glassTopHighlight: withAlpha(mixColor("#FFFFFF", accentHover, 0.22), 0.14)

    // Core surface palette (Dual-theme: Liquid Glass vs Solid)
    readonly property color bgBase: isGlass
                                    ? withAlpha(mixColor("#111319", accentBase, 0.035), windowBlurActive ? Math.max(0.76, glassOpacity) : 1.0)
                                    : "#161618"
    readonly property color bgSidebar: isGlass
                                       ? withAlpha(mixColor("#161821", accentBase, 0.055), clamp01(glassOpacity * 0.88))
                                       : "#1C1C1F"
    readonly property color bgSurface: isGlass
                                       ? withAlpha(mixColor("#1B1E27", accentBase, 0.050), clamp01(glassOpacity * 0.80))
                                       : "#202024"
    readonly property color bgElevated: isGlass
                                        ? withAlpha(mixColor("#242834", accentBase, 0.065), clamp01(glassOpacity * 0.88))
                                        : "#27272C"
    readonly property color bgPopup: isGlass
                                     ? withAlpha(mixColor("#1B1E27", accentBase, 0.065), Math.max(0.93, glassOpacity + 0.14))
                                     : "#27272C"
    readonly property color bgHover: isGlass
                                     ? withAlpha(mixColor("#303545", accentBase, 0.09), 0.74)
                                     : "#303037"
    readonly property color bgActive: isGlass
                                      ? withAlpha(mixColor("#3A4053", accentBase, 0.13), 0.84)
                                      : "#36363F"
    readonly property color bgCode: isGlass ? "#0E1015" : "#111114"
    readonly property color bgUserBubble: isGlass
                                          ? withAlpha(mixColor("#232734", accentBase, 0.095), clamp01(glassOpacity * 0.85))
                                          : "#25252B"

    readonly property color borderSubtle: isGlass ? withAlpha(mixColor("#FFFFFF", accentBase, 0.12), 0.105) : "#2D2D35"
    readonly property color borderFocus: isGlass ? withAlpha(mixColor("#FFFFFF", accentHover, 0.30), 0.24) : "#525260"
    readonly property color borderStrong: isGlass ? withAlpha(mixColor("#FFFFFF", accentBase, 0.16), 0.165) : "#3F3F4A"

    readonly property color textPrimary: "#F2F3F7"
    readonly property color textSecondary: "#A8ABB8"
    readonly property color textMuted: "#777B8A"

    readonly property color success: "#4ADE80"
    readonly property color successMuted: isGlass ? Qt.rgba(0.09, 0.24, 0.16, 0.65) : "#173022"
    readonly property color warning: "#FBBF24"
    readonly property color warningMuted: isGlass ? Qt.rgba(0.24, 0.19, 0.08, 0.68) : "#332813"
    readonly property color danger: "#F87171"
    readonly property color dangerMuted: isGlass ? Qt.rgba(0.27, 0.11, 0.13, 0.68) : "#3B1C1E"
    readonly property color info: "#60A5FA"
    readonly property color infoMuted: isGlass ? Qt.rgba(0.10, 0.17, 0.28, 0.68) : "#1A283D"

    readonly property string fontSans: "Inter, Noto Sans, sans-serif"
    readonly property string fontMono: "JetBrains Mono, Fira Code, monospace"

    // Standardized icon sizes
    readonly property int iconXs: 14
    readonly property int iconSm: 16
    readonly property int iconMd: 18
    readonly property int iconLg: 20

    // Radii
    readonly property int radiusXs: 6
    readonly property int radiusSm: 9
    readonly property int radiusMd: 13
    readonly property int radiusLg: 16

    // Animation duration for micro-interactions
    readonly property int animFast: 140
}
