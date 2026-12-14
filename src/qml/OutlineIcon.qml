import QtQuick

Image {
    id: icon
    property string name: ""
    property int size: 16

    width: size
    height: size
    source: name.length > 0 ? ("qrc:/dfdx047/icons/ui/" + name + ".svg") : ""
    sourceSize.width: size * 2
    sourceSize.height: size * 2
    fillMode: Image.PreserveAspectFit
    smooth: true
    asynchronous: false
}
