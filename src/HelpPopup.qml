import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: help
    objectName: "help"
    anchors.centerIn: Overlay.overlay
    modal: true
    focus: true
    padding: 24

    background: Rectangle {
        color: theme.background
        border.width: 1
        border.color: theme.colors.selection
        radius: theme.radius
    }

    ColumnLayout {
        spacing: 10

        Label {
            text: qsTr("Keyboard")
            font.pixelSize: 18
            font.bold: true
            color: theme.foreground
        }

        Repeater {
            model: [
                { keys: "1  2  3", action: qsTr("Rules, Connections, Alerts") },
                { keys: "N", action: qsTr("New rule") },
                { keys: "Up  Down", action: qsTr("Move through the list") },
                { keys: "Enter", action: qsTr("Open the selected rule or connection") },
                { keys: "/", action: qsTr("Search") },
                { keys: "Ctrl + ,", action: qsTr("Settings") },
                { keys: "A", action: qsTr("Allow the connection") },
                { keys: "D", action: qsTr("Deny the connection") },
                { keys: "Shift + A", action: qsTr("Always allow this app") },
                { keys: "Shift + D", action: qsTr("Always deny this app") },
                { keys: "Enter", action: qsTr("Allow once") },
                { keys: "Esc", action: qsTr("Deny once, or close what is open") },
                { keys: "Ctrl + W", action: qsTr("Hide the window, keep intercepting") },
                { keys: "Q", action: qsTr("Quit") },
                { keys: "?", action: qsTr("Show or hide this list") }
            ]
            delegate: RowLayout {
                required property var modelData
                spacing: 24

                Label {
                    Layout.preferredWidth: 90
                    text: modelData.keys
                    color: theme.accent
                    font.bold: true
                    font.pixelSize: 12
                }
                Label {
                    text: modelData.action
                    color: theme.foreground
                    font.pixelSize: 12
                }
            }
        }
    }
}
