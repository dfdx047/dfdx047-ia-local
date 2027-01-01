// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

import DFDX047
import QtQuick

Canvas {
    id: root
    property var beforeRun: null
    property var afterRun: null

    onBeforeRunChanged: requestPaint()
    onAfterRunChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    Connections {
        target: Theme
        function onAccentBaseChanged() { root.requestPaint(); }
        function onModeChanged() { root.requestPaint(); }
    }

    function drawRoundedBar(ctx, x, y, w, h, r) {
        if (h <= 0.5) return;
        var rad = Math.min(r, w * 0.5, h);
        ctx.beginPath();
        ctx.moveTo(x, y + h);
        ctx.lineTo(x, y + rad);
        ctx.quadraticCurveTo(x, y, x + rad, y);
        ctx.lineTo(x + w - rad, y);
        ctx.quadraticCurveTo(x + w, y, x + w, y + rad);
        ctx.lineTo(x + w, y + h);
        ctx.closePath();
        ctx.fill();
    }

    onPaint: {
        var ctx = getContext("2d");
        ctx.reset();
        ctx.clearRect(0, 0, width, height);
        if (!beforeRun && !afterRun) return;

        var metrics = [
            { label: "tg conv",   b: beforeRun ? beforeRun.tgConv : 0,   a: afterRun ? afterRun.tgConv : 0 },
            { label: "tg struct", b: beforeRun ? beforeRun.tgStruct : 0, a: afterRun ? afterRun.tgStruct : 0 },
            { label: "tg prose",  b: beforeRun ? beforeRun.tgProse : 0,  a: afterRun ? afterRun.tgProse : 0 },
            { label: "pp / 20",   b: beforeRun ? (beforeRun.ppTps / 20.0) : 0, a: afterRun ? (afterRun.ppTps / 20.0) : 0 }
        ];

        var maxVal = 10;
        for (var i = 0; i < metrics.length; ++i) {
            maxVal = Math.max(maxVal, metrics[i].b, metrics[i].a);
        }
        maxVal = maxVal * 1.12;

        var padL = 32, padR = 20, padT = 24, padB = 30;
        var plotW = Math.max(100, width - padL - padR);
        var plotH = Math.max(50, height - padT - padB);
        var groupW = plotW / metrics.length;
        var barW = Math.min(34, Math.max(16, groupW * 0.25));

        // Subtle horizontal gridlines
        ctx.strokeStyle = "#292930";
        ctx.lineWidth = 1;
        for (var step = 1; step <= 3; ++step) {
            var gy = padT + plotH - (plotH * step / 3.0);
            ctx.beginPath();
            ctx.moveTo(padL, gy);
            ctx.lineTo(padL + plotW, gy);
            ctx.stroke();
        }

        // Baseline
        ctx.strokeStyle = "#3F3F4A";
        ctx.lineWidth = 1;
        ctx.beginPath();
        ctx.moveTo(padL, padT + plotH);
        ctx.lineTo(padL + plotW, padT + plotH);
        ctx.stroke();

        ctx.font = "11px sans-serif";
        ctx.textAlign = "center";

        for (var g = 0; g < metrics.length; ++g) {
            var cx = padL + g * groupW + groupW * 0.5;
            var hb = (metrics[g].b / maxVal) * plotH;
            var ha = (metrics[g].a / maxVal) * plotH;

            // Before bar
            ctx.fillStyle = "#60A5FA";
            drawRoundedBar(ctx, cx - barW - 4, padT + plotH - hb, barW, hb, 4);
            ctx.fillStyle = "#A5A5B2";
            ctx.fillText(Math.round(metrics[g].b), cx - barW * 0.5 - 4, padT + plotH - hb - 6);

            // After bar (uses live customizable accent color)
            ctx.fillStyle = String(Theme.accent);
            drawRoundedBar(ctx, cx + 4, padT + plotH - ha, barW, ha, 4);
            ctx.fillStyle = String(Theme.textPrimary);
            ctx.fillText(Math.round(metrics[g].a), cx + barW * 0.5 + 4, padT + plotH - ha - 6);

            // Group label
            ctx.fillStyle = "#A5A5B2";
            ctx.fillText(metrics[g].label, cx, padT + plotH + 18);
        }
    }
}
