import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import WinDrop

Item {
    id: root

    signal openAddFriendRequested
    signal openCreateGroupRequested
    signal openSafetyCodeRequested
    signal openSettingsRequested
    signal openAuditRequested
    signal openImagePreviewRequested(string filePath, string fileName)

    property string replyAuthor: ""
    property string replySnippet: ""
    readonly property bool hasReply: replyAuthor.length > 0 && replySnippet.length > 0
    property var selectedIds: []
    readonly property bool selectionMode: selectedIds.length > 0
    readonly property string _chatWatch: appController.activeChatId
    on_ChatWatchChanged: {
        clearReply();
        clearSelectedMessages();
    }

    function isMessageSelected(msgId) {
        return msgId && selectedIds.indexOf(msgId) >= 0;
    }

    function toggleMessageSelected(msgId) {
        if (!msgId)
            return;
        var next = selectedIds.slice();
        var idx = next.indexOf(msgId);
        if (idx >= 0)
            next.splice(idx, 1);
        else
            next.push(msgId);
        selectedIds = next;
    }

    function clearSelectedMessages() {
        if (selectedIds.length > 0)
            selectedIds = [];
    }

    function deleteSelectedMessages() {
        if (selectedIds.length === 0)
            return;
        var toDelete = selectedIds.slice();
        selectedIds = [];
        appController.deleteMessages(toDelete);
    }

    function copySelectedMessages() {
        if (selectedIds.length === 0)
            return;
        appController.copyMessagesByIds(selectedIds);
        selectedIds = [];
    }

    Shortcut {
        sequence: "Escape"
        enabled: root.selectionMode
        onActivated: root.clearSelectedMessages()
    }

    Shortcut {
        sequence: "Delete"
        enabled: root.selectionMode
        onActivated: root.deleteSelectedMessages()
    }

    function hasReplyHeader(txt) {
        return txt && txt.indexOf("↩ ") === 0 && txt.indexOf("\n") > 0;
    }

    function replyHeaderText(txt) {
        var idx = txt.indexOf("\n");
        return idx > 2 ? txt.substring(2, idx) : "";
    }

    function replyBodyText(txt) {
        var idx = txt.indexOf("\n");
        return idx >= 0 ? txt.substring(idx + 1) : txt;
    }

    function hasHttpLink(txt) {
        return txt && /https?:\/\/[^\s<>"']+/.test(txt);
    }

    function linkifyHtml(txt) {
        if (!txt)
            return "";
        var escaped = txt.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
        var linked = escaped.replace(/(https?:\/\/[^\s<>"']+)/g, "<a href='$1' style='color:#F8B368; text-decoration:underline;'>$1</a>");
        return linked.replace(/\n/g, "<br/>");
    }

    function startReply(author, content) {
        var clean = hasReplyHeader(content) ? replyBodyText(content) : content;
        clean = clean.replace(/\r?\n/g, " ").trim();
        if (clean.length > 90)
            clean = clean.substring(0, 87) + "...";
        root.replyAuthor = author && author.length > 0 ? author : "Собеседник";
        root.replySnippet = clean;
        messageInput.forceActiveFocus();
    }

    function clearReply() {
        root.replyAuthor = "";
        root.replySnippet = "";
    }

    function sendCurrentMessage() {
        if (messageInput.text.trim().length === 0)
            return;
        if (root.hasReply) {
            appController.sendChatMessageWithReply(messageInput.text, root.replyAuthor, root.replySnippet);
            root.clearReply();
        } else {
            appController.sendChatMessage(messageInput.text);
        }
        messageInput.text = "";
    }

    Menu {
        id: msgContextMenu
        property string targetMessageId: ""
        property string targetContent: ""
        property string targetSender: ""
        property bool targetIsFile: false
        property string targetFilePath: ""
        property bool targetIsOutgoing: false

        background: Rectangle {
            implicitWidth: 200
            radius: 11
            color: Qt.rgba(18 / 255, 24 / 255, 21 / 255, 0.97)
            border.width: 1
            border.color: Theme.glassBorder
        }

        delegate: MenuItem {
            id: ctxItem
            implicitHeight: visible ? 34 : 0
            contentItem: Text {
                text: ctxItem.text
                font.family: Theme.fontFamily
                font.pixelSize: 12
                color: ctxItem.highlighted ? Theme.accentGold : Theme.textBright
                verticalAlignment: Text.AlignVCenter
                leftPadding: 6
            }
            background: Rectangle {
                radius: 7
                color: ctxItem.highlighted ? Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.16) : "transparent"
            }
        }

        MenuItem {
            text: "✓ Выделить"
            onTriggered: root.toggleMessageSelected(msgContextMenu.targetMessageId)
        }

        MenuItem {
            text: "↩ Ответить"
            onTriggered: root.startReply(msgContextMenu.targetIsOutgoing ? appController.deviceAlias : msgContextMenu.targetSender, msgContextMenu.targetContent)
        }

        MenuItem {
            text: "Копировать текст"
            onTriggered: appController.copyTextToClipboard(msgContextMenu.targetContent)
        }

        MenuItem {
            visible: msgContextMenu.targetIsFile && msgContextMenu.targetFilePath.length > 0
            text: "Открыть файл"
            onTriggered: appController.openChatFile(msgContextMenu.targetFilePath, msgContextMenu.targetContent)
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
                if (msgContextMenu.targetMessageId.length > 0)
                    appController.deleteMessages([msgContextMenu.targetMessageId]);
            }
        }

        MenuItem {
            text: "Очистить историю чата"
            onTriggered: appController.clearActiveChatHistory()
        }
    }

    FileDialog {
        id: chatFileDialog
        title: "Отправить файлы в чат"
        fileMode: FileDialog.OpenFiles
        onAccepted: appController.sendChatFiles(selectedFiles)
    }

    FolderDialog {
        id: chatFolderDialog
        title: "Отправить каталог (папку) с проверкой SHA-256"
        onAccepted: appController.sendChatFolder(selectedFolder)
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ==================== ЛЕВАЯ ПАНЕЛЬ: ЧАТЫ + ПРОФИЛЬ И НАСТРОЙКИ ВНИЗУ ====================
        Rectangle {
            Layout.preferredWidth: 282
            Layout.fillHeight: true
            color: Qt.rgba(12 / 255, 16 / 255, 14 / 255, 0.72)

            Rectangle {
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                width: 1
                color: Theme.glassBorderSubtle
            }

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                // Верхняя часть: Заголовок, Поиск и Список чатов
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.leftMargin: 12
                    Layout.rightMargin: 12
                    Layout.topMargin: 12
                    Layout.bottomMargin: 8
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Text {
                            text: "Чаты"
                            font.family: Theme.fontFamily
                            font.pixelSize: 16
                            font.weight: Font.Bold
                            color: Theme.textBright
                            Layout.fillWidth: true
                            Layout.leftMargin: 4
                        }

                        IconActionButton {
                            implicitWidth: 32
                            implicitHeight: 32
                            iconSize: 15
                            iconSource: "qrc:/resources/icons/users.svg"
                            tooltipText: "Создать группу из друзей"
                            onClicked: root.openCreateGroupRequested()
                        }

                        IconActionButton {
                            implicitWidth: 32
                            implicitHeight: 32
                            iconSize: 15
                            iconSource: "qrc:/resources/icons/user_plus.svg"
                            tooltipText: "Добавить друга"
                            onClicked: root.openAddFriendRequested()
                        }
                    }

                    // Компактный поиск
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 34
                        radius: 10
                        color: Qt.rgba(1, 1, 1, 0.045)
                        border.width: 1
                        border.color: searchInput.activeFocus ? Theme.glassBorderHover : Theme.glassBorderSubtle

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 7

                            Image {
                                Layout.preferredWidth: 14
                                Layout.preferredHeight: 14
                                source: "qrc:/resources/icons/search.svg"
                                sourceSize: Qt.size(28, 28)
                                fillMode: Image.PreserveAspectFit
                                opacity: 0.55
                                smooth: true
                            }

                            TextInput {
                                id: searchInput
                                Layout.fillWidth: true
                                color: Theme.textBright
                                selectionColor: Theme.accentCopper
                                selectedTextColor: Theme.textBright
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                clip: true
                                onTextChanged: appController.setChatFilter(text)

                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "Поиск друзей, групп, IP..."
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                    color: Theme.textMuted
                                    visible: !searchInput.text
                                }
                            }
                        }
                    }

                    // Список чатов
                    ListView {
                        id: chatListView
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 3
                        model: appController.chatModel
                        ScrollBar.vertical: WinDropScrollBar {}
                        SmoothScrollHelper {}

                        delegate: Rectangle {
                            readonly property bool selected: appController.activeChatId === model.chatId

                            width: chatListView.width
                            height: 54
                            radius: 11
                            color: selected ? Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.14) : (chatMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.05) : "transparent")
                            border.width: 1
                            border.color: selected ? Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.32) : "transparent"

                            Behavior on color {
                                enabled: appController.animationsEnabled
                                ColorAnimation {
                                    duration: 120
                                }
                            }

                            Rectangle {
                                visible: selected
                                width: 3
                                height: 22
                                radius: 2
                                anchors.left: parent.left
                                anchors.leftMargin: 3
                                anchors.verticalCenter: parent.verticalCenter
                                color: Theme.accentOrange
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 11
                                anchors.rightMargin: 10
                                spacing: 10

                                // Аватар
                                Item {
                                    Layout.preferredWidth: 36
                                    Layout.preferredHeight: 36

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: 18
                                        color: (model.isBroadcast || model.isGroup) ? Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.16) : Qt.rgba(1, 1, 1, 0.06)
                                        border.width: 1
                                        border.color: (model.isBroadcast || model.isGroup) ? Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.40) : Theme.glassBorderSubtle

                                        Image {
                                            visible: model.isBroadcast || model.isGroup
                                            anchors.centerIn: parent
                                            width: 16
                                            height: 16
                                            source: "qrc:/resources/icons/users.svg"
                                            sourceSize: Qt.size(32, 32)
                                            fillMode: Image.PreserveAspectFit
                                            smooth: true
                                        }

                                        Text {
                                            visible: !model.isBroadcast && !model.isGroup
                                            anchors.centerIn: parent
                                            text: model.avatarLetter
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 12
                                            font.weight: Font.Bold
                                            color: Theme.accentGold
                                        }
                                    }

                                    Rectangle {
                                        visible: !model.isBroadcast && model.isOnline
                                        width: 9
                                        height: 9
                                        radius: 5
                                        anchors.right: parent.right
                                        anchors.bottom: parent.bottom
                                        color: Theme.accentMint
                                        border.width: 1.5
                                        border.color: "#111614"
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 5

                                        Text {
                                            text: model.title
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 13
                                            font.weight: selected ? Font.DemiBold : Font.Medium
                                            color: selected ? Theme.textBright : Theme.textPrimary
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }

                                        Image {
                                            visible: model.isVerified
                                            Layout.preferredWidth: 13
                                            Layout.preferredHeight: 13
                                            source: "qrc:/resources/icons/shield_check.svg"
                                            sourceSize: Qt.size(26, 26)
                                            fillMode: Image.PreserveAspectFit
                                            smooth: true
                                        }

                                        Text {
                                            visible: model.lastTime.length > 0
                                            text: model.lastTime
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 10
                                            color: Theme.textMuted
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        Text {
                                            text: model.lastMessage
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 11
                                            color: Theme.textSecondary
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }

                                        Rectangle {
                                            visible: model.unreadCount > 0
                                            Layout.preferredWidth: Math.max(17, unreadTxt.implicitWidth + 8)
                                            Layout.preferredHeight: 17
                                            radius: 9
                                            color: Theme.accentOrange

                                            Text {
                                                id: unreadTxt
                                                anchors.centerIn: parent
                                                text: model.unreadCount > 99 ? "99+" : model.unreadCount
                                                font.family: Theme.fontFamily
                                                font.pixelSize: 10
                                                font.weight: Font.Bold
                                                color: "#241407"
                                            }
                                        }
                                    }
                                }
                            }

                            MouseArea {
                                id: chatMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: appController.selectChat(model.chatId)
                            }
                        }
                    }
                }

                // Нижняя карточка профиля + иконка Настроек + Аудит + Блокировка (в самом низу под чатами)
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 62
                    color: Qt.rgba(10 / 255, 14 / 255, 12 / 255, 0.72)

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        height: 1
                        color: Theme.glassBorderSubtle
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 10
                        spacing: 6

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Text {
                                text: appController.deviceAlias
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                                color: Theme.textBright
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }

                            Text {
                                text: appController.myDeviceId
                                font.family: Theme.fontFamily
                                font.pixelSize: 10
                                font.weight: Font.Medium
                                color: idCopyArea.containsMouse ? Theme.accentGoldBright : Theme.accentGold

                                MouseArea {
                                    id: idCopyArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: appController.copyDeviceId()
                                }
                            }
                        }

                        IconActionButton {
                            implicitWidth: 31
                            implicitHeight: 31
                            iconSize: 15
                            iconSource: "qrc:/resources/icons/history.svg"
                            tooltipText: "Журнал аудита"
                            onClicked: root.openAuditRequested()
                        }

                        IconActionButton {
                            implicitWidth: 31
                            implicitHeight: 31
                            iconSize: 15
                            iconSource: "qrc:/resources/icons/settings.svg"
                            tooltipText: "Настройки"
                            onClicked: root.openSettingsRequested()
                        }

                        IconActionButton {
                            implicitWidth: 31
                            implicitHeight: 31
                            iconSize: 14
                            iconSource: "qrc:/resources/icons/lock.svg"
                            tooltipText: "Заблокировать профиль"
                            onClicked: appController.lockProfile()
                        }
                    }
                }
            }
        }

        // ==================== ПРАВАЯ ПАНЕЛЬ: ОКНО ПЕРЕПИСКИ ====================
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // Шапка активного чата
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 54
                color: Qt.rgba(12 / 255, 16 / 255, 14 / 255, 0.48)

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: Theme.glassBorderSubtle
                }

                RowLayout {
                    visible: !root.selectionMode
                    anchors.fill: parent
                    anchors.leftMargin: 18
                    anchors.rightMargin: 16
                    spacing: 10

                    Rectangle {
                        Layout.preferredWidth: 34
                        Layout.preferredHeight: 34
                        radius: 17
                        color: (appController.activeChatIsBroadcast || appController.activeChatIsGroup) ? Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.16) : Qt.rgba(1, 1, 1, 0.06)
                        border.width: 1
                        border.color: (appController.activeChatIsBroadcast || appController.activeChatIsGroup) ? Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.40) : Theme.glassBorderSubtle

                        Image {
                            visible: appController.activeChatIsBroadcast || appController.activeChatIsGroup
                            anchors.centerIn: parent
                            width: 16
                            height: 16
                            source: "qrc:/resources/icons/users.svg"
                            sourceSize: Qt.size(32, 32)
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                        }

                        Text {
                            visible: !appController.activeChatIsBroadcast && !appController.activeChatIsGroup
                            anchors.centerIn: parent
                            text: appController.activeChatAvatar
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            font.weight: Font.Bold
                            color: Theme.accentGold
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1

                        Text {
                            text: appController.activeChatTitle
                            font.family: Theme.fontFamily
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            color: Theme.textBright
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        RowLayout {
                            spacing: 5

                            Rectangle {
                                Layout.preferredWidth: 6
                                Layout.preferredHeight: 6
                                radius: 3
                                color: appController.activeChatOnline ? Theme.accentMint : Theme.textMuted
                            }

                            Text {
                                text: (appController.activeChatIsBroadcast || appController.activeChatIsGroup) ? appController.activeChatSubtitle : ((appController.activeChatOnline ? "в сети" : "не в сети") + " • " + appController.activeChatSubtitle)
                                font.family: Theme.fontFamily
                                font.pixelSize: 11
                                color: Theme.textSecondary
                                elide: Text.ElideRight
                            }
                        }
                    }

                    // Кнопка "+ В друзья" в 1 клик для новых узлов в локальной сети
                    Rectangle {
                        visible: !appController.activeChatIsBroadcast && !appController.activeChatIsGroup && !appController.activeChatIsFriend
                        implicitWidth: addFrRow.implicitWidth + 20
                        implicitHeight: 30
                        radius: 15
                        color: addFrArea.containsMouse ? Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.22) : Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.12)
                        border.width: 1
                        border.color: Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.45)

                        RowLayout {
                            id: addFrRow
                            anchors.centerIn: parent
                            spacing: 5

                            Image {
                                Layout.preferredWidth: 13
                                Layout.preferredHeight: 13
                                source: "qrc:/resources/icons/user_plus.svg"
                                sourceSize: Qt.size(26, 26)
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                            }

                            Text {
                                text: "В друзья"
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                color: Theme.accentGold
                            }
                        }

                        MouseArea {
                            id: addFrArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: appController.promoteActiveChatToFriend()
                        }
                    }

                    IconActionButton {
                        visible: !appController.activeChatIsBroadcast && !appController.activeChatIsGroup && appController.activeChatHasPublicKey
                        implicitWidth: 32
                        implicitHeight: 32
                        iconSize: 15
                        iconSource: appController.activeChatVerified ? "qrc:/resources/icons/shield_check.svg" : "qrc:/resources/icons/shield.svg"
                        tooltipText: appController.activeChatVerified ? "Ключ подтверждён • Код безопасности" : "Проверить 6-значный код безопасности (TOFU)"
                        onClicked: root.openSafetyCodeRequested()
                    }

                    IconActionButton {
                        implicitWidth: 32
                        implicitHeight: 32
                        iconSize: 15
                        iconSource: "qrc:/resources/icons/folder.svg"
                        tooltipText: appController.activeChatIsGroup ? "Отправить папку (каталог) всей группе" : "Отправить папку (каталог) с проверкой SHA-256"
                        onClicked: chatFolderDialog.open()
                    }

                    IconActionButton {
                        implicitWidth: 32
                        implicitHeight: 32
                        iconSize: 15
                        iconSource: "qrc:/resources/icons/paperclip.svg"
                        tooltipText: appController.activeChatIsGroup ? "Отправить файлы всей группе" : "Отправить файлы"
                        onClicked: chatFileDialog.open()
                    }

                    IconActionButton {
                        visible: appController.activeChatIsFriend || appController.activeChatIsGroup
                        implicitWidth: 32
                        implicitHeight: 32
                        iconSize: 14
                        iconSource: "qrc:/resources/icons/trash.svg"
                        tooltipText: appController.activeChatIsGroup ? "Удалить группу" : "Удалить из друзей"
                        onClicked: appController.removeFriend(appController.activeChatId)
                    }
                }

                // Панель действий при выделении сообщений
                RowLayout {
                    visible: root.selectionMode
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 16
                    spacing: 10

                    IconActionButton {
                        implicitWidth: 32
                        implicitHeight: 32
                        iconSize: 13
                        iconSource: "qrc:/resources/icons/close.svg"
                        tooltipText: "Отменить выделение (Esc)"
                        onClicked: root.clearSelectedMessages()
                    }

                    Text {
                        text: "Выбрано: " + root.selectedIds.length
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        color: Theme.textBright
                        Layout.fillWidth: true
                    }

                    Rectangle {
                        implicitWidth: copySelTxt.implicitWidth + 24
                        implicitHeight: 30
                        radius: 15
                        color: copySelArea.containsMouse ? Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.22) : Qt.rgba(1, 1, 1, 0.08)
                        border.width: 1
                        border.color: Theme.glassBorder

                        Text {
                            id: copySelTxt
                            anchors.centerIn: parent
                            text: "Копировать"
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            color: Theme.textBright
                        }

                        MouseArea {
                            id: copySelArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.copySelectedMessages()
                        }
                    }

                    Rectangle {
                        implicitWidth: delSelRow.implicitWidth + 22
                        implicitHeight: 30
                        radius: 15
                        color: delSelArea.containsMouse ? Qt.rgba(232 / 255, 93 / 255, 74 / 255, 0.34) : Qt.rgba(232 / 255, 93 / 255, 74 / 255, 0.20)
                        border.width: 1
                        border.color: Qt.rgba(232 / 255, 93 / 255, 74 / 255, 0.55)

                        RowLayout {
                            id: delSelRow
                            anchors.centerIn: parent
                            spacing: 6

                            Image {
                                Layout.preferredWidth: 13
                                Layout.preferredHeight: 13
                                source: "qrc:/resources/icons/trash.svg"
                                sourceSize: Qt.size(26, 26)
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                            }

                            Text {
                                text: "Удалить (" + root.selectedIds.length + ")"
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                color: "#FF9A8B"
                            }
                        }

                        MouseArea {
                            id: delSelArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.deleteSelectedMessages()
                        }
                    }
                }
            }

            // Встроенная карточка прогресса передачи файла
            TransferCard {
                Layout.fillWidth: true
                Layout.leftMargin: 18
                Layout.rightMargin: 18
                Layout.topMargin: 10
            }

            // Область сообщений
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                ColumnLayout {
                    visible: appController.messageModel.count === 0
                    anchors.centerIn: parent
                    spacing: 9

                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: 48
                        Layout.preferredHeight: 48
                        radius: 24
                        color: Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.09)
                        border.width: 1
                        border.color: Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.28)

                        Image {
                            anchors.centerIn: parent
                            width: 22
                            height: 22
                            source: "qrc:/resources/icons/chat.svg"
                            sourceSize: Qt.size(44, 44)
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                        }
                    }

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: appController.activeChatIsBroadcast ? "Общий чат локальной сети" : (appController.activeChatIsGroup ? ("Группа «" + appController.activeChatTitle + "»") : ("Диалог с " + appController.activeChatTitle))
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        color: Theme.textBright
                    }

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        horizontalAlignment: Text.AlignHCenter
                        text: "Перетащите сюда файл или целую папку, либо напишите сообщение.\nКаталоги передаются потоково с проверкой SHA-256 каждого файла."
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        color: Theme.textSecondary
                    }
                }

                ListView {
                    id: messagesListView
                    anchors.fill: parent
                    anchors.leftMargin: 18
                    anchors.rightMargin: 18
                    anchors.topMargin: 12
                    anchors.bottomMargin: 8
                    clip: true
                    spacing: 5
                    cacheBuffer: 2400
                    model: appController.messageModel
                    ScrollBar.vertical: WinDropScrollBar {}
                    SmoothScrollHelper {
                        id: msgScrollHelper
                    }

                    header: Item {
                        width: messagesListView.width
                        height: appController.messageModel.count > 0 ? 34 : 0
                        visible: appController.messageModel.count > 0

                        Rectangle {
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.top: parent.top
                            width: dateLabel.implicitWidth + 22
                            height: 22
                            radius: 11
                            color: Qt.rgba(14 / 255, 19 / 255, 16 / 255, 0.72)
                            border.width: 1
                            border.color: Theme.glassBorderSubtle

                            Text {
                                id: dateLabel
                                anchors.centerIn: parent
                                text: "Сегодня"
                                font.family: Theme.fontFamily
                                font.pixelSize: 11
                                font.weight: Font.Medium
                                color: Theme.textSecondary
                            }
                        }
                    }

                    onCountChanged: {
                        msgScrollHelper.stop();
                        Qt.callLater(function () {
                            messagesListView.positionViewAtEnd();
                        });
                    }

                    delegate: Item {
                        id: msgRow
                        width: messagesListView.width
                        height: bubble.height

                        readonly property bool isSelected: root.selectedIds.indexOf(model.messageId) >= 0
                        readonly property real maxBubbleWidth: Math.min(420, messagesListView.width * 0.70)
                        readonly property bool showSenderHeader: !model.isOutgoing && (appController.activeChatIsBroadcast || appController.activeChatIsGroup)
                        readonly property bool isImageFile: model.isFile && model.filePath.length > 0 && appController.isImagePath(model.filePath, model.content)
                        readonly property var albumData: (model.isFile && !isImageFile && model.filePath.length > 0) ? appController.albumPreviewInfo(model.filePath) : ({ count: 0, paths: [], names: [] })
                        readonly property bool isPhotoAlbum: albumData && albumData.count >= 2
                        readonly property bool hasReplyQuote: !model.isFile && root.hasReplyHeader(model.content)
                        readonly property string displayBody: hasReplyQuote ? root.replyBodyText(model.content) : model.content
                        readonly property bool hasLink: !model.isFile && root.hasHttpLink(displayBody)
                        readonly property real metaReserve: model.isOutgoing ? 58 : 38
                        readonly property bool isCompactSingleLine: !model.isFile && !hasReplyQuote && !hasLink && !showSenderHeader && model.content.indexOf("\n") === -1 && (textMeasure.advanceWidth + metaReserve + 26) <= maxBubbleWidth

                        TextMetrics {
                            id: textMeasure
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            text: model.content
                        }

                        // Подсветка выделенной строки сообщения
                        Rectangle {
                            visible: msgRow.isSelected
                            anchors.fill: parent
                            anchors.leftMargin: -6
                            anchors.rightMargin: -6
                            anchors.topMargin: -2
                            anchors.bottomMargin: -2
                            radius: 10
                            color: Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.14)
                            border.width: 1
                            border.color: Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.30)
                        }

                        // Чекбокс слева в режиме выделения
                        Rectangle {
                            visible: root.selectionMode
                            width: 20
                            height: 20
                            radius: 10
                            anchors.left: parent.left
                            anchors.leftMargin: 2
                            anchors.verticalCenter: parent.verticalCenter
                            color: msgRow.isSelected ? Theme.accentOrange : Qt.rgba(1, 1, 1, 0.06)
                            border.width: 1.5
                            border.color: msgRow.isSelected ? Theme.accentGold : Theme.glassBorderHover

                            Text {
                                visible: msgRow.isSelected
                                anchors.centerIn: parent
                                text: "✓"
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                font.weight: Font.Bold
                                color: "#241407"
                            }
                        }

                        Rectangle {
                            id: bubble
                            anchors.right: model.isOutgoing ? parent.right : undefined
                            anchors.left: model.isOutgoing ? undefined : parent.left
                            anchors.leftMargin: (!model.isOutgoing && root.selectionMode) ? 30 : 0

                            topLeftRadius: 15
                            topRightRadius: 15
                            bottomLeftRadius: model.isOutgoing ? 15 : 4
                            bottomRightRadius: model.isOutgoing ? 4 : 15

                            width: msgRow.isCompactSingleLine ? (inlineRow.implicitWidth + 24) : Math.min(msgRow.maxBubbleWidth, Math.max(96, stackedCol.implicitWidth + 24))
                            height: msgRow.isCompactSingleLine ? (inlineRow.implicitHeight + 14) : (stackedCol.implicitHeight + 14)

                            gradient: Gradient {
                                orientation: Gradient.Vertical
                                GradientStop {
                                    position: 0.0
                                    color: model.isOutgoing ? Qt.rgba(235 / 255, 134 / 255, 56 / 255, 0.30) : Qt.rgba(25 / 255, 34 / 255, 29 / 255, 0.86)
                                }
                                GradientStop {
                                    position: 1.0
                                    color: model.isOutgoing ? Qt.rgba(176 / 255, 78 / 255, 28 / 255, 0.36) : Qt.rgba(17 / 255, 23 / 255, 20 / 255, 0.90)
                                }
                            }

                            border.width: 1
                            border.color: model.isOutgoing ? Qt.rgba(248 / 255, 179 / 255, 104 / 255, 0.36) : Qt.rgba(1, 1, 1, 0.09)

                            // ПКМ — контекстное меню на любом сообщении
                            MouseArea {
                                anchors.fill: parent
                                acceptedButtons: Qt.RightButton
                                onClicked: {
                                    msgContextMenu.targetMessageId = model.messageId;
                                    msgContextMenu.targetContent = model.content;
                                    msgContextMenu.targetSender = model.senderName;
                                    msgContextMenu.targetIsFile = model.isFile;
                                    msgContextMenu.targetFilePath = model.filePath;
                                    msgContextMenu.targetIsOutgoing = model.isOutgoing;
                                    msgContextMenu.popup();
                                }
                            }

                            // ЛКМ — открыть файл или полноэкранный просмотр изображения
                            MouseArea {
                                visible: model.isFile && model.filePath.length > 0
                                anchors.fill: parent
                                acceptedButtons: Qt.LeftButton
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (msgRow.isImageFile)
                                        root.openImagePreviewRequested(model.filePath, model.content);
                                    else
                                        appController.openChatFile(model.filePath, model.content);
                                }
                            }

                            // Компактная одна строка
                            RowLayout {
                                id: inlineRow
                                visible: msgRow.isCompactSingleLine
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 10
                                anchors.topMargin: 7
                                anchors.bottomMargin: 7
                                spacing: 8

                                Text {
                                    text: model.content
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 13
                                    color: Theme.textBright
                                }

                                RowLayout {
                                    Layout.alignment: Qt.AlignBottom
                                    spacing: 3

                                    Text {
                                        text: model.time
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 10
                                        color: model.isOutgoing ? Qt.rgba(1, 1, 1, 0.58) : Theme.textMuted
                                    }

                                    Image {
                                        visible: model.isOutgoing && model.isDelivered
                                        Layout.preferredWidth: 12
                                        Layout.preferredHeight: 12
                                        source: "qrc:/resources/icons/check_double.svg"
                                        sourceSize: Qt.size(24, 24)
                                        fillMode: Image.PreserveAspectFit
                                    }

                                    Image {
                                        visible: model.isOutgoing && !model.isDelivered
                                        Layout.preferredWidth: 12
                                        Layout.preferredHeight: 12
                                        source: "qrc:/resources/icons/history.svg"
                                        sourceSize: Qt.size(24, 24)
                                        fillMode: Image.PreserveAspectFit
                                        opacity: 0.75
                                    }
                                }
                            }

                            // Многострочный / файл / изображение / ответ
                            ColumnLayout {
                                id: stackedCol
                                visible: !msgRow.isCompactSingleLine
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 11
                                anchors.topMargin: 7
                                anchors.bottomMargin: 7
                                spacing: 5

                                Text {
                                    visible: msgRow.showSenderHeader
                                    text: model.senderName
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    color: Theme.accentGold
                                }

                                // Встроенное превью изображения
                                ColumnLayout {
                                    visible: msgRow.isImageFile
                                    spacing: 5

                                    Rectangle {
                                        Layout.preferredWidth: Math.min(260, msgRow.maxBubbleWidth - 24)
                                        Layout.preferredHeight: previewImg.status === Image.Ready && previewImg.implicitWidth > 0 ? Math.max(96, Math.min(220, Layout.preferredWidth * (previewImg.implicitHeight / previewImg.implicitWidth))) : 156
                                        radius: 10
                                        clip: true
                                        color: Qt.rgba(0, 0, 0, 0.28)
                                        border.width: 1
                                        border.color: Qt.rgba(1, 1, 1, 0.08)

                                        Image {
                                            id: previewImg
                                            anchors.fill: parent
                                            source: msgRow.isImageFile ? appController.imagePreviewUrl(model.filePath) : ""
                                            fillMode: Image.PreserveAspectCrop
                                            asynchronous: true
                                            cache: true
                                            smooth: true
                                            sourceSize.width: 520
                                            opacity: status === Image.Ready ? 1 : 0
                                            Behavior on opacity {
                                                NumberAnimation { duration: 120 }
                                            }
                                        }

                                        Text {
                                            visible: previewImg.status === Image.Error
                                            anchors.centerIn: parent
                                            text: "Не удалось загрузить превью"
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 11
                                            color: Theme.textMuted
                                        }
                                    }

                                    Text {
                                        text: model.content + (model.extraInfo.length > 0 ? (" • " + model.extraInfo) : "")
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 11
                                        color: Theme.accentGold
                                        elide: Text.ElideMiddle
                                        Layout.maximumWidth: Math.min(260, msgRow.maxBubbleWidth - 24)
                                    }
                                }

                                // Коллаж пачки фотографий (2 / 3 / 4+ фото с бейджем "+N")
                                ColumnLayout {
                                    visible: msgRow.isPhotoAlbum
                                    spacing: 5

                                    PhotoAlbumGrid {
                                        albumInfo: msgRow.albumData
                                        gridWidth: Math.min(276, msgRow.maxBubbleWidth - 24)
                                        Layout.preferredWidth: gridWidth
                                        Layout.preferredHeight: implicitHeight
                                        onPhotoClicked: function(filePath, fileName) {
                                            root.openImagePreviewRequested(filePath, fileName);
                                        }
                                        onOpenAllClicked: appController.openChatFile(model.filePath, model.content)
                                    }

                                    Text {
                                        text: model.content + (model.extraInfo.length > 0 ? (" • " + model.extraInfo) : "")
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 11
                                        color: Theme.accentGold
                                        elide: Text.ElideMiddle
                                        Layout.maximumWidth: Math.min(276, msgRow.maxBubbleWidth - 24)
                                    }
                                }

                                // Обычный файл / папка
                                RowLayout {
                                    visible: model.isFile && !msgRow.isImageFile && !msgRow.isPhotoAlbum
                                    spacing: 9

                                    Rectangle {
                                        Layout.preferredWidth: 32
                                        Layout.preferredHeight: 32
                                        radius: 9
                                        color: Qt.rgba(1, 1, 1, 0.08)

                                        Image {
                                            anchors.centerIn: parent
                                            width: 16
                                            height: 16
                                            source: "qrc:/resources/icons/file.svg"
                                            sourceSize: Qt.size(32, 32)
                                            fillMode: Image.PreserveAspectFit
                                        }
                                    }

                                    ColumnLayout {
                                        spacing: 1
                                        Text {
                                            text: model.content
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 13
                                            font.weight: Font.Medium
                                            color: Theme.textBright
                                            elide: Text.ElideMiddle
                                            Layout.maximumWidth: msgRow.maxBubbleWidth - 82
                                        }
                                        Text {
                                            text: model.extraInfo + (model.isOutgoing && !model.isDelivered ? " • ожидает сеть" : " • нажмите, чтобы открыть")
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 11
                                            color: Theme.accentGold
                                        }
                                    }
                                }

                                // Цитата ответа (Reply)
                                Rectangle {
                                    visible: msgRow.hasReplyQuote
                                    Layout.fillWidth: true
                                    Layout.maximumWidth: msgRow.maxBubbleWidth - 24
                                    implicitWidth: replyQuoteTxt.implicitWidth + 16
                                    implicitHeight: replyQuoteTxt.implicitHeight + 10
                                    radius: 7
                                    color: Qt.rgba(0, 0, 0, 0.24)

                                    Rectangle {
                                        anchors.left: parent.left
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        width: 3
                                        radius: 2
                                        color: Theme.accentOrange
                                    }

                                    Text {
                                        id: replyQuoteTxt
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.leftMargin: 9
                                        anchors.rightMargin: 7
                                        text: msgRow.hasReplyQuote ? root.replyHeaderText(model.content) : ""
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 11
                                        color: Theme.accentGold
                                        elide: Text.ElideRight
                                    }
                                }

                                // Текст сообщения (с кликабельными ссылками)
                                Text {
                                    visible: !model.isFile
                                    textFormat: msgRow.hasLink ? Text.StyledText : Text.PlainText
                                    text: msgRow.hasLink ? root.linkifyHtml(msgRow.displayBody) : msgRow.displayBody
                                    linkColor: Theme.accentGold
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 13
                                    lineHeight: 1.25
                                    color: Theme.textBright
                                    wrapMode: Text.Wrap
                                    Layout.maximumWidth: msgRow.maxBubbleWidth - 24
                                    onLinkActivated: function (link) {
                                        appController.openExternalLink(link);
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        acceptedButtons: Qt.NoButton
                                        cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor
                                    }
                                }

                                RowLayout {
                                    Layout.alignment: Qt.AlignRight
                                    spacing: 3

                                    Text {
                                        text: model.time
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 10
                                        color: model.isOutgoing ? Qt.rgba(1, 1, 1, 0.58) : Theme.textMuted
                                    }

                                    Image {
                                        visible: model.isOutgoing && model.isDelivered
                                        Layout.preferredWidth: 12
                                        Layout.preferredHeight: 12
                                        source: "qrc:/resources/icons/check_double.svg"
                                        sourceSize: Qt.size(24, 24)
                                        fillMode: Image.PreserveAspectFit
                                    }

                                    Image {
                                        visible: model.isOutgoing && !model.isDelivered
                                        Layout.preferredWidth: 12
                                        Layout.preferredHeight: 12
                                        source: "qrc:/resources/icons/history.svg"
                                        sourceSize: Qt.size(24, 24)
                                        fillMode: Image.PreserveAspectFit
                                        opacity: 0.75
                                    }
                                }
                            }
                        }

                        // В режиме выделения клик по любой точке строки переключает выбор
                        MouseArea {
                            visible: root.selectionMode
                            anchors.fill: parent
                            z: 20
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.toggleMessageSelected(model.messageId)
                        }
                    }
                }
            }

            // Плашка ответа (Reply) над полем ввода
            Rectangle {
                visible: root.hasReply
                Layout.fillWidth: true
                Layout.leftMargin: 18
                Layout.rightMargin: 18
                Layout.topMargin: 4
                Layout.preferredHeight: 38
                radius: 10
                color: Qt.rgba(18 / 255, 25 / 255, 21 / 255, 0.90)
                border.width: 1
                border.color: Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.32)

                Rectangle {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.margins: 5
                    width: 3
                    radius: 2
                    color: Theme.accentOrange
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 8
                    spacing: 8

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Text {
                            text: "Ответ для " + root.replyAuthor
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            color: Theme.accentGold
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        Text {
                            text: root.replySnippet
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                            color: Theme.textSecondary
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }

                    IconActionButton {
                        implicitWidth: 24
                        implicitHeight: 24
                        iconSize: 11
                        iconSource: "qrc:/resources/icons/close.svg"
                        tooltipText: "Отменить ответ"
                        onClicked: root.clearReply()
                    }
                }
            }

            // Панель ввода сообщения
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 60

                Rectangle {
                    anchors.fill: parent
                    anchors.leftMargin: 18
                    anchors.rightMargin: 18
                    anchors.topMargin: 6
                    anchors.bottomMargin: 12
                    radius: 21
                    color: Qt.rgba(16 / 255, 22 / 255, 19 / 255, 0.88)
                    border.width: 1
                    border.color: messageInput.activeFocus ? Theme.glassBorderHover : Theme.glassBorder

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 6
                        anchors.rightMargin: 5
                        spacing: 6

                        Rectangle {
                            Layout.preferredWidth: 32
                            Layout.preferredHeight: 32
                            radius: 16
                            color: attachArea.containsMouse ? Qt.rgba(1, 1, 1, 0.09) : "transparent"

                            Image {
                                anchors.centerIn: parent
                                width: 16
                                height: 16
                                source: "qrc:/resources/icons/paperclip.svg"
                                sourceSize: Qt.size(32, 32)
                                fillMode: Image.PreserveAspectFit
                                opacity: 0.85
                                smooth: true
                            }

                            MouseArea {
                                id: attachArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: chatFileDialog.open()
                            }
                        }

                        Rectangle {
                            Layout.preferredWidth: 32
                            Layout.preferredHeight: 32
                            radius: 16
                            color: attachDirArea.containsMouse ? Qt.rgba(1, 1, 1, 0.09) : "transparent"

                            Image {
                                anchors.centerIn: parent
                                width: 16
                                height: 16
                                source: "qrc:/resources/icons/folder.svg"
                                sourceSize: Qt.size(32, 32)
                                fillMode: Image.PreserveAspectFit
                                opacity: 0.85
                                smooth: true
                            }

                            MouseArea {
                                id: attachDirArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: chatFolderDialog.open()
                            }
                        }

                        // Быстрая отправка буфера обмена (текст / ссылка / скриншот) в 1 клик
                        Rectangle {
                            Layout.preferredWidth: 32
                            Layout.preferredHeight: 32
                            radius: 16
                            color: clipSendArea.containsMouse ? Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.16) : "transparent"

                            Image {
                                anchors.centerIn: parent
                                width: 16
                                height: 16
                                source: "qrc:/resources/icons/paste.svg"
                                sourceSize: Qt.size(32, 32)
                                fillMode: Image.PreserveAspectFit
                                opacity: 0.88
                                smooth: true
                            }

                            MouseArea {
                                id: clipSendArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: appController.sendClipboardNow()
                            }

                            ToolTip.visible: clipSendArea.containsMouse
                            ToolTip.delay: 350
                            ToolTip.text: "Отправить текст или картинку из буфера обмена"
                        }

                        TextInput {
                            id: messageInput
                            Layout.fillWidth: true
                            color: Theme.textBright
                            selectionColor: Theme.accentCopper
                            selectedTextColor: Theme.textBright
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            clip: true

                            Keys.onPressed: function (event) {
                                if (event.matches(StandardKey.Paste)) {
                                    if (appController.pasteImageFromClipboard()) {
                                        event.accepted = true;
                                    }
                                }
                            }

                            Keys.onReturnPressed: root.sendCurrentMessage()

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: appController.activeChatIsBroadcast ? "Сообщение в общий чат..." : (appController.activeChatIsGroup ? ("Написать в группу" + appController.activeChatTitle + "...") : ("Написать " + appController.activeChatTitle + "..."))
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                color: Theme.textMuted
                                visible: !messageInput.text
                            }
                        }

                        Rectangle {
                            readonly property bool hasText: messageInput.text.trim().length > 0
                            Layout.preferredWidth: 32
                            Layout.preferredHeight: 32
                            radius: 16
                            opacity: hasText ? 1.0 : 0.40
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop {
                                    position: 0.0
                                    color: sendBtnArea.containsMouse ? "#FFB75E" : Theme.accentOrange
                                }
                                GradientStop {
                                    position: 1.0
                                    color: sendBtnArea.containsMouse ? "#ED7B38" : Theme.accentCopper
                                }
                            }

                            Image {
                                anchors.centerIn: parent
                                width: 15
                                height: 15
                                source: "qrc:/resources/icons/arrow_up.svg"
                                sourceSize: Qt.size(30, 30)
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                            }

                            MouseArea {
                                id: sendBtnArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.sendCurrentMessage()
                            }
                        }
                    }
                }
            }
        }
    }
}
