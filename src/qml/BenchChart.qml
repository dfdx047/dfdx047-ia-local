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

    onPaint: {
        var ctx = getContext("2d");
        ctx.reset();
        ctx.clearRect(0, 0, width, height);
        if (!beforeRun && !afterRun) return;

        var metrics = [
            { label: "tg conv",   b: beforeRun ? beforeRun.tgConv : 0,   a: afterRun ? afterRun.tgConv : 0,   unit: "t/s" },
            { label: "tg struct", b: beforeRun ? beforeRun.tgStruct : 0, a: afterRun ? afterRun.tgStruct : 0, unit: "t/s" },
            { label: "tg prose",  b: beforeRun ? beforeRun.tgProse : 0,  a: afterRun ? afterRun.tgProse : 0,  unit: "t/s" },
            { label: "pp / 20",   b: beforeRun ? (beforeRun.ppTps / 20.0) : 0, a: afterRun ? (afterRun.ppTps / 20.0) : 0, unit: "x20" }
        ];

        var maxVal = 10;
        for (var i = 0; i < metrics.length; ++i) {
            maxVal = Math.max(maxVal, metrics[i].b, metrics[i].a);
        }

        var padL = 40, padR = 20, padT = 26, padB = 34;
        var plotW = Math.max(100, width - padL - padR);
        var plotH = Math.max(60, height - padT - padB);
        var groupW = plotW / metrics.length;
        var barW = Math.min(34, groupW * 0.28);

        // Baseline
        ctx.strokeStyle = "#2E2E35";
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
            ctx.fillRect(cx - barW - 3, padT + plotH - hb, barW, hb);
            ctx.fillStyle = "#A1A1AA";
            ctx.fillText(Math.round(metrics[g].b), cx - barW * 0.5 - 3, padT + plotH - hb - 5);

            // After bar
            ctx.fillStyle = "#D97757";
            ctx.fillRect(cx + 3, padT + plotH - ha, barW, ha);
            ctx.fillStyle = "#ECECF1";
            ctx.fillText(Math.round(metrics[g].a), cx + barW * 0.5 + 3, padT + plotH - ha - 5);

            // Group label
            ctx.fillStyle = "#A1A1AA";
            ctx.fillText(metrics[g].label, cx, padT + plotH + 18);
        }
    }
}
