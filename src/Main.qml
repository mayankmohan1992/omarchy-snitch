import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "Style.js" as Style

ApplicationWindow {
    id: win
    width: 1120
    height: 760
    minimumWidth: 860
    minimumHeight: 560
    visible: true
    title: qsTr("Snitch")
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    property int tab: 0
    readonly property bool textEntry: search.activeFocus || ruleEditor.opened || details.opened
                                      || settingsDialog.opened || deleteDialog.opened || quitDialog.opened
    readonly property bool typing: textEntry || backend.promptActive

    readonly property var filteredRules: {
        var query = search.text.trim().toLowerCase()
        var all = backend.rules
        if (query === "")
            return all
        return all.filter(function (rule) {
            return [rule.name, rule.description, rule.processPath, rule.destHost, rule.destIp,
                    rule.protocol, rule.action].join(" ").toLowerCase().indexOf(query) >= 0
        })
    }

    readonly property var filteredEvents: {
        var query = search.text.trim().toLowerCase()
        var all = backend.events
        if (query === "")
            return all
        return all.filter(function (event) {
            return [event.process, event.path, event.dst, event.dstIp, event.rule,
                    event.protocol, event.action].join(" ").toLowerCase().indexOf(query) >= 0
        })
    }

    readonly property var filteredAlerts: {
        var query = search.text.trim().toLowerCase()
        var all = backend.alerts
        if (query === "")
            return all
        return all.filter(function (alert) {
            return [alert.text, alert.process, alert.dst].join(" ").toLowerCase().indexOf(query) >= 0
        })
    }

    function statusText() {
        if (backend.connected)
            return qsTr("Connected")
        if (backend.listening)
            return qsTr("Waiting")
        return qsTr("Off")
    }

    function quit() {
        // Snitch is a management window, not a resident daemon.  Closing it
        // must end the UI only; opensnitchd keeps running with its rules.
        Qt.quit()
    }

    function currentList() {
        return win.tab === 0 ? rulesList : win.tab === 1 ? eventsList : alertsList
    }

    function moveSelection(delta) {
        var list = win.currentList()
        if (list.count === 0)
            return
        list.currentIndex = Math.max(0, Math.min(list.count - 1, list.currentIndex + delta))
    }

    function openSelection() {
        if (win.tab === 0 && rulesList.currentIndex >= 0 && rulesList.currentIndex < win.filteredRules.length)
            ruleEditor.openFor(win.filteredRules[rulesList.currentIndex])
        else if (win.tab === 1 && eventsList.currentIndex >= 0 && eventsList.currentIndex < win.filteredEvents.length)
            details.openFor(win.filteredEvents[eventsList.currentIndex])
    }

    Shortcut { sequence: "?"; enabled: !win.textEntry && !backend.promptActive; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; enabled: !win.typing && !help.opened; onActivated: win.quit() }
    Shortcut { sequence: "1"; enabled: !win.typing; onActivated: win.tab = 0 }
    Shortcut { sequence: "2"; enabled: !win.typing; onActivated: win.tab = 1 }
    Shortcut { sequence: "3"; enabled: !win.typing; onActivated: win.tab = 2 }
    Shortcut { sequence: "N"; enabled: !win.typing; onActivated: ruleEditor.openNew(null) }
    Shortcut { sequence: "Down"; enabled: !win.typing; onActivated: win.moveSelection(1) }
    Shortcut { sequence: "Up"; enabled: !win.typing; onActivated: win.moveSelection(-1) }
    Shortcut { sequence: "Return"; enabled: !win.typing; onActivated: win.openSelection() }
    Shortcut { sequence: "/"; enabled: !win.typing; onActivated: { search.forceActiveFocus(); search.selectAll() } }
    Shortcut { sequence: "Ctrl+,"; enabled: !win.typing; onActivated: settingsDialog.open() }
    Shortcut { sequence: "Ctrl+W"; enabled: !win.textEntry && !backend.promptActive; onActivated: win.close() }

    // The prompt owns the keyboard while it is up; a typed A must not both
    // answer it and land in a dialog behind it.
    Shortcut { sequence: "Return"; enabled: backend.promptActive && !win.textEntry; onActivated: backend.answerPrompt("allow", "once") }
    Shortcut { sequence: "Escape"; enabled: backend.promptActive && !win.textEntry; onActivated: backend.answerPrompt("deny", "once") }
    Shortcut { sequence: "A"; enabled: backend.promptActive && !win.textEntry; onActivated: backend.answerPrompt("allow", "once") }
    Shortcut { sequence: "D"; enabled: backend.promptActive && !win.textEntry; onActivated: backend.answerPrompt("deny", "once") }
    Shortcut { sequence: "Shift+A"; enabled: backend.promptActive && !win.textEntry; onActivated: backend.answerPrompt("allow", "always") }
    Shortcut { sequence: "Shift+D"; enabled: backend.promptActive && !win.textEntry; onActivated: backend.answerPrompt("deny", "always") }

    onClosing: function (close) {
        // Closing the window quits Snitch.  opensnitchd is a separate system
        // service and keeps enforcing its rules without the UI.
        close.accepted = true
        backend.stop()
        Qt.quit()
    }

    Connections {
        target: backend
        function onPromptShown() {
            search.focus = false
            if (help.opened)
                help.close()
            win.show()
            win.raise()
            win.requestActivate()
            if (!win.active)
                backend.notifyPrompt()
        }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 64
                color: theme.colors.dark_background || theme.background
                border.width: 0

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 0.9)
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 20
                    spacing: 12

                    Image {
                        source: "qrc:/snitch.svg"
                        sourceSize.width: 26
                        sourceSize.height: 26
                        Layout.alignment: Qt.AlignVCenter
                    }

                    ColumnLayout {
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 0

                        Label {
                            text: qsTr("Snitch")
                            font.pixelSize: 17
                            font.bold: true
                            color: theme.foreground
                        }
                        Label {
                            text: qsTr("Application firewall")
                            font.pixelSize: 10
                            color: theme.colors.muted || theme.foreground
                        }
                    }

                    Badge {
                        visible: backend.demo
                        text: "Demo"
                        tint: theme.accent
                        Layout.alignment: Qt.AlignVCenter
                    }

                    Badge {
                        visible: backend.connected && !backend.promptsEnabled
                        text: qsTr("Auto-allow")
                        tint: theme.colors.yellow || theme.accent
                        Layout.alignment: Qt.AlignVCenter
                    }

                    Rectangle {
                        Layout.preferredWidth: 8
                        Layout.preferredHeight: 8
                        radius: 4
                        color: backend.connected ? (theme.colors.green || theme.accent)
                                                 : backend.listening ? (theme.colors.yellow || theme.accent)
                                                                     : (theme.colors.muted || theme.foreground)
                        Layout.alignment: Qt.AlignVCenter
                    }

                    Label {
                        text: win.statusText()
                        font.pixelSize: 12
                        color: theme.foreground
                        opacity: 0.85
                        Layout.alignment: Qt.AlignVCenter
                        ToolTip.visible: statusMouse.containsMouse
                        ToolTip.text: backend.connected
                                      ? qsTr("%1 is connected to %2").arg(backend.daemonName || qsTr("opensnitchd")).arg(backend.socketAddress)
                                      : backend.listening
                                        ? qsTr("Listening on %1").arg(backend.socketAddress)
                                        : qsTr("Not intercepting")

                        MouseArea {
                            id: statusMouse
                            anchors.fill: parent
                            hoverEnabled: true
                        }
                    }

                    Item { Layout.fillWidth: true }

                    TextField {
                        id: search
                        objectName: "search"
                        Layout.preferredWidth: 240
                        Layout.maximumWidth: 300
                        Layout.minimumWidth: 140
                        placeholderText: qsTr("Search")
                        selectByMouse: true
                        horizontalAlignment: win.rightToLeft ? Text.AlignRight : Text.AlignLeft
                        Material.roundedScale: theme.radius
                        onAccepted: focus = false
                    }

                    Switch {
                        id: interceptSwitch
                        text: qsTr("Intercept")
                        checked: backend.listening
                        Material.accent: theme.accent
                        Material.roundedScale: theme.radius
                        font.pixelSize: 12
                        onToggled: {
                            if (checked && !backend.listening)
                                backend.start()
                            else if (!checked && backend.listening)
                                backend.stop()
                        }
                        ToolTip.visible: hovered
                        ToolTip.text: checked ? qsTr("Stop asking about new connections") : qsTr("Ask about new connections")
                    }

                    Button {
                        text: qsTr("Settings")
                        flat: true
                        Material.roundedScale: theme.radius
                        onClicked: settingsDialog.open()
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                spacing: 0

                Item { Layout.preferredWidth: 12 }
                TabItem {
                    objectName: "rulesTab"
                    label: qsTr("Rules")
                    count: backend.ruleCount
                    current: win.tab === 0
                    onClicked: win.tab = 0
                }
                TabItem {
                    objectName: "connectionsTab"
                    label: qsTr("Connections")
                    count: backend.eventCount
                    current: win.tab === 1
                    onClicked: win.tab = 1
                }
                TabItem {
                    objectName: "alertsTab"
                    label: qsTr("Alerts")
                    count: backend.alertCount
                    current: win.tab === 2
                    onClicked: win.tab = 2
                }
                Item { Layout.fillWidth: true }

                Label {
                    Layout.rightMargin: 20
                    text: backend.streamOpen ? qsTr("Live") : ""
                    font.pixelSize: 10
                    font.capitalization: Font.AllUppercase
                    font.letterSpacing: 0.6
                    color: theme.colors.muted || theme.foreground
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 0.6)
            }

            Rectangle {
                Layout.fillWidth: true
                visible: backend.lastError !== ""
                Layout.preferredHeight: 38
                color: Qt.rgba(theme.colors.red.r, theme.colors.red.g, theme.colors.red.b, 0.14)

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 12
                    spacing: 10

                    Label {
                        Layout.fillWidth: true
                        text: backend.lastError
                        font.pixelSize: 12
                        elide: Text.ElideRight
                        color: theme.colors.red || theme.foreground
                    }

                    ToolButton {
                        text: "\u00d7"
                        font.pixelSize: 16
                        onClicked: backend.dismissError()
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                visible: backend.protocolWarning !== ""
                Layout.preferredHeight: 48
                color: Qt.rgba(theme.colors.yellow.r, theme.colors.yellow.g, theme.colors.yellow.b, 0.14)

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 20
                    spacing: 10

                    Label {
                        Layout.fillWidth: true
                        text: backend.protocolWarning
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        font.pixelSize: 11
                        color: theme.colors.yellow || theme.colors.orange || theme.accent
                    }
                }
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: win.tab

                // Rules
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 20
                        spacing: 12

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1

                                Label {
                                    text: qsTr("Rules")
                                    font.pixelSize: 20
                                    font.bold: true
                                    color: theme.foreground
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("A match is decided before the connection leaves the machine. Rules marked Always are written to /etc/opensnitchd/rules.")
                                    font.pixelSize: 11
                                    wrapMode: Text.Wrap
                                    color: theme.colors.muted || theme.foreground
                                }
                            }

                            Button {
                                id: newRuleButton
                                objectName: "newRule"
                                text: qsTr("New rule")
                                highlighted: true
                                Material.roundedScale: theme.radius
                                onClicked: ruleEditor.openNew(null)
                                contentItem: Label {
                                    text: newRuleButton.text
                                    font: newRuleButton.font
                                    color: theme.accentForeground
                                }
                            }
                        }

                        ListView {
                            id: rulesList
                            objectName: "rulesList"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            spacing: 2
                            boundsBehavior: Flickable.StopAtBounds
                            model: win.filteredRules
                            delegate: RuleRow {
                                width: ListView.view.width
                                rule: modelData
                                selected: ListView.isCurrentItem
                                onEdit: ruleEditor.openFor(modelData)
                                onRemove: deleteDialog.openFor(modelData)
                                onToggle: function (enabled) { backend.setRuleEnabled(modelData.name, enabled) }
                            }

                            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                        }

                    }

                    EmptyState {
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 80, 460)
                        visible: win.filteredRules.length === 0
                        title: search.text.trim() !== "" ? qsTr("No rules match") : qsTr("No rules yet")
                        hint: search.text.trim() !== ""
                              ? qsTr("Clear the search, or write a new rule for this.")
                              : qsTr("Rules you create from a connection, or here, show up in this list. Press N to write one.")
                        actionText: qsTr("New rule")
                        onAction: ruleEditor.openNew(null)
                    }
                }

                // Connections
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 20
                        spacing: 12

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 1

                                Label {
                                    text: qsTr("Connections")
                                    font.pixelSize: 20
                                    font.bold: true
                                    color: theme.foreground
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("What opensnitchd saw while this window was listening. Click one for its full command line.")
                                    font.pixelSize: 11
                                    wrapMode: Text.Wrap
                                    color: theme.colors.muted || theme.foreground
                                }
                            }

                            Button {
                                text: qsTr("Clear")
                                flat: true
                                enabled: backend.eventCount > 0
                                Material.roundedScale: theme.radius
                                onClicked: backend.clearEvents()
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            StatCard {
                                Layout.fillWidth: true
                                label: qsTr("Connections")
                                value: Style.number(backend.stats.connections)
                                tint: theme.foreground
                            }
                            StatCard {
                                Layout.fillWidth: true
                                label: qsTr("Accepted")
                                value: Style.number(backend.stats.accepted)
                                tint: theme.colors.green || theme.accent
                            }
                            StatCard {
                                Layout.fillWidth: true
                                label: qsTr("Dropped")
                                value: Style.number(backend.stats.dropped)
                                tint: theme.colors.red || theme.foreground
                            }
                            StatCard {
                                Layout.fillWidth: true
                                label: qsTr("Ignored")
                                value: Style.number(backend.stats.ignored)
                                tint: theme.colors.muted || theme.foreground
                            }
                            StatCard {
                                Layout.fillWidth: true
                                label: qsTr("Daemon uptime")
                                value: Style.uptime(backend.stats.uptime)
                                tint: theme.foreground
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 10
                            Layout.rightMargin: 10
                            spacing: 14

                            Label {
                                Layout.preferredWidth: 62
                                text: qsTr("TIME")
                                font.pixelSize: 9
                                font.bold: true
                                font.letterSpacing: 0.5
                                color: theme.colors.muted || theme.foreground
                            }
                            Label {
                                Layout.fillWidth: true
                                text: qsTr("PROCESS")
                                font.pixelSize: 9
                                font.bold: true
                                font.letterSpacing: 0.5
                                color: theme.colors.muted || theme.foreground
                            }
                            Label {
                                Layout.preferredWidth: 230
                                text: qsTr("DESTINATION")
                                font.pixelSize: 9
                                font.bold: true
                                font.letterSpacing: 0.5
                                horizontalAlignment: Text.AlignRight
                                color: theme.colors.muted || theme.foreground
                            }
                            Label {
                                Layout.preferredWidth: 46
                                text: qsTr("PROTO")
                                font.pixelSize: 9
                                font.bold: true
                                font.letterSpacing: 0.5
                                horizontalAlignment: Text.AlignHCenter
                                color: theme.colors.muted || theme.foreground
                            }
                            Label {
                                Layout.preferredWidth: 82
                                text: qsTr("VERDICT")
                                font.pixelSize: 9
                                font.bold: true
                                font.letterSpacing: 0.5
                                color: theme.colors.muted || theme.foreground
                            }
                        }

                        ListView {
                            id: eventsList
                            objectName: "eventsList"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            spacing: 2
                            boundsBehavior: Flickable.StopAtBounds
                            model: win.filteredEvents
                            delegate: EventRow {
                                width: ListView.view.width
                                event: modelData
                                selected: ListView.isCurrentItem
                                onDetails: details.openFor(modelData)
                            }

                            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                        }

                    }

                    EmptyState {
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 80, 460)
                        visible: win.filteredEvents.length === 0
                        title: backend.connected ? qsTr("Nothing yet") : qsTr("Waiting for opensnitchd")
                        hint: backend.connected
                              ? qsTr("Connections show up here as they happen. Apps already allowed by a rule are logged once, not on every packet.")
                              : qsTr("Turn Intercept on, and start opensnitchd, to watch connections.")
                        actionText: ""
                    }
                }

                // Alerts
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 20
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1

                            Label {
                                text: qsTr("Alerts")
                                font.pixelSize: 20
                                font.bold: true
                                color: theme.foreground
                            }
                            Label {
                                Layout.fillWidth: true
                                text: qsTr("Warnings and events opensnitchd posts to the UI, such as a kernel it could not load or a rule that matched.")
                                font.pixelSize: 11
                                wrapMode: Text.Wrap
                                color: theme.colors.muted || theme.foreground
                            }
                        }

                        ListView {
                            id: alertsList
                            objectName: "alertsList"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            spacing: 2
                            boundsBehavior: Flickable.StopAtBounds
                            model: win.filteredAlerts

                            delegate: Rectangle {
                                required property var modelData
                                required property int index
                                width: ListView.view.width
                                height: Math.max(56, alertRow.implicitHeight + 16)
                                radius: Math.min(4, theme.radius)
                                color: ListView.isCurrentItem ? Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 0.8)
                                                              : index % 2 === 0 ? Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 0.22)
                                                                                : "transparent"

                                RowLayout {
                                    id: alertRow
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    spacing: 12

                                    Label {
                                        Layout.preferredWidth: 62
                                        text: modelData.time || ""
                                        font.pixelSize: 11
                                        font.family: "monospace"
                                        color: theme.colors.muted || theme.foreground
                                    }

                                    Badge {
                                        Layout.alignment: Qt.AlignVCenter
                                        text: modelData.type || "info"
                                        tint: modelData.type === "error" ? (theme.colors.red || theme.foreground)
                                              : modelData.type === "warning" ? (theme.colors.yellow || theme.accent)
                                                                             : (theme.colors.blue || theme.accent)
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1

                                        Label {
                                            Layout.fillWidth: true
                                            text: modelData.text || ""
                                            wrapMode: Text.Wrap
                                            font.pixelSize: 12
                                            color: theme.foreground
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            visible: (modelData.process || "") !== ""
                                            text: [modelData.process, modelData.dst].filter(function (part) { return part }).join("  ·  ")
                                            font.pixelSize: 10
                                            elide: Text.ElideRight
                                            color: theme.colors.muted || theme.foreground
                                        }
                                    }
                                }
                            }

                            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                        }

                    }

                    EmptyState {
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 80, 460)
                        visible: win.filteredAlerts.length === 0
                        title: qsTr("No alerts")
                        hint: qsTr("opensnitchd has nothing to report. That is usually good news.")
                        actionText: ""
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 34
                color: theme.background

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 1
                    color: Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 0.6)
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 20
                    anchors.rightMargin: 20
                    spacing: 12

                    Label {
                        Layout.fillWidth: true
                        text: backend.lastError !== "" ? backend.lastError
                              : backend.statusMessage !== "" ? backend.statusMessage
                              : backend.connected ? (backend.promptsEnabled ? qsTr("Asking before new connections go out.")
                                                                            : qsTr("Allowing unmatched connections without asking."))
                              : backend.listening ? qsTr("Listening on %1.").arg(backend.socketAddress)
                              : qsTr("Not intercepting.")
                        font.pixelSize: 11
                        elide: Text.ElideRight
                        color: backend.lastError !== "" ? (theme.colors.red || theme.foreground)
                                                        : (theme.colors.muted || theme.foreground)
                    }

                    Label {
                        text: qsTr("%1 rules · %2 connections").arg(backend.ruleCount).arg(backend.eventCount)
                        font.pixelSize: 11
                        color: theme.colors.muted || theme.foreground
                    }

                    Label {
                        text: qsTr("? shortcuts")
                        font.pixelSize: 11
                        color: theme.colors.muted || theme.foreground
                    }
                }
            }
        }
    }

    // The verdict card. It covers the window, because a connection is waiting.
    Item {
        id: promptOverlay
        objectName: "promptOverlay"
        anchors.fill: parent
        z: 100
        visible: backend.promptActive

        Rectangle {
            anchors.fill: parent
            color: Qt.rgba(0, 0, 0, theme.light ? 0.35 : 0.62)
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
        }

        PromptCard {
            rightToLeft: win.rightToLeft
            width: Math.min(parent.width - 80, 620)
            anchors.centerIn: parent
            onAllowOnce: backend.answerPrompt("allow", "once")
            onDenyOnce: backend.answerPrompt("deny", "once")
            onAllowAlways: backend.answerPrompt("allow", "always")
            onDenyAlways: backend.answerPrompt("deny", "always")
        }
    }

    RuleEditor { id: ruleEditor }
    ConnectionDetails {
        id: details
        onCreateRule: function (connection) { ruleEditor.openNew(connection) }
    }
    SettingsDialog { id: settingsDialog }
    HelpPopup { id: help }

    Dialog {
        id: deleteDialog
        objectName: "deleteRuleDialog"
        property var rule
        anchors.centerIn: Overlay.overlay
        modal: true
        padding: 24
        width: 400
        title: qsTr("Delete rule?")
        background: Rectangle {
            color: theme.background
            border.width: 1
            border.color: theme.colors.selection
            radius: theme.radius
        }
        standardButtons: Dialog.Cancel | Dialog.Yes
        onAccepted: backend.deleteRule(deleteDialog.rule.name)

        function openFor(item) {
            rule = item
            open()
        }

        Item {
            width: 352
            height: deleteText.implicitHeight

            Label {
                id: deleteText
                width: parent.width
                wrapMode: Text.Wrap
                text: deleteDialog.rule
                      ? qsTr("%1 will be removed. A rule saved to disk is deleted from /etc/opensnitchd/rules too.").arg(deleteDialog.rule.name)
                      : ""
                color: theme.foreground
            }
        }
    }

    Dialog {
        id: quitDialog
        objectName: "quitDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        padding: 0
        closePolicy: Popup.CloseOnEscape

        background: Rectangle {
            color: theme.background
            border.width: 1
            border.color: theme.colors.selection
            radius: theme.radius
        }

        contentItem: Item {
            implicitWidth: 440
            implicitHeight: quitForm.implicitHeight + 48

            ColumnLayout {
                id: quitForm
                anchors.fill: parent
                anchors.margins: 24
                spacing: 12

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Quit Snitch?")
                    font.pixelSize: 20
                    font.bold: true
                    color: theme.foreground
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("opensnitchd stops asking about new connections, and goes back to its own default action. Rules saved in /etc/opensnitchd/rules keep applying. Keep the window hidden instead to stay protected.")
                    wrapMode: Text.Wrap
                    color: theme.colors.muted || theme.foreground
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 6
                    spacing: 8

                    Item { Layout.fillWidth: true }

                    Button {
                        text: qsTr("Keep intercepting")
                        flat: true
                        Material.roundedScale: theme.radius
                        onClicked: {
                            quitDialog.close()
                            win.hide()
                        }
                    }

                    Button {
                        id: quitButton
                        objectName: "quitConfirm"
                        text: qsTr("Quit")
                        highlighted: true
                        Material.roundedScale: theme.radius
                        onClicked: {
                            quitDialog.close()
                            backend.stop()
                            Qt.quit()
                        }
                        contentItem: Label {
                            text: quitButton.text
                            font: quitButton.font
                            color: theme.accentForeground
                        }
                    }
                }
            }
        }
    }
}
