import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: tab
    property string label
    property int count: 0
    property bool current: false
    signal clicked()

    implicitWidth: content.implicitWidth + 32
    implicitHeight: 44

    RowLayout {
        id: content
        anchors.centerIn: parent
        spacing: 8

        Label {
            text: tab.label
            font.pixelSize: 14
            font.bold: tab.current
            color: tab.current ? theme.foreground : (tabMouse.containsMouse ? theme.foreground : theme.colors.muted || theme.foreground)
            opacity: tab.current ? 1 : 0.8
        }

        Label {
            visible: tab.count > 0
            text: tab.count
            font.pixelSize: 11
            color: tab.current ? theme.accent : theme.colors.muted || theme.foreground
            opacity: 0.9
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 2
        color: tab.current ? theme.accent : "transparent"
    }

    MouseArea {
        id: tabMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: tab.clicked()
    }
}
