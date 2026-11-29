import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Dialog {
    id: editor
    objectName: "ruleEditor"
    modal: true
    focus: true
    padding: 0
    anchors.centerIn: Overlay.overlay
    closePolicy: Popup.CloseOnEscape

    property var rule: null
    property var prefill: null
    property bool advanced: false
    readonly property var actions: ["allow", "deny", "reject"]
    property var durations: ["once", "until restart", "always"]
    readonly property var protocols: ["any", "tcp", "udp"]

    function openNew(from) {
        rule = null
        prefill = from || ({})
        advanced = false
        nameField.text = ""
        descriptionField.text = ""
        processField.text = prefill.processPath || prefill.path || ""
        hostField.text = prefill.dstHost || ""
        ipField.text = prefill.dstIp || ""
        portField.text = prefill.dstPort ? String(prefill.dstPort) : ""
        actionCombo.currentIndex = 0
        durations = ["once", "until restart", "always"]
        durationCombo.currentIndex = 1
        protocolCombo.currentIndex = prefill.protocol ? Math.max(0, protocols.indexOf(String(prefill.protocol).toLowerCase())) : 0
        enabledSwitch.checked = true
        errorLabel.text = ""
        open()
        processField.forceActiveFocus()
    }

    function openFor(existing) {
        rule = existing
        prefill = null
        advanced = existing.advanced === true
        nameField.text = existing.name || ""
        descriptionField.text = existing.description || ""
        processField.text = existing.processPath || ""
        hostField.text = existing.destHost || ""
        ipField.text = existing.destIp || ""
        portField.text = existing.destPort ? String(existing.destPort) : ""
        actionCombo.currentIndex = Math.max(0, actions.indexOf(existing.action))
        durations = ["once", "until restart", "always"]
        if (existing.duration && durations.indexOf(existing.duration) < 0)
            durations = durations.concat([existing.duration])
        durationCombo.currentIndex = Math.max(0, durations.indexOf(existing.duration))
        protocolCombo.currentIndex = existing.protocol ? Math.max(0, protocols.indexOf(String(existing.protocol).toLowerCase())) : 0
        enabledSwitch.checked = existing.enabled
        errorLabel.text = ""
        open()
        processField.forceActiveFocus()
    }

    function conditionText(item) {
        return item.operand + " = " + item.data
    }

    // The daemon also accepts any Go duration ("30s", "12h"). Keep one an
    // existing rule already has instead of quietly turning it into "once".
    function durationLabel(value) {
        if (value === "once")
            return qsTr("Once")
        if (value === "until restart")
            return qsTr("Until restart")
        if (value === "always")
            return qsTr("Always")
        return value
    }

    function save() {
        if (advanced) {
            editor.close()
            return
        }
        const data = {
            "editing": editor.rule !== null,
            "name": editor.rule ? editor.rule.name : nameField.text.trim(),
            "description": descriptionField.text.trim(),
            "action": editor.actions[actionCombo.currentIndex],
            "duration": editor.durations[durationCombo.currentIndex],
            "enabled": enabledSwitch.checked,
            "processPath": processField.text.trim(),
            "destHost": hostField.text.trim(),
            "destIp": ipField.text.trim(),
            "destPort": portField.text.trim(),
            "protocol": editor.protocols[protocolCombo.currentIndex]
        }
        const problem = backend.saveRule(data)
        if (problem !== "") {
            errorLabel.text = problem
            return
        }
        editor.close()
    }

    background: Rectangle {
        color: theme.background
        border.width: 1
        border.color: Qt.rgba(theme.colors.muted.r, theme.colors.muted.g, theme.colors.muted.b, 0.55)
        radius: theme.radius
    }

    contentItem: Item {
        implicitWidth: 600
        implicitHeight: Math.min(48 + form.implicitHeight + footer.implicitHeight + 48 + 1,
                                 Math.max(360, win.height - 96))

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            ScrollView {
                id: scroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                Item {
                    width: scroll.availableWidth
                    height: form.implicitHeight + 48

                    ColumnLayout {
                        id: form
                        anchors.fill: parent
                        anchors.margins: 24
                        spacing: 14

                        Label {
                            Layout.fillWidth: true
                            text: editor.rule ? qsTr("Edit rule") : qsTr("New rule")
                            font.pixelSize: 20
                            font.bold: true
                            color: theme.foreground
                        }

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 3
                            columnSpacing: 10
                            rowSpacing: 4

                            Label {
                                text: qsTr("ACTION")
                                font.pixelSize: 10
                                font.bold: true
                                color: theme.colors.muted || theme.foreground
                            }
                            Label {
                                text: qsTr("DURATION")
                                font.pixelSize: 10
                                font.bold: true
                                color: theme.colors.muted || theme.foreground
                            }
                            Label {
                                text: qsTr("ENABLED")
                                font.pixelSize: 10
                                font.bold: true
                                color: theme.colors.muted || theme.foreground
                            }

                            ComboBox {
                                id: actionCombo
                                Layout.fillWidth: true
                                model: [qsTr("Allow"), qsTr("Deny"), qsTr("Reject")]
                                Material.roundedScale: theme.radius
                            }
                            ComboBox {
                                id: durationCombo
                                Layout.fillWidth: true
                                model: editor.durations.map(function (value) { return editor.durationLabel(value) })
                                Material.roundedScale: theme.radius
                            }
                            RowLayout {
                                spacing: 6
                                Switch {
                                    id: enabledSwitch
                                    Material.accent: theme.accent
                                    Material.roundedScale: theme.radius
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: enabledSwitch.checked ? qsTr("Rule is on") : qsTr("Rule is off")
                                    font.pixelSize: 11
                                    color: theme.colors.muted || theme.foreground
                                }
                            }
                        }

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            columnSpacing: 10
                            rowSpacing: 4
                            visible: !editor.advanced

                            Label {
                                text: qsTr("NAME")
                                font.pixelSize: 10
                                font.bold: true
                                color: theme.colors.muted || theme.foreground
                            }
                            Label { }

                            TextField {
                                id: nameField
                                Layout.fillWidth: true
                                visible: editor.rule === null
                                Material.roundedScale: theme.radius
                                onAccepted: editor.save()
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: editor.rule !== null
                                text: editor.rule ? editor.rule.name : ""
                                font.pixelSize: 13
                                font.bold: true
                                elide: Text.ElideRight
                                color: theme.foreground
                            }
                            Label {
                                Layout.fillWidth: true
                                text: editor.rule ? qsTr("A rule's name is its identity; it cannot be renamed.") : qsTr("Leave blank to name it after the app.")
                                font.pixelSize: 10
                                wrapMode: Text.Wrap
                                color: theme.colors.muted || theme.foreground
                            }

                            Label {
                                text: qsTr("DESCRIPTION")
                                font.pixelSize: 10
                                font.bold: true
                                color: theme.colors.muted || theme.foreground
                            }
                            Label { }
                            TextField {
                                id: descriptionField
                                Layout.fillWidth: true
                                Layout.columnSpan: 2
                                Material.roundedScale: theme.radius
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            color: Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 0.9)
                        }

                        Label {
                            visible: !editor.advanced
                            text: qsTr("CONDITIONS")
                            font.pixelSize: 10
                            font.bold: true
                            color: theme.colors.muted || theme.foreground
                        }

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            columnSpacing: 10
                            rowSpacing: 4
                            visible: !editor.advanced

                            Label {
                                text: qsTr("PROCESS PATH")
                                font.pixelSize: 10
                                color: theme.colors.muted || theme.foreground
                            }
                            Label {
                                text: qsTr("PORT")
                                font.pixelSize: 10
                                color: theme.colors.muted || theme.foreground
                            }

                            TextField {
                                id: processField
                                Layout.fillWidth: true
                                font.family: "monospace"
                                Material.roundedScale: theme.radius
                            }
                            TextField {
                                id: portField
                                Layout.preferredWidth: 110
                                validator: IntValidator { bottom: 1; top: 65535 }
                                Material.roundedScale: theme.radius
                            }

                            Label {
                                text: qsTr("DESTINATION HOST")
                                font.pixelSize: 10
                                color: theme.colors.muted || theme.foreground
                            }
                            Label {
                                text: qsTr("PROTOCOL")
                                font.pixelSize: 10
                                color: theme.colors.muted || theme.foreground
                            }

                            TextField {
                                id: hostField
                                Layout.fillWidth: true
                                font.family: "monospace"
                                Material.roundedScale: theme.radius
                            }
                            ComboBox {
                                id: protocolCombo
                                Layout.preferredWidth: 110
                                model: [qsTr("Any"), "TCP", "UDP"]
                                Material.roundedScale: theme.radius
                            }

                            Label {
                                text: qsTr("DESTINATION IP")
                                font.pixelSize: 10
                                color: theme.colors.muted || theme.foreground
                            }
                            Label { }

                            TextField {
                                id: ipField
                                Layout.fillWidth: true
                                Layout.columnSpan: 2
                                font.family: "monospace"
                                Material.roundedScale: theme.radius
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            visible: editor.advanced

                            Label {
                                Layout.fillWidth: true
                                text: qsTr("This rule was written with conditions this editor does not change, so it is shown read-only. Turn it off, or delete it, here.")
                                wrapMode: Text.Wrap
                                color: theme.colors.muted || theme.foreground
                            }

                            Repeater {
                                model: editor.rule && editor.rule.conditions ? editor.rule.conditions : []
                                delegate: Label {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    text: editor.conditionText(modelData)
                                    font.family: "monospace"
                                    font.pixelSize: 11
                                    elide: Text.ElideMiddle
                                    color: theme.foreground
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Qt.rgba(theme.colors.selection.r, theme.colors.selection.g, theme.colors.selection.b, 0.9)
            }

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: footer.implicitHeight + 48

                ColumnLayout {
                    id: footer
                    anchors.fill: parent
                    anchors.margins: 24
                    spacing: 8

                    Label {
                        id: errorLabel
                        Layout.fillWidth: true
                        visible: text !== ""
                        wrapMode: Text.Wrap
                        color: theme.colors.red || theme.foreground
                        font.pixelSize: 11
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Button {
                            id: deleteButton
                            visible: editor.rule !== null
                            text: qsTr("Delete")
                            flat: true
                            Material.roundedScale: theme.radius
                            contentItem: Label {
                                text: deleteButton.text
                                font: deleteButton.font
                                color: deleteButton.hovered ? theme.colors.red : (theme.colors.muted || theme.foreground)
                            }
                            onClicked: confirm.open()
                        }

                        Item { Layout.fillWidth: true }

                        Button {
                            text: qsTr("Cancel")
                            flat: true
                            Material.roundedScale: theme.radius
                            onClicked: editor.close()
                        }

                        Button {
                            id: saveButton
                            visible: !editor.advanced
                            text: qsTr("Save")
                            highlighted: true
                            enabled: processField.text.trim() !== "" || hostField.text.trim() !== ""
                                     || ipField.text.trim() !== "" || portField.text.trim() !== ""
                            Material.roundedScale: theme.radius
                            onClicked: editor.save()
                            contentItem: Label {
                                text: saveButton.text
                                font: saveButton.font
                                color: saveButton.enabled ? theme.accentForeground : theme.colors.muted
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }
                }
            }
        }
    }

    Dialog {
        id: confirm
        objectName: "deleteRuleDialog"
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
        onAccepted: {
            if (editor.rule)
                backend.deleteRule(editor.rule.name)
            confirm.close()
            editor.close()
        }
        Item {
            width: 352
            height: confirmText.implicitHeight

            Label {
                id: confirmText
                width: parent.width
                wrapMode: Text.Wrap
                text: editor.rule ? qsTr("%1 will be removed. A rule that was saved to disk is deleted from /etc/opensnitchd/rules too.").arg(editor.rule.name) : ""
                color: theme.foreground
            }
        }
    }
}
