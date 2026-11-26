import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import WinDrop

ApplicationWindow {
    id: win
    visible: true
    width: 390
    height: 820
    title: "WinDrop"
    color: "#0C100E"

    // 0 = Чат, 1 = Настройки
    property int currentTab: 0
    property int addFriendMode: 0
    property var selectedGroupMembers: []

    onCurrentTabChanged: appController.setCurrentTabIndex(currentTab)

    function handleAndroidBack() {
        if (auditDialog.opened)       { auditDialog.close(); return true }
        if (createGroupDialog.opened) { createGroupDialog.close(); return true }
        if (addFriendDialog.opened)   { addFriendDialog.close(); return true }
        if (safetyCodeDialog.opened)  { safetyCodeDialog.close(); return true }
        if (aliasDialog.opened)       { aliasDialog.close(); return true }
        if (notifDialog.opened)       { notifDialog.close(); return true }
        if (aboutDialog.opened)       { aboutDialog.close(); return true }
        if (incomingDialog.opened)    { return true }
        if (win.currentTab !== 0)     { win.currentTab = 0; return true }
        if (mobileChatView.inConversation) { mobileChatView.inConversation = false; return true }
        return false
    }

    onClosing: function(close) {
        if (handleAndroidBack()) {
            close.accepted = false
        }
    }

    Shortcut {
        sequences: [StandardKey.Back, "Back"]
        onActivated: win.handleAndroidBack()
    }

    function toggleGroupMember(cid) {
        var list = win.selectedGroupMembers.slice()
        var idx = list.indexOf(cid)
        if (idx >= 0) list.splice(idx, 1)
        else list.push(cid)
        win.selectedGroupMembers = list
    }

    Connections {
        target: appController

        function onNotificationRequested(title, message, isError) {
            notifDialog.titleText = title
            notifText.text = message
            notifDialog.open()
        }

        function onIncomingPromptChanged() {
            if (appController.incomingPromptVisible) incomingDialog.open()
            else incomingDialog.close()
        }
    }

    Image {
        anchors.fill: parent
        source: "qrc:/resources/images/autumn_bg.jpg"
        fillMode: Image.PreserveAspectCrop
        smooth: true
    }

    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(10/255, 14/255, 12/255, 175/255)
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 1. ВЕРХНЯЯ ПАНЕЛЬ (Тёплый бронзово-янтарный градиент)
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 52
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0;  color: Qt.rgba(82/255, 42/255, 19/255, 0.92) }
                GradientStop { position: 0.45; color: Qt.rgba(46/255, 26/255, 16/255, 0.92) }
                GradientStop { position: 1.0;  color: Qt.rgba(20/255, 16/255, 14/255, 0.94) }
            }

            Rectangle {
                anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                height: 1; color: Qt.rgba(248/255, 179/255, 104/255, 0.28)
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16; anchors.rightMargin: 14
                spacing: 9

                Image {
                    Layout.preferredWidth: 24; Layout.preferredHeight: 24
                    source: "qrc:/resources/icons/windrop_logo.svg"
                    sourceSize: Qt.size(48, 48)
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                }

                Text {
                    textFormat: Text.RichText
                    text: "<span style='color:#FFFFFF; font-weight:700;'>Win</span><span style='color:#F8B368; font-weight:700;'>Drop</span>"
                    font.family: Theme.fontFamily
                    font.pixelSize: 17
                }

                Item { Layout.fillWidth: true }

                Rectangle {
                    visible: appController.isAuthenticated
                    Layout.preferredWidth: ipRow.implicitWidth + 16
                    Layout.preferredHeight: 26
                    radius: 13
                    color: Qt.rgba(1, 1, 1, 0.07)
                    border.width: 1
                    border.color: Theme.glassBorderSubtle

                    RowLayout {
                        id: ipRow
                        anchors.centerIn: parent
                        spacing: 5

                        Rectangle {
                            Layout.preferredWidth: 6; Layout.preferredHeight: 6; radius: 3
                            color: appController.serverRunning ? Theme.accentMint : "#E85D4A"
                        }

                        Text {
                            text: appController.localIp
                            font.family: Theme.fontFamily; font.pixelSize: 11; color: Theme.textLight
                        }
                    }
                }
            }
        }

        // 2. ВХОД ИЛИ МЕССЕНДЖЕР / НАСТРОЙКИ
        AuthView {
            visible: !appController.isAuthenticated
            Layout.fillWidth: true
            Layout.fillHeight: true
            windowMinimized: false
        }

        StackLayout {
            visible: appController.isAuthenticated
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: win.currentTab

            MobileChatView {
                id: mobileChatView
                onOpenAddFriendRequested: {
                    win.addFriendMode = 0
                    inviteCodeInput.text = ""
                    friendNameInput.text = ""
                    friendIpInput.text = "192.168.1."
                    addFriendDialog.open()
                }
                onOpenCreateGroupRequested: {
                    groupNameInput.text = ""
                    win.selectedGroupMembers = []
                    createGroupDialog.open()
                }
                onOpenSafetyCodeRequested: safetyCodeDialog.open()
                onOpenSettingsRequested: win.currentTab = 1
                onOpenAuditRequested: auditDialog.open()
            }

            SettingsView {
                onBackToChatRequested: win.currentTab = 0
                onEditAliasRequested: {
                    aliasInput.text = appController.deviceAlias
                    aliasDialog.open()
                }
                onAboutRequested: aboutDialog.open()
                onAuditRequested: auditDialog.open()
            }
        }
    }

    // ==================== МОДАЛЬНЫЕ ДИАЛОГИ ====================

    GlassDialog {
        id: createGroupDialog
        titleText: "Создать группу"
        primaryText: "Создать (" + win.selectedGroupMembers.length + ")"
        secondaryText: "Отмена"
        onAccepted: appController.createGroupChat(groupNameInput.text, win.selectedGroupMembers)

        TextField {
            id: groupNameInput
            Layout.fillWidth: true; height: 40
            color: Theme.textBright; font.family: Theme.fontFamily; font.pixelSize: 13
            placeholderText: "Название группы"; placeholderTextColor: Theme.textMuted
            background: Rectangle { radius: 10; color: Qt.rgba(1, 1, 1, 0.06); border.width: 1; border.color: Theme.glassBorder }
        }

        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 160; radius: 12
            color: Qt.rgba(1, 1, 1, 0.04); border.width: 1; border.color: Theme.glassBorderSubtle; clip: true

            ListView {
                anchors.fill: parent; anchors.margins: 6; spacing: 4
                model: appController.chatModel
                boundsBehavior: Flickable.StopAtBounds

                delegate: Rectangle {
                    readonly property bool isSelectable: !model.isBroadcast && !model.isGroup
                    readonly property bool isPicked: win.selectedGroupMembers.indexOf(model.chatId) >= 0
                    visible: isSelectable
                    width: parent ? parent.width : 280
                    height: isSelectable ? 40 : 0
                    radius: 10
                    color: isPicked ? Qt.rgba(245/255, 166/255, 68/255, 0.22) : "transparent"
                    border.width: 1; border.color: isPicked ? Theme.glassBorderHover : "transparent"

                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10; spacing: 10
                        Rectangle {
                            Layout.preferredWidth: 18; Layout.preferredHeight: 18; radius: 5
                            color: isPicked ? Theme.accentOrange : "transparent"
                            border.width: 1.5; border.color: isPicked ? Theme.accentOrange : Theme.glassBorder
                            Image { visible: isPicked; anchors.centerIn: parent; width: 12; height: 12; source: "qrc:/resources/icons/check.svg"; sourceSize: Qt.size(24, 24); fillMode: Image.PreserveAspectFit }
                        }
                        Text { text: model.title; font.family: Theme.fontFamily; font.pixelSize: 13; color: Theme.textBright; Layout.fillWidth: true; elide: Text.ElideRight }
                    }

                    MouseArea { anchors.fill: parent; onClicked: win.toggleGroupMember(model.chatId) }
                }
            }
        }
    }

    GlassDialog {
        id: addFriendDialog
        titleText: "Добавить друга"
        primaryText: "Добавить"
        secondaryText: "Отмена"
        onAccepted: {
            if (win.addFriendMode === 0) appController.addFriendByInviteCode(inviteCodeInput.text)
            else appController.addFriend(friendNameInput.text, friendIpInput.text)
        }

        AnimatedSegmentedControl {
            Layout.fillWidth: true; implicitHeight: 34
            model: ["Код WD1", "Сеть / IP"]
            currentIndex: win.addFriendMode
            onIndexSelected: function(idx) { win.addFriendMode = idx }
        }

        ColumnLayout {
            visible: win.addFriendMode === 0; Layout.fillWidth: true; spacing: 8
            Rectangle {
                Layout.fillWidth: true; Layout.preferredHeight: 42; radius: 12
                color: Qt.rgba(245/255, 166/255, 68/255, 0.14); border.width: 1; border.color: Theme.glassBorderHover
                Text { anchors.centerIn: parent; text: "Скопировать мой код (" + appController.myDeviceId + ")"; font.family: Theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold; color: Theme.accentGold }
                MouseArea { anchors.fill: parent; onClicked: appController.copyInviteCode() }
            }
            TextArea {
                id: inviteCodeInput; Layout.fillWidth: true; Layout.preferredHeight: 74
                placeholderText: "Вставьте WD1:... код друга"; placeholderTextColor: Theme.textMuted
                color: Theme.textBright; font.family: Theme.fontFamily; font.pixelSize: 12; wrapMode: TextArea.WrapAnywhere
                background: Rectangle { radius: 10; color: Qt.rgba(1, 1, 1, 0.06); border.width: 1; border.color: Theme.glassBorder }
            }
        }

        ColumnLayout {
            visible: win.addFriendMode === 1; Layout.fillWidth: true; spacing: 8
            TextField { id: friendNameInput; Layout.fillWidth: true; height: 40; color: Theme.textBright; font.family: Theme.fontFamily; font.pixelSize: 13; placeholderText: "Имя друга"; placeholderTextColor: Theme.textMuted; background: Rectangle { radius: 10; color: Qt.rgba(1, 1, 1, 0.06); border.width: 1; border.color: Theme.glassBorder } }
            TextField { id: friendIpInput; Layout.fillWidth: true; height: 40; color: Theme.textBright; font.family: Theme.fontFamily; font.pixelSize: 13; placeholderText: "192.168.1.115:8000"; placeholderTextColor: Theme.textMuted; background: Rectangle { radius: 10; color: Qt.rgba(1, 1, 1, 0.06); border.width: 1; border.color: Theme.glassBorder } }
        }
    }

    GlassDialog {
        id: safetyCodeDialog
        titleText: "Код безопасности (TOFU)"
        primaryText: appController.activeChatVerified ? "Готово" : "Подтвердить"
        secondaryText: "Закрыть"
        showSecondary: !appController.activeChatVerified
        onAccepted: { if (!appController.activeChatVerified) appController.verifyActiveChatFriend() }

        Text { Layout.alignment: Qt.AlignHCenter; text: appController.activeChatSafetyCode; font.family: Theme.fontFamily; font.pixelSize: 28; font.weight: Font.Bold; font.letterSpacing: 3; color: appController.activeChatVerified ? Theme.accentMint : Theme.accentGold }
    }

    GlassDialog {
        id: aliasDialog; titleText: "Имя устройства"; primaryText: "Сохранить"; secondaryText: "Отмена"
        onAccepted: appController.deviceAlias = aliasInput.text
        TextField { id: aliasInput; Layout.fillWidth: true; height: 40; color: Theme.textBright; font.family: Theme.fontFamily; font.pixelSize: 14; background: Rectangle { radius: 10; color: Qt.rgba(1, 1, 1, 0.06); border.width: 1; border.color: Theme.glassBorder } }
    }

    GlassDialog {
        id: incomingDialog; titleText: "Входящий файл"; primaryText: "Принять"; secondaryText: "Отклонить"; closePolicy: Popup.NoAutoClose
        onAccepted: appController.respondIncomingTransfer(true)
        onRejected: appController.respondIncomingTransfer(false)
        Text { text: appController.incomingSender + " отправляет файл:\n" + appController.incomingFileName + " (" + appController.incomingFileSize + ")"; font.family: Theme.fontFamily; font.pixelSize: 13; color: Theme.textLight; wrapMode: Text.WordWrap; Layout.fillWidth: true }
    }

    GlassDialog {
        id: notifDialog; titleText: "WinDrop"; primaryText: "Понятно"; showSecondary: false
        Text { id: notifText; font.family: Theme.fontFamily; font.pixelSize: 13; color: Theme.textLight; wrapMode: Text.WordWrap; Layout.fillWidth: true }
    }

    GlassDialog {
        id: aboutDialog; titleText: "О WinDrop"; primaryText: "Закрыть"; showSecondary: false
        Text { text: "WinDrop v1.5 (Qt 6 QML • Windows & Android)\n\nДецентрализованный P2P-мессенджер с группами, передачей файлов и аудитом."; font.family: Theme.fontFamily; font.pixelSize: 13; color: Theme.textLight; wrapMode: Text.WordWrap; Layout.fillWidth: true }
    }

    AuditLogDialog {
        id: auditDialog
    }
}
