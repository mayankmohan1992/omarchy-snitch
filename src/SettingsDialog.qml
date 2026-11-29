import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Dialog {
    id: settings
    objectName: "settingsDialog"
    modal: true
    focus: true
    padding: 0
    anchors.centerIn: Overlay.overlay
    readonly property var timeouts: [10, 20, 30, 60, 90]

    background: Rectangle {
        color: theme.background
        border.width: 1
        border.color: theme.colors.selection
        radius: theme.radius
    }

    contentItem: Item {
        implicitWidth: 580
        implicitHeight: Math.min(form.implicitHeight + 48, Math.max(320, win.height - 96))

        ScrollView {
            id: scroll
            anchors.fill: parent
            clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            Item {
                width: scroll.availableWidth
                height: form.implicitHeight + 48

                ColumnLayout {
                    id: form
                    anchors.fill: parent
                    anchors.margins: 24
                    spacing: 12

            Label {
                Layout.fillWidth: true
                text: qsTr("Settings")
                font.pixelSize: 20
                font.bold: true
                color: theme.foreground
            }

            Label {
                text: qsTr("INTERCEPTION")
                font.pixelSize: 10
                font.bold: true
                color: theme.colors.muted || theme.foreground
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    Layout.preferredWidth: 8
                    Layout.preferredHeight: 8
                    radius: 4
                    color: backend.connected ? (theme.colors.green || theme.accent)
                                             : backend.listening ? (theme.colors.yellow || theme.accent)
                                                                 : (theme.colors.muted || theme.foreground)
                }

                Label {
                    Layout.fillWidth: true
                    text: backend.connected
                          ? qsTr("opensnitchd is asking this window about new connections.")
                          : backend.listening
                            ? qsTr("Listening for opensnitchd. Start the service if it is not running.")
                            : qsTr("Not intercepting. opensnitchd applies its saved rules without asking.")
                    wrapMode: Text.Wrap
                    font.pixelSize: 12
                    color: theme.foreground
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    text: backend.socketAddress
                    font.family: "monospace"
                    font.pixelSize: 11
                    elide: Text.ElideMiddle
                    color: theme.colors.muted || theme.foreground
                }

                Button {
                    text: backend.listening ? qsTr("Reconnect") : qsTr("Start")
                    flat: true
                    Material.roundedScale: theme.radius
                    onClicked: backend.listening ? backend.reconnect() : backend.start()
                }

                Button {
                    id: stopButton
                    text: qsTr("Stop")
                    visible: backend.listening
                    flat: true
                    Material.roundedScale: theme.radius
                    contentItem: Label {
                        text: stopButton.text
                        font: stopButton.font
                        color: stopButton.hovered ? theme.colors.red : (theme.colors.muted || theme.foreground)
                    }
                    onClicked: backend.stop()
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 0.9)
            }

            Label {
                text: qsTr("PROMPTS")
                font.pixelSize: 10
                font.bold: true
                color: theme.colors.muted || theme.foreground
            }

            GridLayout {
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 12
                rowSpacing: 6

                Label {
                    text: qsTr("Ask before new connections")
                    font.pixelSize: 12
                    color: theme.foreground
                }
                Switch {
                    id: askSwitch
                    Material.accent: theme.accent
                    Material.roundedScale: theme.radius
                    onToggled: backend.promptsEnabled = checked
                }

                Label {
                    Layout.columnSpan: 2
                    Layout.fillWidth: true
                    text: qsTr("When off, unmatched connections are allowed immediately. Saved deny rules still apply.")
                    wrapMode: Text.Wrap
                    font.pixelSize: 10
                    color: theme.colors.muted || theme.foreground
                }

                Label {
                    text: qsTr("When a prompt times out")
                    font.pixelSize: 12
                    color: theme.foreground
                    enabled: askSwitch.checked
                }
                ComboBox {
                    id: actionCombo
                    Layout.fillWidth: true
                    enabled: askSwitch.checked
                    model: [qsTr("Allow the connection"), qsTr("Deny the connection")]
                    Material.roundedScale: theme.radius
                    onActivated: backend.defaultAction = currentIndex === 1 ? "deny" : "allow"
                }

                Label {
                    text: qsTr("Prompt timeout")
                    font.pixelSize: 12
                    color: theme.foreground
                    enabled: askSwitch.checked
                }
                ComboBox {
                    id: timeoutCombo
                    Layout.fillWidth: true
                    enabled: askSwitch.checked
                    model: settings.timeouts.map(function (value) { return qsTr("%1 seconds").arg(value) })
                    Material.roundedScale: theme.radius
                    onActivated: backend.promptTimeout = settings.timeouts[currentIndex]
                }

                Label {
                    text: qsTr("Desktop notification")
                    font.pixelSize: 12
                    color: theme.foreground
                }
                Switch {
                    id: notificationSwitch
                    Material.accent: theme.accent
                    Material.roundedScale: theme.radius
                    onToggled: backend.notificationsEnabled = checked
                }

                Label {
                    text: qsTr("Start at login")
                    font.pixelSize: 12
                    color: theme.foreground
                }
                Switch {
                    id: loginSwitch
                    Material.accent: theme.accent
                    Material.roundedScale: theme.radius
                    onToggled: backend.startAtLogin = checked
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 0.9)
            }

            Label {
                text: qsTr("DAEMON")
                font.pixelSize: 10
                font.bold: true
                color: theme.colors.muted || theme.foreground
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 5

                Repeater {
                    model: [
                        { label: qsTr("Daemon"), value: backend.daemonVersion || "—" },
                        { label: qsTr("Host"), value: backend.daemonName || "—" },
                        { label: qsTr("Default action"), value: backend.daemonConfig.defaultAction || "—" },
                        { label: qsTr("Intercept unknown"), value: backend.daemonConfig.interceptUnknown ? qsTr("Yes") : qsTr("No") },
                        { label: qsTr("Firewall"), value: backend.daemonConfig.firewall || "—" },
                        { label: qsTr("Rules on disk"), value: backend.daemonConfig.rulesPath || "—" }
                    ]
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 12

                        Label {
                            Layout.preferredWidth: 140
                            text: modelData.label
                            font.pixelSize: 11
                            color: theme.colors.muted || theme.foreground
                        }

                        Label {
                            Layout.fillWidth: true
                            text: modelData.value
                            font.pixelSize: 11
                            font.family: "monospace"
                            elide: Text.ElideMiddle
                            color: theme.foreground
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 8

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Settings are kept in ~/.config/snitch.")
                    font.pixelSize: 10
                    color: theme.colors.muted || theme.foreground
                }

                Button {
                    id: closeButton
                    text: qsTr("Close")
                    highlighted: true
                    Material.roundedScale: theme.radius
                    onClicked: settings.close()
                    contentItem: Label {
                        text: closeButton.text
                        font: closeButton.font
                        color: theme.accentForeground
                    }
                }
                    }
                }
            }
        }
    }

    onOpened: {
        actionCombo.currentIndex = backend.defaultAction === "deny" ? 1 : 0
        const index = timeouts.indexOf(backend.promptTimeout)
        timeoutCombo.currentIndex = index >= 0 ? index : 1
        notificationSwitch.checked = backend.notificationsEnabled
        loginSwitch.checked = backend.startAtLogin
        askSwitch.checked = backend.promptsEnabled
    }
}
