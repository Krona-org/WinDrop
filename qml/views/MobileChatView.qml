import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import WinDrop

Item {
    id: root

    property bool inConversation: false

    signal openAddFriendRequested()
    signal openCreateGroupRequested()
    signal openSafetyCodeRequested()
    signal openSettingsRequested()
    signal openAuditRequested()
    signal openImagePreviewRequested(string filePath, string fileName)

    property string replyAuthor: ""
    property string replySnippet: ""
    readonly property bool hasReply: replyAuthor.length > 0 && replySnippet.length > 0
    property var selectedIds: []
    readonly property bool selectionMode: selectedIds.length > 0
    readonly property string _chatWatch: appController.activeChatId
    on_ChatWatchChanged: {
        clearReply()
        clearSelectedMessages()
    }
    onInConversationChanged: {
        if (!inConversation) clearSelectedMessages()
    }

    function toggleMessageSelected(msgId) {
        if (!msgId) return
        var next = selectedIds.slice()
        var idx = next.indexOf(msgId)
        if (idx >= 0) next.splice(idx, 1)
        else next.push(msgId)
        selectedIds = next
    }

    function clearSelectedMessages() {
        if (selectedIds.length > 0) selectedIds = []
    }

    function deleteSelectedMessages() {
        if (selectedIds.length === 0) return
        var toDelete = selectedIds.slice()
        selectedIds = []
        appController.deleteMessages(toDelete)
    }

    function copySelectedMessages() {
        if (selectedIds.length === 0) return
        appController.copyMessagesByIds(selectedIds)
        selectedIds = []
    }

    function hasReplyHeader(txt) {
        return txt && txt.indexOf("↩ ") === 0 && txt.indexOf("\n") > 0
    }

    function replyHeaderText(txt) {
        var idx = txt.indexOf("\n")
        return idx > 2 ? txt.substring(2, idx) : ""
    }

    function replyBodyText(txt) {
        var idx = txt.indexOf("\n")
        return idx >= 0 ? txt.substring(idx + 1) : txt
    }

    function hasHttpLink(txt) {
        return txt && /https?:\/\/[^\s<>"']+/.test(txt)
    }

    function linkifyHtml(txt) {
        if (!txt) return ""
        var escaped = txt.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
        var linked = escaped.replace(/(https?:\/\/[^\s<>"']+)/g, "<a href='$1' style='color:#F8B368; text-decoration:underline;'>$1</a>")
        return linked.replace(/\n/g, "<br/>")
    }

    function startReply(author, content) {
        var clean = hasReplyHeader(content) ? replyBodyText(content) : content
        clean = clean.replace(/\r?\n/g, " ").trim()
        if (clean.length > 80) clean = clean.substring(0, 77) + "..."
        root.replyAuthor = author && author.length > 0 ? author : "Собеседник"
        root.replySnippet = clean
        mMsgInput.forceActiveFocus()
    }

    function clearReply() {
        root.replyAuthor = ""
        root.replySnippet = ""
    }

    function sendCurrentMessage() {
        if (mMsgInput.text.trim().length === 0) return
        if (root.hasReply) {
            appController.sendChatMessageWithReply(mMsgInput.text, root.replyAuthor, root.replySnippet)
            root.clearReply()
        } else {
            appController.sendChatMessage(mMsgInput.text)
        }
        mMsgInput.text = ""
    }

    Menu {
        id: mContextMenu
        property string targetMessageId: ""
        property string targetContent: ""
        property string targetSender: ""
        property bool targetIsFile: false
        property string targetFilePath: ""
        property bool targetIsOutgoing: false

        background: Rectangle {
            implicitWidth: 210
            radius: 12
            color: Qt.rgba(18/255, 24/255, 21/255, 0.97)
            border.width: 1
            border.color: Theme.glassBorder
        }

        delegate: MenuItem {
            id: mCtxItem
            implicitHeight: visible ? 40 : 0
            contentItem: Text {
                text: mCtxItem.text
                font.family: Theme.fontFamily
                font.pixelSize: 13
                color: mCtxItem.highlighted ? Theme.accentGold : Theme.textBright
                verticalAlignment: Text.AlignVCenter
                leftPadding: 8
            }
            background: Rectangle {
                radius: 8
                color: mCtxItem.highlighted ? Qt.rgba(245/255, 166/255, 68/255, 0.16) : "transparent"
            }
        }

        MenuItem {
            text: "✓ Выделить"
            onTriggered: root.toggleMessageSelected(mContextMenu.targetMessageId)
        }

        MenuItem {
            text: "↩ Ответить"
            onTriggered: root.startReply(mContextMenu.targetIsOutgoing ? appController.deviceAlias : mContextMenu.targetSender, mContextMenu.targetContent)
        }

        MenuItem {
            text: "Копировать текст"
            onTriggered: appController.copyTextToClipboard(mContextMenu.targetContent)
        }

        MenuItem {
            visible: mContextMenu.targetIsFile && mContextMenu.targetFilePath.length > 0
            text: "Открыть файл"
            onTriggered: appController.openChatFile(mContextMenu.targetFilePath, mContextMenu.targetContent)
        }

        MenuSeparator {
            contentItem: Rectangle {
                implicitHeight: 1
                color: Theme.glassBorderSubtle
            }
        }

        MenuItem {
            text: "Удалить сообщение"
            onTriggered: {
                if (mContextMenu.targetMessageId.length > 0)
                    appController.deleteMessages([mContextMenu.targetMessageId])
            }
        }

        MenuItem {
            text: "Очистить историю чата"
            onTriggered: appController.clearActiveChatHistory()
        }
    }

    FileDialog {
        id: mobileChatFileDialog
        title: "Отправить файлы в чат"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["Все файлы (*)"]
        onAccepted: appController.sendChatFiles(selectedFiles)
    }

    FolderDialog {
        id: mobileChatFolderDialog
        title: "Отправить каталог (папку) в чат"
        onAccepted: appController.sendChatFolder(selectedFolder)
    }

    // ==================== ЭКРАН 1: СПИСОК ЧАТОВ + ПРОФИЛЬ И НАСТРОЙКИ ВНИЗУ ====================
    ColumnLayout {
        visible: !root.inConversation
        anchors.fill: parent
        spacing: 0

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 14
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Image {
                    Layout.preferredWidth: 22; Layout.preferredHeight: 22
                    source: "qrc:/resources/icons/windrop_logo.svg"
                    sourceSize: Qt.size(44, 44)
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                }

                Text {
                    text: "Чаты"
                    font.family: Theme.fontFamily
                    font.pixelSize: 20
                    font.weight: Font.Bold
                    color: Theme.textBright
                }

                Rectangle {
                    Layout.preferredWidth: 7; Layout.preferredHeight: 7; radius: 4
                    color: appController.serverRunning ? Theme.accentMint : "#E85D4A"
                }

                Item { Layout.fillWidth: true }

                IconActionButton {
                    implicitWidth: 36; implicitHeight: 36; iconSize: 17
                    iconSource: "qrc:/resources/icons/users.svg"
                    tooltipText: "Создать группу"
                    onClicked: root.openCreateGroupRequested()
                }

                IconActionButton {
                    implicitWidth: 36; implicitHeight: 36; iconSize: 17
                    iconSource: "qrc:/resources/icons/user_plus.svg"
                    tooltipText: "Добавить друга"
                    onClicked: root.openAddFriendRequested()
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 40
                radius: 12
                color: Qt.rgba(1, 1, 1, 0.055)
                border.width: 1
                border.color: mSearch.activeFocus ? Theme.glassBorderHover : Theme.glassBorderSubtle

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12; anchors.rightMargin: 12
                    spacing: 8

                    Image {
                        Layout.preferredWidth: 16; Layout.preferredHeight: 16
                        source: "qrc:/resources/icons/search.svg"
                        sourceSize: Qt.size(32, 32)
                        fillMode: Image.PreserveAspectFit
                        opacity: 0.6
                    }

                    TextInput {
                        id: mSearch
                        Layout.fillWidth: true
                        color: Theme.textBright
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        clip: true
                        onTextChanged: appController.setChatFilter(text)

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "Поиск друзей, групп, IP..."
                            font.family: Theme.fontFamily
                            font.pixelSize: 14
                            color: Theme.textMuted
                            visible: !mSearch.text
                        }
                    }
                }
            }

            ListView {
                id: mobileChatList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 6
                model: appController.chatModel
                ScrollBar.vertical: WinDropScrollBar {}
                SmoothScrollHelper { enablePressDelay: true }

                delegate: Rectangle {
                    width: mobileChatList.width
                    height: 64
                    radius: 14
                    color: mItemArea.pressed ? Qt.rgba(245/255, 166/255, 68/255, 0.16) : Theme.glassBg
                    border.width: 1
                    border.color: Theme.glassBorderSubtle

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12; anchors.rightMargin: 12
                        spacing: 12

                        Item {
                            Layout.preferredWidth: 42; Layout.preferredHeight: 42

                            Rectangle {
                                anchors.fill: parent; radius: 21
                                color: (model.isBroadcast || model.isGroup) ? Qt.rgba(245/255, 166/255, 68/255, 0.18) : Qt.rgba(1, 1, 1, 0.06)
                                border.width: 1
                                border.color: (model.isBroadcast || model.isGroup) ? Qt.rgba(245/255, 166/255, 68/255, 0.42) : Theme.glassBorderSubtle

                                Image {
                                    visible: model.isBroadcast || model.isGroup
                                    anchors.centerIn: parent
                                    width: 18; height: 18
                                    source: "qrc:/resources/icons/users.svg"
                                    sourceSize: Qt.size(36, 36)
                                    fillMode: Image.PreserveAspectFit
                                }

                                Text {
                                    visible: !model.isBroadcast && !model.isGroup
                                    anchors.centerIn: parent
                                    text: model.avatarLetter
                                    font.family: Theme.fontFamily; font.pixelSize: 14; font.weight: Font.Bold; color: Theme.accentGold
                                }
                            }

                            Rectangle {
                                visible: !model.isBroadcast && model.isOnline
                                width: 11; height: 11; radius: 6
                                anchors.right: parent.right; anchors.bottom: parent.bottom
                                color: Theme.accentMint; border.width: 2; border.color: "#121815"
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true; spacing: 3

                            RowLayout {
                                Layout.fillWidth: true; spacing: 6
                                Text {
                                    text: model.title
                                    font.family: Theme.fontFamily; font.pixelSize: 14; font.weight: Font.DemiBold; color: Theme.textBright
                                    elide: Text.ElideRight; Layout.fillWidth: true
                                }
                                Image {
                                    visible: model.isVerified
                                    Layout.preferredWidth: 14; Layout.preferredHeight: 14
                                    source: "qrc:/resources/icons/shield_check.svg"
                                    sourceSize: Qt.size(28, 28)
                                    fillMode: Image.PreserveAspectFit
                                }
                                Text {
                                    visible: model.lastTime.length > 0
                                    text: model.lastTime
                                    font.family: Theme.fontFamily; font.pixelSize: 11; color: Theme.textMuted
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true; spacing: 6
                                Text {
                                    text: model.lastMessage
                                    font.family: Theme.fontFamily; font.pixelSize: 12; color: Theme.textSecondary
                                    elide: Text.ElideRight; Layout.fillWidth: true
                                }
                                Rectangle {
                                    visible: model.unreadCount > 0
                                    Layout.preferredWidth: Math.max(20, mUnreadTxt.implicitWidth + 10)
                                    Layout.preferredHeight: 20; radius: 10; color: Theme.accentOrange
                                    Text {
                                        id: mUnreadTxt; anchors.centerIn: parent
                                        text: model.unreadCount > 99 ? "99+" : model.unreadCount
                                        font.family: Theme.fontFamily; font.pixelSize: 10; font.weight: Font.Bold; color: "#241407"
                                    }
                                }
                            }
                        }
                    }

                    MouseArea {
                        id: mItemArea
                        anchors.fill: parent
                        onClicked: {
                            appController.selectChat(model.chatId)
                            root.inConversation = true
                        }
                    }
                }
            }
        }

        // Нижняя панель профиля + иконка Настроек + Аудит + Блокировка (под чатами)
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 64
            color: Qt.rgba(12/255, 16/255, 14/255, 0.94)

            Rectangle {
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                height: 1; color: Theme.glassBorderSubtle
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16; anchors.rightMargin: 14
                spacing: 8

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        text: appController.deviceAlias
                        font.family: Theme.fontFamily; font.pixelSize: 14; font.weight: Font.DemiBold; color: Theme.textBright
                        elide: Text.ElideRight; Layout.fillWidth: true
                    }

                    Text {
                        text: appController.myDeviceId + " • " + appController.localIp
                        font.family: Theme.fontFamily; font.pixelSize: 11; color: Theme.accentGold
                        MouseArea {
                            anchors.fill: parent
                            onClicked: appController.copyDeviceId()
                        }
                    }
                }

                IconActionButton {
                    implicitWidth: 36; implicitHeight: 36; iconSize: 16
                    iconSource: "qrc:/resources/icons/history.svg"
                    onClicked: root.openAuditRequested()
                }

                IconActionButton {
                    implicitWidth: 36; implicitHeight: 36; iconSize: 16
                    iconSource: "qrc:/resources/icons/settings.svg"
                    onClicked: root.openSettingsRequested()
                }

                IconActionButton {
                    implicitWidth: 36; implicitHeight: 36; iconSize: 15
                    iconSource: "qrc:/resources/icons/lock.svg"
                    onClicked: appController.lockProfile()
                }
            }
        }
    }

    // ==================== ЭКРАН 2: ПЕРЕПИСКА ====================
    ColumnLayout {
        visible: root.inConversation
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 56
            color: Qt.rgba(14/255, 19/255, 16/255, 0.72)

            Rectangle {
                anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                height: 1; color: Theme.glassBorderSubtle
            }

            RowLayout {
                visible: !root.selectionMode
                anchors.fill: parent
                anchors.leftMargin: 10; anchors.rightMargin: 12
                spacing: 8

                IconActionButton {
                    implicitWidth: 36; implicitHeight: 36; iconSize: 18
                    iconSource: "qrc:/resources/icons/arrow_left.svg"
                    onClicked: {
                        Qt.inputMethod.hide()
                        root.inConversation = false
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true; spacing: 1
                    Text {
                        text: appController.activeChatTitle
                        font.family: Theme.fontFamily; font.pixelSize: 15; font.weight: Font.DemiBold; color: Theme.textBright
                        elide: Text.ElideRight; Layout.fillWidth: true
                    }
                    RowLayout {
                        spacing: 5
                        Rectangle {
                            Layout.preferredWidth: 7; Layout.preferredHeight: 7; radius: 4
                            color: appController.activeChatOnline ? Theme.accentMint : Theme.textMuted
                        }
                        Text {
                            text: appController.activeChatSubtitle
                            font.family: Theme.fontFamily; font.pixelSize: 11; color: Theme.textSecondary
                            elide: Text.ElideRight; Layout.fillWidth: true
                        }
                    }
                }

                IconActionButton {
                    implicitWidth: 34; implicitHeight: 34; iconSize: 16
                    iconSource: "qrc:/resources/icons/paste.svg"
                    onClicked: appController.sendClipboardNow()
                }

                IconActionButton {
                    visible: !appController.activeChatIsBroadcast && !appController.activeChatIsGroup && !appController.activeChatIsFriend
                    implicitWidth: 34; implicitHeight: 34; iconSize: 16
                    iconSource: "qrc:/resources/icons/user_plus.svg"
                    onClicked: appController.promoteActiveChatToFriend()
                }

                IconActionButton {
                    visible: !appController.activeChatIsBroadcast && !appController.activeChatIsGroup && appController.activeChatHasPublicKey
                    implicitWidth: 34; implicitHeight: 34; iconSize: 16
                    iconSource: appController.activeChatVerified ? "qrc:/resources/icons/shield_check.svg" : "qrc:/resources/icons/shield.svg"
                    onClicked: root.openSafetyCodeRequested()
                }
            }

            // Панель действий при выделении сообщений
            RowLayout {
                visible: root.selectionMode
                anchors.fill: parent
                anchors.leftMargin: 10; anchors.rightMargin: 12
                spacing: 8

                IconActionButton {
                    implicitWidth: 36; implicitHeight: 36; iconSize: 15
                    iconSource: "qrc:/resources/icons/close.svg"
                    onClicked: root.clearSelectedMessages()
                }

                Text {
                    text: "Выбрано: " + root.selectedIds.length
                    font.family: Theme.fontFamily; font.pixelSize: 15; font.weight: Font.DemiBold; color: Theme.textBright
                    Layout.fillWidth: true
                }

                Rectangle {
                    implicitWidth: mCopySelTxt.implicitWidth + 20; implicitHeight: 34; radius: 17
                    color: Qt.rgba(1, 1, 1, 0.08); border.width: 1; border.color: Theme.glassBorder
                    Text {
                        id: mCopySelTxt; anchors.centerIn: parent; text: "Копир."
                        font.family: Theme.fontFamily; font.pixelSize: 12; font.weight: Font.Medium; color: Theme.textBright
                    }
                    MouseArea { anchors.fill: parent; onClicked: root.copySelectedMessages() }
                }

                Rectangle {
                    implicitWidth: mDelSelRow.implicitWidth + 20; implicitHeight: 34; radius: 17
                    color: Qt.rgba(232/255, 93/255, 74/255, 0.24); border.width: 1; border.color: Qt.rgba(232/255, 93/255, 74/255, 0.55)
                    RowLayout {
                        id: mDelSelRow; anchors.centerIn: parent; spacing: 5
                        Image { Layout.preferredWidth: 14; Layout.preferredHeight: 14; source: "qrc:/resources/icons/trash.svg"; sourceSize: Qt.size(28, 28); fillMode: Image.PreserveAspectFit }
                        Text { text: "" + root.selectedIds.length; font.family: Theme.fontFamily; font.pixelSize: 12; font.weight: Font.Bold; color: "#FF9A8B" }
                    }
                    MouseArea { anchors.fill: parent; onClicked: root.deleteSelectedMessages() }
                }
            }
        }

        TransferCard {
            Layout.fillWidth: true
            Layout.leftMargin: 12; Layout.rightMargin: 12; Layout.topMargin: 8
        }

        ListView {
            id: mobileMsgList
            Layout.fillWidth: true; Layout.fillHeight: true
            leftMargin: 12; rightMargin: 12; topMargin: 10; bottomMargin: 8
            clip: true; spacing: 5
            cacheBuffer: 2400
            model: appController.messageModel
            ScrollBar.vertical: WinDropScrollBar {}
            SmoothScrollHelper {
                id: mMsgScrollHelper
                enablePressDelay: true
            }

            onCountChanged: {
                mMsgScrollHelper.stop()
                Qt.callLater(function() { mobileMsgList.positionViewAtEnd() })
            }
            onHeightChanged: {
                mMsgScrollHelper.stop()
                Qt.callLater(function() { mobileMsgList.positionViewAtEnd() })
            }

            delegate: Item {
                id: mRow
                width: mobileMsgList.width - 24
                height: mBubble.height

                readonly property bool isSelected: root.selectedIds.indexOf(model.messageId) >= 0
                readonly property real maxW: Math.min(310, width * 0.80)
                readonly property bool showSender: !model.isOutgoing && (appController.activeChatIsBroadcast || appController.activeChatIsGroup)
                readonly property bool isImageFile: model.isFile && model.filePath.length > 0 && appController.isImagePath(model.filePath, model.content)
                readonly property var albumData: (model.isFile && !isImageFile && model.filePath.length > 0) ? appController.albumPreviewInfo(model.filePath) : ({ count: 0, paths: [], names: [] })
                readonly property bool isPhotoAlbum: albumData && albumData.count >= 2
                readonly property bool hasReplyQuote: !model.isFile && root.hasReplyHeader(model.content)
                readonly property string displayBody: hasReplyQuote ? root.replyBodyText(model.content) : model.content
                readonly property bool hasLink: !model.isFile && root.hasHttpLink(displayBody)
                readonly property real metaReserve: model.isOutgoing ? 56 : 38
                readonly property bool singleLine: !model.isFile && !hasReplyQuote && !hasLink && !showSender
                                                   && model.content.indexOf("\n") === -1
                                                   && (mMetrics.advanceWidth + metaReserve + 26) <= maxW

                TextMetrics { id: mMetrics; font.family: Theme.fontFamily; font.pixelSize: 14; text: model.content }

                // Подсветка выделенной строки сообщения
                Rectangle {
                    visible: mRow.isSelected
                    anchors.fill: parent
                    anchors.leftMargin: -6; anchors.rightMargin: -6
                    anchors.topMargin: -2; anchors.bottomMargin: -2
                    radius: 10
                    color: Qt.rgba(245/255, 166/255, 68/255, 0.16)
                    border.width: 1; border.color: Qt.rgba(245/255, 166/255, 68/255, 0.32)
                }

                // Чекбокс слева в режиме выделения
                Rectangle {
                    visible: root.selectionMode
                    width: 22; height: 22; radius: 11
                    anchors.left: parent.left; anchors.leftMargin: 2
                    anchors.verticalCenter: parent.verticalCenter
                    color: mRow.isSelected ? Theme.accentOrange : Qt.rgba(1, 1, 1, 0.06)
                    border.width: 1.5
                    border.color: mRow.isSelected ? Theme.accentGold : Theme.glassBorderHover

                    Text {
                        visible: mRow.isSelected
                        anchors.centerIn: parent; text: "✓"
                        font.family: Theme.fontFamily; font.pixelSize: 12; font.weight: Font.Bold; color: "#241407"
                    }
                }

                Rectangle {
                    id: mBubble
                    anchors.right: model.isOutgoing ? parent.right : undefined
                    anchors.left: model.isOutgoing ? undefined : parent.left
                    anchors.leftMargin: (!model.isOutgoing && root.selectionMode) ? 30 : 0
                    topLeftRadius: 16; topRightRadius: 16
                    bottomLeftRadius: model.isOutgoing ? 16 : 4
                    bottomRightRadius: model.isOutgoing ? 4 : 16
                    width: mRow.singleLine ? (mInline.implicitWidth + 24) : Math.min(mRow.maxW, Math.max(96, mStacked.implicitWidth + 24))
                    height: mRow.singleLine ? (mInline.implicitHeight + 14) : (mStacked.implicitHeight + 14)

                    gradient: Gradient {
                        orientation: Gradient.Vertical
                        GradientStop { position: 0.0; color: model.isOutgoing ? Qt.rgba(235/255, 134/255, 56/255, 0.32) : Qt.rgba(25/255, 34/255, 29/255, 0.88) }
                        GradientStop { position: 1.0; color: model.isOutgoing ? Qt.rgba(176/255, 78/255, 28/255, 0.38) : Qt.rgba(17/255, 23/255, 20/255, 0.92) }
                    }
                    border.width: 1
                    border.color: model.isOutgoing ? Qt.rgba(248/255, 179/255, 104/255, 0.38) : Qt.rgba(1, 1, 1, 0.10)

                    // Тап — открыть файл / изображение; долгое нажатие — контекстное меню
                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            if (model.isFile && model.filePath.length > 0) {
                                if (mRow.isImageFile)
                                    root.openImagePreviewRequested(model.filePath, model.content)
                                else
                                    appController.openChatFile(model.filePath, model.content)
                            }
                        }
                        onPressAndHold: {
                            mContextMenu.targetMessageId = model.messageId
                            mContextMenu.targetContent = model.content
                            mContextMenu.targetSender = model.senderName
                            mContextMenu.targetIsFile = model.isFile
                            mContextMenu.targetFilePath = model.filePath
                            mContextMenu.targetIsOutgoing = model.isOutgoing
                            mContextMenu.popup()
                        }
                    }

                    RowLayout {
                        id: mInline; visible: mRow.singleLine
                        anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 10; anchors.topMargin: 7; anchors.bottomMargin: 7
                        spacing: 8

                        Text { text: model.content; font.family: Theme.fontFamily; font.pixelSize: 14; color: Theme.textBright }

                        RowLayout {
                            Layout.alignment: Qt.AlignBottom; spacing: 3
                            Text { text: model.time; font.family: Theme.fontFamily; font.pixelSize: 10; color: model.isOutgoing ? Qt.rgba(1, 1, 1, 0.60) : Theme.textMuted }
                            Image { visible: model.isOutgoing && model.isDelivered; Layout.preferredWidth: 12; Layout.preferredHeight: 12; source: "qrc:/resources/icons/check_double.svg"; sourceSize: Qt.size(24, 24); fillMode: Image.PreserveAspectFit }
                            Image { visible: model.isOutgoing && !model.isDelivered; Layout.preferredWidth: 12; Layout.preferredHeight: 12; source: "qrc:/resources/icons/history.svg"; sourceSize: Qt.size(24, 24); fillMode: Image.PreserveAspectFit; opacity: 0.75 }
                        }
                    }

                    ColumnLayout {
                        id: mStacked; visible: !mRow.singleLine
                        anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 11; anchors.topMargin: 7; anchors.bottomMargin: 7
                        spacing: 5

                        Text { visible: mRow.showSender; text: model.senderName; font.family: Theme.fontFamily; font.pixelSize: 11; font.weight: Font.DemiBold; color: Theme.accentGold }

                        // Превью изображения прямо в пузыре чата
                        ColumnLayout {
                            visible: mRow.isImageFile
                            spacing: 4

                            Rectangle {
                                Layout.preferredWidth: Math.min(240, mRow.maxW - 24)
                                Layout.preferredHeight: mPreviewImg.status === Image.Ready && mPreviewImg.implicitWidth > 0 ? Math.max(92, Math.min(210, Layout.preferredWidth * (mPreviewImg.implicitHeight / mPreviewImg.implicitWidth))) : 150
                                radius: 10
                                clip: true
                                color: Qt.rgba(0, 0, 0, 0.28)
                                border.width: 1
                                border.color: Qt.rgba(1, 1, 1, 0.08)

                                Image {
                                    id: mPreviewImg
                                    anchors.fill: parent
                                    source: mRow.isImageFile ? appController.imagePreviewUrl(model.filePath) : ""
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                    cache: true
                                    smooth: true
                                    sourceSize.width: 480
                                    opacity: status === Image.Ready ? 1 : 0
                                    Behavior on opacity {
                                        NumberAnimation { duration: 120 }
                                    }
                                }

                                Text {
                                    visible: mPreviewImg.status === Image.Error
                                    anchors.centerIn: parent
                                    text: "Не удалось загрузить превью"
                                    font.family: Theme.fontFamily; font.pixelSize: 11; color: Theme.textMuted
                                }
                            }

                            Text {
                                text: model.content + (model.extraInfo.length > 0 ? (" • " + model.extraInfo) : "")
                                font.family: Theme.fontFamily; font.pixelSize: 11; color: Theme.accentGold
                                elide: Text.ElideMiddle; Layout.maximumWidth: Math.min(240, mRow.maxW - 24)
                            }
                        }

                        // Коллаж пачки фотографий (2 / 3 / 4+ фото с бейджем "+N")
                        ColumnLayout {
                            visible: mRow.isPhotoAlbum
                            spacing: 4

                            PhotoAlbumGrid {
                                albumInfo: mRow.albumData
                                gridWidth: Math.min(246, mRow.maxW - 24)
                                Layout.preferredWidth: gridWidth
                                Layout.preferredHeight: implicitHeight
                                onPhotoClicked: function(filePath, fileName) {
                                    root.openImagePreviewRequested(filePath, fileName)
                                }
                                onOpenAllClicked: appController.openChatFile(model.filePath, model.content)
                            }

                            Text {
                                text: model.content + (model.extraInfo.length > 0 ? (" • " + model.extraInfo) : "")
                                font.family: Theme.fontFamily; font.pixelSize: 11; color: Theme.accentGold
                                elide: Text.ElideMiddle; Layout.maximumWidth: Math.min(246, mRow.maxW - 24)
                            }
                        }

                        // Обычный файл / папка
                        Text {
                            visible: model.isFile && !mRow.isImageFile && !mRow.isPhotoAlbum
                            text: "📎 " + model.content + " (" + model.extraInfo + (model.isOutgoing && !model.isDelivered ? ", ждёт сеть" : "") + ")"
                            font.family: Theme.fontFamily; font.pixelSize: 14; color: Theme.textBright
                            wrapMode: Text.Wrap; Layout.maximumWidth: mRow.maxW - 24
                        }

                        Text {
                            visible: model.isFile && !mRow.isImageFile && !mRow.isPhotoAlbum && model.filePath.length > 0
                            text: "Нажмите, чтобы открыть"
                            font.family: Theme.fontFamily; font.pixelSize: 11; color: Theme.accentGold
                        }

                        // Цитата ответа (Reply)
                        Rectangle {
                            visible: mRow.hasReplyQuote
                            Layout.fillWidth: true
                            Layout.maximumWidth: mRow.maxW - 24
                            implicitWidth: mReplyQuoteTxt.implicitWidth + 16
                            implicitHeight: mReplyQuoteTxt.implicitHeight + 10
                            radius: 7
                            color: Qt.rgba(0, 0, 0, 0.24)

                            Rectangle {
                                anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom
                                width: 3; radius: 2; color: Theme.accentOrange
                            }

                            Text {
                                id: mReplyQuoteTxt
                                anchors.left: parent.left; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                                anchors.leftMargin: 9; anchors.rightMargin: 7
                                text: mRow.hasReplyQuote ? root.replyHeaderText(model.content) : ""
                                font.family: Theme.fontFamily; font.pixelSize: 11; color: Theme.accentGold
                                elide: Text.ElideRight
                            }
                        }

                        // Текстовое сообщение (с кликабельными ссылками)
                        Text {
                            visible: !model.isFile
                            textFormat: mRow.hasLink ? Text.StyledText : Text.PlainText
                            text: mRow.hasLink ? root.linkifyHtml(mRow.displayBody) : mRow.displayBody
                            linkColor: Theme.accentGold
                            font.family: Theme.fontFamily; font.pixelSize: 14; color: Theme.textBright
                            wrapMode: Text.Wrap; Layout.maximumWidth: mRow.maxW - 24
                            onLinkActivated: function(link) {
                                appController.openExternalLink(link)
                            }
                        }

                        RowLayout {
                            Layout.alignment: Qt.AlignRight; spacing: 3
                            Text { text: model.time; font.family: Theme.fontFamily; font.pixelSize: 10; color: model.isOutgoing ? Qt.rgba(1, 1, 1, 0.60) : Theme.textMuted }
                            Image { visible: model.isOutgoing && model.isDelivered; Layout.preferredWidth: 12; Layout.preferredHeight: 12; source: "qrc:/resources/icons/check_double.svg"; sourceSize: Qt.size(24, 24); fillMode: Image.PreserveAspectFit }
                            Image { visible: model.isOutgoing && !model.isDelivered; Layout.preferredWidth: 12; Layout.preferredHeight: 12; source: "qrc:/resources/icons/history.svg"; sourceSize: Qt.size(24, 24); fillMode: Image.PreserveAspectFit; opacity: 0.75 }
                        }
                    }
                }

                // В режиме выделения тап по любой точке строки переключает выбор
                MouseArea {
                    visible: root.selectionMode
                    anchors.fill: parent
                    z: 20
                    onClicked: root.toggleMessageSelected(model.messageId)
                }
            }
        }

        // Плашка ответа (Reply) над полем ввода
        Rectangle {
            visible: root.hasReply
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            color: Qt.rgba(18/255, 25/255, 21/255, 0.94)

            Rectangle {
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                height: 1; color: Theme.glassBorderSubtle
            }

            Rectangle {
                anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom
                anchors.leftMargin: 10; anchors.topMargin: 6; anchors.bottomMargin: 6
                width: 3; radius: 2; color: Theme.accentOrange
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20; anchors.rightMargin: 10
                spacing: 8

                ColumnLayout {
                    Layout.fillWidth: true; spacing: 1
                    Text {
                        text: "Ответ для " + root.replyAuthor
                        font.family: Theme.fontFamily; font.pixelSize: 11; font.weight: Font.DemiBold; color: Theme.accentGold
                        elide: Text.ElideRight; Layout.fillWidth: true
                    }
                    Text {
                        text: root.replySnippet
                        font.family: Theme.fontFamily; font.pixelSize: 11; color: Theme.textSecondary
                        elide: Text.ElideRight; Layout.fillWidth: true
                    }
                }

                IconActionButton {
                    implicitWidth: 26; implicitHeight: 26; iconSize: 12
                    iconSource: "qrc:/resources/icons/close.svg"
                    onClicked: root.clearReply()
                }
            }
        }

        // Нижняя строка ввода (всегда над клавиатурой): скрепка вложений слева + поле текста + кнопка отправки
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 60
            color: Qt.rgba(12/255, 16/255, 14/255, 0.90)

            Rectangle {
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                height: 1; color: Theme.glassBorderSubtle
            }

            Rectangle {
                anchors.fill: parent
                anchors.leftMargin: 10; anchors.rightMargin: 10; anchors.topMargin: 7; anchors.bottomMargin: 7
                radius: 23
                color: Qt.rgba(22/255, 30/255, 26/255, 0.94)
                border.width: 1
                border.color: mMsgInput.activeFocus ? Theme.glassBorderHover : Theme.glassBorder

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 6; anchors.rightMargin: 5
                    spacing: 6

                    // Кнопка вложений (скрепка) прямо в строке набора текста
                    Rectangle {
                        Layout.preferredWidth: 34; Layout.preferredHeight: 34; radius: 17
                        color: attachArea.pressed ? Qt.rgba(245/255, 166/255, 68/255, 0.20) : "transparent"

                        Image {
                            anchors.centerIn: parent
                            width: 18; height: 18
                            source: "qrc:/resources/icons/paperclip.svg"
                            sourceSize: Qt.size(36, 36)
                            fillMode: Image.PreserveAspectFit
                            opacity: attachArea.pressed ? 1.0 : 0.80
                            smooth: true
                        }

                        MouseArea {
                            id: attachArea
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                Qt.inputMethod.hide()
                                mobileChatFileDialog.open()
                            }
                        }
                    }

                    // Кнопка отправки целой папки (каталога)
                    Rectangle {
                        Layout.preferredWidth: 34; Layout.preferredHeight: 34; radius: 17
                        color: attachDirMobArea.pressed ? Qt.rgba(245/255, 166/255, 68/255, 0.20) : "transparent"

                        Image {
                            anchors.centerIn: parent
                            width: 18; height: 18
                            source: "qrc:/resources/icons/folder.svg"
                            sourceSize: Qt.size(36, 36)
                            fillMode: Image.PreserveAspectFit
                            opacity: attachDirMobArea.pressed ? 1.0 : 0.80
                            smooth: true
                        }

                        MouseArea {
                            id: attachDirMobArea
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                Qt.inputMethod.hide()
                                mobileChatFolderDialog.open()
                            }
                        }
                    }

                    TextInput {
                        id: mMsgInput
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        verticalAlignment: TextInput.AlignVCenter
                        color: Theme.textBright
                        font.family: Theme.fontFamily
                        font.pixelSize: 15
                        clip: true
                        onActiveFocusChanged: {
                            if (activeFocus) Qt.inputMethod.show()
                        }
                        Keys.onReturnPressed: root.sendCurrentMessage()
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "Сообщение..."
                            font.family: Theme.fontFamily
                            font.pixelSize: 15
                            color: Theme.textMuted
                            visible: !mMsgInput.text
                        }
                    }

                    Rectangle {
                        Layout.preferredWidth: 36; Layout.preferredHeight: 36; radius: 18
                        opacity: mMsgInput.text.trim().length > 0 ? 1.0 : 0.42
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0.0; color: Theme.accentOrange }
                            GradientStop { position: 1.0; color: Theme.accentCopper }
                        }
                        Image { anchors.centerIn: parent; width: 16; height: 16; source: "qrc:/resources/icons/arrow_up.svg"; sourceSize: Qt.size(32, 32); fillMode: Image.PreserveAspectFit }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: root.sendCurrentMessage()
                        }
                    }
                }
            }
        }
    }
}
