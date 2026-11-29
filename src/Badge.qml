import QtQuick
import QtQuick.Controls

Rectangle {
    id: badge
    property string text
    property color tint: theme.accent
    implicitWidth: label.implicitWidth + 14
    implicitHeight: 20
    radius: Math.min(4, theme.radius)
    color: Qt.rgba(tint.r, tint.g, tint.b, 0.16)

    Label {
        id: label
        anchors.centerIn: parent
        text: badge.text
        color: badge.tint
        font.pixelSize: 10
        font.bold: true
        font.capitalization: Font.AllUppercase
        font.letterSpacing: 0.5
    }
}
