import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Style.js" as Style

Rectangle {
    id: row
    property var event
    property bool selected: false
    signal details()

    height: 58
    radius: Math.min(4, theme.radius)
    color: hover.hovered ? Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 0.5)
                         : "transparent"

    HoverHandler { id: hover }

    function verdict(action) {
        if (action === "allow")
            return qsTr("Allowed")
        if (action === "deny")
            return qsTr("Blocked")
        if (action === "reject")
            return qsTr("Rejected")
        return qsTr("Ignored")
    }

    MouseArea {
        anchors.fill: parent
        onClicked: row.details()
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        spacing: 14

        Label {
            Layout.preferredWidth: 62
            text: Style.shortTime(row.event.time)
            font.pixelSize: 12
            font.family: "monospace"
            color: theme.colors.muted || theme.foreground
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 1

            Label {
                Layout.fillWidth: true
                text: row.event.process || qsTr("Unknown process")
                font.pixelSize: 13
                font.bold: true
                elide: Text.ElideRight
                color: theme.foreground
            }

            Label {
                Layout.fillWidth: true
                text: row.event.path || row.event.cmdline
                font.pixelSize: 11
                font.family: "monospace"
                elide: Text.ElideMiddle
                color: theme.colors.muted || theme.foreground
            }
        }

        ColumnLayout {
            Layout.preferredWidth: 230
            spacing: 1

            Label {
                Layout.fillWidth: true
                text: (row.event.dst || "?") + ":" + row.event.dstPort
                font.pixelSize: 13
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignRight
                color: theme.foreground
            }

            Label {
                Layout.fillWidth: true
                text: row.event.rule || qsTr("No rule")
                font.pixelSize: 11
                elide: Text.ElideMiddle
                horizontalAlignment: Text.AlignRight
                color: theme.colors.muted || theme.foreground
            }
        }

        Label {
            Layout.preferredWidth: 46
            text: row.event.protocol
            font.pixelSize: 11
            horizontalAlignment: Text.AlignHCenter
            color: theme.colors.muted || theme.foreground
        }

        Badge {
            Layout.preferredWidth: 82
            text: row.verdict(row.event.action)
            tint: Style.actionColor(theme, row.event.action)
        }
    }
}
