import QtQuick

WheelHandler {
    id: handler
    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
    property var flickable: parent
    property real stepPx: 145
    property real targetY: 0
    property bool tracking: false

    property NumberAnimation _anim: NumberAnimation {
        target: handler.flickable
        property: "contentY"
        duration: 85
        easing.type: Easing.OutQuad
        onFinished: handler.tracking = false
    }

    onWheel: function(event) {
        if (!flickable || flickable.contentHeight <= flickable.height) {
            event.accepted = false;
            return;
        }
        var minY = flickable.originY;
        var maxY = Math.max(minY, minY + flickable.contentHeight - flickable.height);
        var dy = (event.pixelDelta.y !== 0)
            ? (event.pixelDelta.y * 1.5)
            : ((event.angleDelta.y / 120.0) * stepPx);

        if (dy === 0) {
            event.accepted = false;
            return;
        }

        var baseY = (_anim.running && tracking) ? targetY : flickable.contentY;
        targetY = Math.max(minY, Math.min(maxY, baseY - dy));
        tracking = true;
        _anim.stop();
        _anim.from = flickable.contentY;
        _anim.to = targetY;
        _anim.start();
        event.accepted = true;
    }
}
