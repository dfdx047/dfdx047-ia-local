// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import QtQuick

/**
 * Reusable smooth, responsive wheel/touchpad scroll handler for ListView, Flickable, and ScrollView.
 * Critical: target is explicitly null so Qt's WheelHandler never conflicts with Flickable's geometry
 * or internal wheelEvent delivery on Wayland/KDE Plasma.
 */
WheelHandler {
    id: handler
    target: null
    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
    orientation: Qt.Vertical

    property var flickable: parent
    property real stepPx: 120
    property real touchpadMultiplier: 1.15
    property real targetY: 0
    property bool tracking: false

    // Emitted whenever the user actively scrolls; deltaY > 0 means scrolling UP (toward top)
    signal userScrolled(real deltaY)

    property NumberAnimation _anim: NumberAnimation {
        target: handler.flickable
        property: "contentY"
        duration: 95
        easing.type: Easing.OutCubic
        onFinished: handler.tracking = false
    }

    function minContentY(f) {
        var topM = (f.topMargin !== undefined) ? f.topMargin : 0;
        return f.originY - topM;
    }

    function maxContentY(f) {
        var topM = (f.topMargin !== undefined) ? f.topMargin : 0;
        var botM = (f.bottomMargin !== undefined) ? f.bottomMargin : 0;
        var minY = f.originY - topM;
        return Math.max(minY, f.originY + f.contentHeight + botM - f.height);
    }

    function stopScroll() {
        _anim.stop();
        tracking = false;
    }

    onWheel: function(event) {
        var f = handler.flickable;
        if (!f || f.contentHeight === undefined || f.height === undefined) {
            event.accepted = false;
            return;
        }
        var minY = minContentY(f);
        var maxY = maxContentY(f);
        if (maxY <= minY + 0.5) {
            event.accepted = false;
            return;
        }

        var isTouchpad = (event.pixelDelta && event.pixelDelta.y !== 0);
        var dy = isTouchpad
            ? (event.pixelDelta.y * handler.touchpadMultiplier)
            : ((event.angleDelta.y / 120.0) * handler.stepPx);

        if (dy === 0) {
            event.accepted = false;
            return;
        }

        // Let outer scrollable take over if already clamped at boundary and pushing further out
        var curY = f.contentY;
        if ((dy > 0 && curY <= minY + 0.5 && !tracking) || (dy < 0 && curY >= maxY - 0.5 && !tracking)) {
            event.accepted = false;
            return;
        }

        if (typeof f.cancelFlick === "function") {
            f.cancelFlick();
        }

        handler.userScrolled(dy);

        if (isTouchpad) {
            _anim.stop();
            tracking = false;
            var directY = Math.max(minY, Math.min(maxY, curY - dy));
            f.contentY = directY;
            targetY = directY;
        } else {
            var baseY = (_anim.running && tracking) ? targetY : curY;
            var nextY = Math.max(minY, Math.min(maxY, baseY - dy));
            targetY = nextY;
            tracking = true;
            _anim.stop();
            _anim.target = f;
            _anim.from = curY;
            _anim.to = nextY;
            _anim.start();
        }
        event.accepted = true;
    }
}
