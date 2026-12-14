import DFDX047
import QtQuick

Item {
    id: root
    property string name: ""
    property int size: Theme.iconSm
    property color color: Theme.textPrimary

    implicitWidth: size
    implicitHeight: size
    width: size
    height: size

    function hexColor(c) {
        var s = String(c);
        if (s.startsWith("#")) s = s.slice(1);
        // Strip alpha prefix if Qt returns #aarrggbb
        if (s.length === 8) s = s.slice(2);
        return s.length === 6 ? s : "f0f0f4";
    }

    Image {
        anchors.fill: parent
        source: root.name.length > 0 ? ("image://icon/" + root.name + "/" + root.hexColor(root.color)) : ""
        sourceSize.width: Math.max(16, Math.round(root.size * 2))
        sourceSize.height: Math.max(16, Math.round(root.size * 2))
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: false
        asynchronous: false
    }
}
