// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick

/**
 * Ultraleve Liquid Glass / Solid adaptive surface.
 * Zero MultiEffect / FastBlur overhead: achieves refined Apple-inspired smoky glass
 * using layered translucency, subtle vertical sheen, 1px specular refraction rim
 * and 140ms OutCubic micro-transitions. Falls back to crisp flat charcoal in Solid mode.
 */
Rectangle {
    id: surface

    // "card" | "panel" | "elevated" | "popup" | "composer" | "sidebar"
    property string variant: "card"
    property bool hovered: false
    property bool focused: false
    property bool active: false
    property bool accentBordered: false
    property bool showTopHighlight: true

    readonly property color resolvedFill: {
        if (variant === "sidebar") return Theme.bgSidebar;
        if (variant === "popup") return Theme.bgPopup;
        if (variant === "composer") {
            return Theme.isGlass
                ? Theme.withAlpha(Theme.mixColor("#1E212C", Theme.accent, 0.06), Math.min(0.92, Theme.glassOpacity * 0.88))
                : Theme.bgSurface;
        }
        if (variant === "elevated") {
            if (active) return Theme.bgActive;
            if (hovered) return Theme.bgHover;
            return Theme.bgElevated;
        }
        if (variant === "panel") {
            return Theme.isGlass
                ? Theme.withAlpha(Theme.mixColor("#151820", Theme.accent, 0.05), Math.min(0.90, Theme.glassOpacity * 0.85))
                : Theme.bgBase;
        }
        // default "card"
        if (active) return Theme.bgElevated;
        if (hovered) return Theme.bgHover;
        return Theme.bgSurface;
    }

    readonly property color resolvedBorder: {
        if (accentBordered) return Theme.accentBorder;
        if (focused) return Theme.borderFocus;
        if (hovered) return Theme.borderStrong;
        return Theme.borderSubtle;
    }

    radius: variant === "composer" ? Theme.radiusLg : (variant === "panel" || variant === "sidebar" ? 0 : Theme.radiusMd)
    color: resolvedFill
    border.width: (variant === "panel" || variant === "sidebar") ? 0 : 1
    border.color: resolvedBorder

    Behavior on color {
        ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic }
    }
    Behavior on border.color {
        ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic }
    }

    // Subtle vertical glass sheen overlay (Liquid Glass only)
    Rectangle {
        visible: Theme.isGlass && surface.variant !== "panel"
        anchors.fill: parent
        anchors.margins: surface.border.width
        radius: Math.max(0, surface.radius - surface.border.width)
        z: 0
        gradient: Gradient {
            GradientStop { position: 0.0; color: surface.hovered ? Qt.rgba(1, 1, 1, 0.055) : Qt.rgba(1, 1, 1, 0.032) }
            GradientStop { position: 0.35; color: Qt.rgba(1, 1, 1, 0.008) }
            GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.06) }
        }
    }

    // Crisp 1px top specular refraction highlight (Liquid Glass only)
    Rectangle {
        visible: Theme.isGlass && surface.showTopHighlight && surface.radius > 0
        anchors.top: parent.top
        anchors.topMargin: surface.border.width
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: Math.max(8, surface.radius * 0.7)
        anchors.rightMargin: Math.max(8, surface.radius * 0.7)
        height: 1
        z: 1
        color: surface.focused || surface.accentBordered
               ? Theme.withAlpha(Theme.accentHover, 0.36)
               : Theme.glassTopHighlight
        Behavior on color {
            ColorAnimation { duration: Theme.animFast; easing.type: Easing.OutCubic }
        }
    }
}
