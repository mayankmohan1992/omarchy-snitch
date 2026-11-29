import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: card
    property string label
    property string value
    property color tint: theme.foreground

    implicitHeight: 64
    radius: Math.min(4, theme.radius)
    color: Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 0.35)
    border.width: 1
    border.color: Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 0.7)

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 0

        Label {
            text: card.value
            font.pixelSize: 20
            font.bold: true
            color: card.tint
        }

        Label {
            text: card.label
            font.pixelSize: 10
            font.capitalization: Font.AllUppercase
            font.letterSpacing: 0.4
            elide: Text.ElideRight
            color: theme.colors.muted || theme.foreground
        }
    }
}
