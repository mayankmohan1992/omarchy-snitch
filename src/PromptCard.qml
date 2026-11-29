import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "Style.js" as Style

Rectangle {
    id: card
    property bool rightToLeft: false
    signal allowOnce()
    signal denyOnce()
    signal allowAlways()
    signal denyAlways()

    readonly property var connection: backend.prompt
    readonly property bool allow: backend.defaultAction === "allow"

    implicitHeight: layout.implicitHeight + 44
    radius: theme.radius
    color: theme.background
    border.width: 1
    border.color: Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 1)

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 3
        radius: parent.radius
        color: theme.accent
        visible: theme.radius > 0
    }

    ColumnLayout {
        id: layout
        anchors.fill: parent
        anchors.margins: 22
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Badge {
                text: qsTr("New connection")
                tint: theme.accent
            }

            Item { Layout.fillWidth: true }

            Label {
                text: backend.promptSeconds > 0
                      ? (card.allow ? qsTr("Allowing in %1s").arg(backend.promptSeconds)
                                    : qsTr("Denying in %1s").arg(backend.promptSeconds))
                      : qsTr("Waiting for you")
                font.pixelSize: 12
                color: theme.colors.muted || theme.foreground
            }
        }

        Label {
            Layout.fillWidth: true
            text: card.connection.process || qsTr("Unknown process")
            font.pixelSize: 24
            font.bold: true
            elide: Text.ElideRight
            color: theme.foreground
        }

        Label {
            Layout.fillWidth: true
            text: card.connection.path || card.connection.cmdline || ""
            font.pixelSize: 12
            font.family: "monospace"
            elide: Text.ElideMiddle
            color: theme.colors.muted || theme.foreground
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: destination.implicitHeight + 20
            radius: Math.min(4, theme.radius)
            color: Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 0.45)

            RowLayout {
                id: destination
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                spacing: 10

                Label {
                    text: card.rightToLeft ? "\u2190" : "\u2192"
                    font.pixelSize: 18
                    color: theme.accent
                }

                Label {
                    Layout.fillWidth: true
                    text: (Style.host(card.connection) || qsTr("unknown host")) + ":" + card.connection.dstPort
                    font.pixelSize: 16
                    font.family: "monospace"
                    elide: Text.ElideRight
                    color: theme.foreground
                }

                Badge {
                    text: card.connection.protocol || qsTr("tcp")
                    tint: theme.accent
                }
            }
        }

        Label {
            Layout.fillWidth: true
            text: qsTr("PID %1  ·  UID %2  ·  %3").arg(String(card.connection.pid)).arg(String(card.connection.uid))
                  .arg(card.connection.cwd || qsTr("no working directory"))
            font.pixelSize: 11
            elide: Text.ElideRight
            color: theme.colors.muted || theme.foreground
        }

        Label {
            Layout.fillWidth: true
            visible: (card.connection.cmdline || "") !== ""
            text: card.connection.cmdline || ""
            font.pixelSize: 11
            font.family: "monospace"
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
            color: theme.colors.muted || theme.foreground
        }

        Label {
            Layout.fillWidth: true
            visible: !!card.connection.checksums && Object.keys(card.connection.checksums).length > 0
            text: {
                if (!card.connection.checksums)
                    return ""
                var keys = Object.keys(card.connection.checksums)
                return qsTr("Checksums: %1").arg(keys.map(function (key) {
                    return key.toUpperCase() + " " + card.connection.checksums[key]
                }).join("  ·  "))
            }
            font.pixelSize: 10
            font.family: "monospace"
            elide: Text.ElideMiddle
            color: theme.colors.muted || theme.foreground
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 6
            spacing: 10

            Button {
                id: denyButton
                objectName: "promptDeny"
                focusPolicy: Qt.NoFocus
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                text: qsTr("Deny once (Esc)")
                flat: false
                Material.roundedScale: theme.radius
                background: Rectangle {
                    radius: Math.min(4, theme.radius)
                    color: denyButton.hovered ? Qt.rgba(theme.colors.red.r, theme.colors.red.g, theme.colors.red.b, 0.18)
                                          : "transparent"
                    border.width: 1
                    border.color: theme.colors.red || theme.foreground
                }
                contentItem: Label {
                    text: denyButton.text
                    font: denyButton.font
                    color: theme.colors.red || theme.foreground
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: card.denyOnce()
            }

            Button {
                id: allowButton
                objectName: "promptAllow"
                focusPolicy: Qt.NoFocus
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                text: qsTr("Allow once (Enter)")
                highlighted: true
                Material.roundedScale: theme.radius
                onClicked: card.allowOnce()
                contentItem: Label {
                    text: allowButton.text
                    font: allowButton.font
                    color: theme.accentForeground
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Label {
                Layout.fillWidth: true
                text: qsTr("Remember this app")
                font.pixelSize: 11
                color: theme.colors.muted || theme.foreground
            }

            Button {
                id: denyAlwaysButton
                objectName: "promptDenyAlways"
                focusPolicy: Qt.NoFocus
                text: qsTr("Deny always")
                flat: true
                Material.roundedScale: theme.radius
                contentItem: Label {
                    text: denyAlwaysButton.text
                    font: denyAlwaysButton.font
                    color: denyAlwaysButton.hovered ? theme.colors.red : (theme.colors.muted || theme.foreground)
                }
                onClicked: card.denyAlways()
            }

            Button {
                id: allowAlwaysButton
                objectName: "promptAllowAlways"
                focusPolicy: Qt.NoFocus
                text: qsTr("Allow always")
                flat: true
                Material.roundedScale: theme.radius
                contentItem: Label {
                    text: allowAlwaysButton.text
                    font: allowAlwaysButton.font
                    color: allowAlwaysButton.hovered ? theme.accent : (theme.colors.muted || theme.foreground)
                }
                onClicked: card.allowAlways()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 2
            Layout.topMargin: 2
            color: Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 0.8)

            Rectangle {
                anchors.right: card.rightToLeft ? parent.right : undefined
                width: backend.promptTimeout > 0
                       ? parent.width * Math.max(0, backend.promptSeconds) / backend.promptTimeout
                       : 0
                height: parent.height
                color: card.allow ? theme.colors.green || theme.accent : theme.colors.red || theme.foreground
                Behavior on width { NumberAnimation { duration: 250 } }
            }
        }
    }
}
