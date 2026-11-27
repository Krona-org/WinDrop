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
                        boundsBehavior: Flickable.StopAtBounds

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
                    model: appController.messageModel
                    boundsBehavior: Flickable.StopAtBounds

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
                        Qt.callLater(function () {
                            messagesListView.positionViewAtEnd();
                        });
                    }

                    delegate: Item {
                        id: msgRow
                        width: messagesListView.width
                        height: bubble.height

                        readonly property real maxBubbleWidth: Math.min(420, messagesListView.width * 0.70)
                        readonly property bool showSenderHeader: !model.isOutgoing && (appController.activeChatIsBroadcast || appController.activeChatIsGroup)
                        readonly property real metaReserve: model.isOutgoing ? 58 : 38
                        readonly property bool isCompactSingleLine: !model.isFile && !showSenderHeader && model.content.indexOf("\n") === -1 && (textMeasure.advanceWidth + metaReserve + 26) <= maxBubbleWidth

                        TextMetrics {
                            id: textMeasure
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            text: model.content
                        }

                        Rectangle {
                            id: bubble
                            anchors.right: model.isOutgoing ? parent.right : undefined
                            anchors.left: model.isOutgoing ? undefined : parent.left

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

                            MouseArea {
                                visible: model.isFile && model.filePath.length > 0
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: appController.openChatFile(model.filePath, model.content)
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

                            // Многострочный / файл
                            ColumnLayout {
                                id: stackedCol
                                visible: !msgRow.isCompactSingleLine
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 11
                                anchors.topMargin: 7
                                anchors.bottomMargin: 7
                                spacing: 4

                                Text {
                                    visible: msgRow.showSenderHeader
                                    text: model.senderName
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    color: Theme.accentGold
                                }

                                RowLayout {
                                    visible: model.isFile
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

                                Text {
                                    visible: !model.isFile
                                    text: model.content
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 13
                                    lineHeight: 1.25
                                    color: Theme.textBright
                                    wrapMode: Text.Wrap
                                    Layout.maximumWidth: msgRow.maxBubbleWidth - 24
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

                        TextInput {
                            id: messageInput
                            Layout.fillWidth: true
                            color: Theme.textBright
                            selectionColor: Theme.accentCopper
                            selectedTextColor: Theme.textBright
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            clip: true

                            Keys.onReturnPressed: {
                                if (text.trim().length > 0) {
                                    appController.sendChatMessage(text);
                                    text = "";
                                }
                            }

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: appController.activeChatIsBroadcast ? "Сообщение в общий чат..." : (appController.activeChatIsGroup ? ("Написать в группу «" + appController.activeChatTitle + "»...") : ("Написать " + appController.activeChatTitle + "..."))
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
                                onClicked: {
                                    if (messageInput.text.trim().length > 0) {
                                        appController.sendChatMessage(messageInput.text);
                                        messageInput.text = "";
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
