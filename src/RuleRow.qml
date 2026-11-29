import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "Style.js" as Style

Rectangle {
    id: row
    property var rule
    property bool selected: false
    signal edit()
    signal remove()
    signal toggle(bool enabled)

    height: 68
    radius: Math.min(4, theme.radius)
    color: selected ? Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 0.8)
                    : hover.hovered ? Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 0.55)
                                    : "transparent"
    border.width: hover.hovered ? 1 : 0
    border.color: Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 0.9)

    HoverHandler { id: hover }

    function actionLabel(action) {
        if (action === "allow")
            return qsTr("Allow")
        if (action === "deny")
            return qsTr("Deny")
        if (action === "reject")
            return qsTr("Reject")
        return action
    }

    function durationLabel(duration) {
        if (duration === "always")
            return qsTr("Always")
        if (duration === "until restart")
            return qsTr("Until restart")
        if (duration === "once")
            return qsTr("Once")
        return duration
    }

    function summary() {
        var parts = []
        if (row.rule.processPath)
            parts.push(qsTr("Process %1").arg(row.rule.processPath))
        if (row.rule.destHost || row.rule.destIp)
            parts.push(qsTr("to %1").arg(row.rule.destHost || row.rule.destIp))
        if (row.rule.destPort)
            parts.push(qsTr("port %1").arg(row.rule.destPort))
        if (row.rule.protocol)
            parts.push(String(row.rule.protocol).toUpperCase())
        if (row.rule.advanced)
            parts.push(qsTr("advanced conditions"))
        return parts.length ? parts.join(" · ") : qsTr("Any connection")
    }

    MouseArea {
        anchors.fill: parent
        onClicked: row.edit()
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 14

        Switch {
            id: enabledSwitch
            Layout.alignment: Qt.AlignVCenter
            checked: row.rule.enabled
            Material.accent: theme.accent
            Material.roundedScale: theme.radius
            onToggled: row.toggle(checked)
            ToolTip.visible: hovered
            ToolTip.text: row.rule.enabled ? qsTr("Disable rule") : qsTr("Enable rule")
        }

        Badge {
            Layout.alignment: Qt.AlignVCenter
            Layout.preferredWidth: Math.max(implicitWidth, 58)
            text: row.actionLabel(row.rule.action)
            tint: Style.actionColor(theme, row.rule.action)
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: 2

            Label {
                Layout.fillWidth: true
                text: row.rule.name
                font.pixelSize: 14
                font.bold: true
                elide: Text.ElideRight
                color: row.rule.enabled ? theme.foreground : (theme.colors.muted || theme.foreground)
            }

            Label {
                Layout.fillWidth: true
                text: row.summary()
                font.pixelSize: 12
                elide: Text.ElideMiddle
                color: theme.colors.muted || theme.foreground
                opacity: 0.95
            }
        }

        Badge {
            Layout.alignment: Qt.AlignVCenter
            text: row.durationLabel(row.rule.duration)
            tint: theme.colors.muted || theme.foreground
        }

        ToolButton {
            id: deleteButton
            Layout.alignment: Qt.AlignVCenter
            text: "\u00d7"
            font.pixelSize: 18
            hoverEnabled: true
            onClicked: row.remove()
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Delete rule")
            contentItem: Label {
                text: deleteButton.text
                font: deleteButton.font
                color: deleteButton.hovered ? (theme.colors.red || theme.foreground) : (theme.colors.muted || theme.foreground)
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }
    }
}
