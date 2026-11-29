import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ColumnLayout {
    id: empty
    property string title
    property string hint
    property string actionText
    signal action()

    spacing: 10

    Label {
        Layout.alignment: Qt.AlignHCenter
        text: empty.title
        font.pixelSize: 18
        font.bold: true
        color: theme.foreground
        opacity: 0.85
    }

    Label {
        Layout.alignment: Qt.AlignHCenter
        Layout.maximumWidth: 420
        text: empty.hint
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
        color: theme.colors.muted || theme.foreground
        opacity: 0.9
    }

    Button {
        id: actionButton
        Layout.alignment: Qt.AlignHCenter
        Layout.topMargin: 6
        visible: empty.actionText !== ""
        text: empty.actionText
        highlighted: true
        Material.roundedScale: theme.radius
        onClicked: empty.action()
        contentItem: Label {
            text: actionButton.text
            font: actionButton.font
            color: theme.accentForeground
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }
}
