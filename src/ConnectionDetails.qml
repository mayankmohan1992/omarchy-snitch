import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "Style.js" as Style

Dialog {
    id: details
    objectName: "connectionDetails"
    modal: true
    focus: true
    padding: 0
    anchors.centerIn: Overlay.overlay
    property var connection: ({})

    signal createRule(var connection)

    function verdict(action) {
        if (action === "allow")
            return qsTr("Allowed")
        if (action === "deny")
            return qsTr("Blocked")
        if (action === "reject")
            return qsTr("Rejected")
        return qsTr("Ignored")
    }

    function openFor(event) {
        connection = event
        open()
    }

    background: Rectangle {
        color: theme.background
        border.width: 1
        border.color: theme.colors.selection
        radius: theme.radius
    }

    contentItem: Item {
        implicitWidth: 620
        implicitHeight: form.implicitHeight + 48

        ColumnLayout {
            id: form
            anchors.fill: parent
            anchors.margins: 24
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Label {
                    Layout.fillWidth: true
                    text: details.connection.process || qsTr("Connection")
                    font.pixelSize: 20
                    font.bold: true
                    elide: Text.ElideRight
                    color: theme.foreground
                }

                Badge {
                    text: details.verdict(details.connection.action)
                    tint: Style.actionColor(theme, details.connection.action)
                }
            }

            Label {
                Layout.fillWidth: true
                text: details.connection.path || qsTr("Unknown path")
                font.family: "monospace"
                font.pixelSize: 12
                elide: Text.ElideMiddle
                color: theme.colors.muted || theme.foreground
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: [
                        { label: qsTr("DESTINATION"), value: (details.connection.dst || "?") + ":" + details.connection.dstPort + "  " + details.connection.protocol },
                        { label: qsTr("SOURCE"), value: (details.connection.src || "?") + ":" + details.connection.srcPort },
                        { label: qsTr("PROCESS ID"), value: String(details.connection.pid) + "  ·  " + qsTr("UID %1").arg(String(details.connection.uid)) },
                        { label: qsTr("WORKING DIRECTORY"), value: details.connection.cwd || "—" },
                        { label: qsTr("MATCHED RULE"), value: details.connection.rule || qsTr("No rule matched") }
                    ]
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 12

                        Label {
                            Layout.preferredWidth: 140
                            text: modelData.label
                            font.pixelSize: 10
                            font.bold: true
                            color: theme.colors.muted || theme.foreground
                        }

                        Label {
                            Layout.fillWidth: true
                            text: modelData.value
                            font.pixelSize: 12
                            elide: Text.ElideMiddle
                            color: theme.foreground
                        }
                    }
                }
            }

            Label {
                text: qsTr("COMMAND LINE")
                font.pixelSize: 10
                font.bold: true
                color: theme.colors.muted || theme.foreground
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: Math.min(command.implicitHeight + 16, 96)
                radius: Math.min(4, theme.radius)
                color: Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 0.4)

                Label {
                    id: command
                    anchors.fill: parent
                    anchors.margins: 8
                    text: details.connection.cmdline || "—"
                    font.family: "monospace"
                    font.pixelSize: 11
                    wrapMode: Text.WrapAnywhere
                    clip: true
                    color: theme.foreground
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4

                Button {
                    id: createButton
                    text: qsTr("Create rule from this connection")
                    highlighted: true
                    Material.roundedScale: theme.radius
                    onClicked: {
                        details.close()
                        details.createRule(details.connection)
                    }
                    contentItem: Label {
                        text: createButton.text
                        font: createButton.font
                        color: theme.accentForeground
                    }
                }

                Item { Layout.fillWidth: true }

                Button {
                    id: closeButton
                    text: qsTr("Close")
                    flat: true
                    Material.roundedScale: theme.radius
                    onClicked: details.close()
                }
            }
        }
    }
}
