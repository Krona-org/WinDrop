import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects
import WinDrop

ApplicationWindow {
    id: win
    visible: true
    width: 1020
    height: 680
    minimumWidth: 800
    minimumHeight: 540
    title: "WinDrop"
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint

    // 0 = Чат (главный экран), 1 = Настройки
    property int currentTab: 0
    property int addFriendMode: 0
    property var selectedGroupMembers: []

    property bool lightboxVisible: false
    property string lightboxFilePath: ""
    property string lightboxTitle: ""
    property url lightboxSource: ""

    readonly property bool isMaximized: win.visibility === Window.Maximized
    readonly property int cornerRadius: isMaximized ? 0 : 14

    function openLightbox(filePath, title) {
        win.lightboxFilePath = filePath;
        win.lightboxTitle = title;
        win.lightboxSource = AppController.imagePreviewUrl(filePath);
        win.lightboxVisible = true;
    }

    function closeLightbox() {
        win.lightboxVisible = false;
        win.lightboxSource = "";
    }

    onClosing: function(close) {
        close.accepted = false;
        win.hide();
    }

    Shortcut {
        sequence: "Escape"
        enabled: win.lightboxVisible
        onActivated: win.closeLightbox()
    }

    onCurrentTabChanged: AppController.setCurrentTabIndex(currentTab)

    function toggleGroupMember(cid) {
        var list = win.selectedGroupMembers.slice();
        var idx = list.indexOf(cid);
        if (idx >= 0)
            list.splice(idx, 1);
        else
            list.push(cid);
        win.selectedGroupMembers = list;
    }

    Connections {
        target: AppController

        function onNotificationRequested(title, message, isError) {
            notifDialog.titleText = title;
            notifText.text = message;
            notifDialog.open();
        }

        function onIncomingPromptChanged() {
            if (AppController.incomingPromptVisible) {
                incomingDialog.open();
            } else {
                incomingDialog.close();
            }
        }
    }

    component WindowControlBtn: Rectangle {
        property url iconSource
        property bool isClose: false
        signal clicked

        width: 26
        height: 20
        radius: 5
        color: btnArea.containsMouse ? (isClose ? "#E81123" : Qt.rgba(1, 1, 1, 0.14)) : "transparent"
        border.width: btnArea.containsMouse ? 1 : 0
        border.color: isClose ? "#E81123" : Qt.rgba(1, 1, 1, 0.18)

        Behavior on color {
            enabled: AppController.animationsEnabled
            ColorAnimation {
                duration: 120
            }
        }

        Image {
            anchors.centerIn: parent
            width: 10
            height: 10
            source: iconSource
            sourceSize: Qt.size(20, 20)
            fillMode: Image.PreserveAspectFit
            smooth: true
        }

        MouseArea {
            id: btnArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: parent.clicked()
        }
    }

    Item {
        id: rootFrame
        anchors.fill: parent

        Rectangle {
            id: windowMask
            anchors.fill: parent
            radius: win.cornerRadius
            visible: false
            layer.enabled: true
        }

        Item {
            id: bgLayer
            anchors.fill: parent
            visible: false

            Image {
                anchors.fill: parent
                source: "qrc:/resources/images/autumn_bg.jpg"
                fillMode: Image.PreserveAspectCrop
                smooth: true
            }

            Rectangle {
                anchors.fill: parent
                color: Qt.rgba(10 / 255, 14 / 255, 12 / 255, 170 / 255)
            }
        }

        MultiEffect {
            anchors.fill: parent
            source: bgLayer
            maskEnabled: true
            maskSource: windowMask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // 1. ВЕРХНЯЯ ПОЛОСА (Компактный тонкий заголовок окна)
            Rectangle {
                id: topBar
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                topLeftRadius: win.cornerRadius
                topRightRadius: win.cornerRadius
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop {
                        position: 0.0
                        color: Qt.rgba(56 / 255, 31 / 255, 16 / 255, 0.92)
                    }
                    GradientStop {
                        position: 0.35
                        color: Qt.rgba(34 / 255, 22 / 255, 15 / 255, 0.92)
                    }
                    GradientStop {
                        position: 0.75
                        color: Qt.rgba(22 / 255, 17 / 255, 14 / 255, 0.94)
                    }
                    GradientStop {
                        position: 1.0
                        color: Qt.rgba(16 / 255, 14 / 255, 13 / 255, 0.95)
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 1
                    color: Qt.rgba(248 / 255, 179 / 255, 104 / 255, 0.14)
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop {
                            position: 0.0
                            color: Qt.rgba(248 / 255, 179 / 255, 104 / 255, 0.30)
                        }
                        GradientStop {
                            position: 0.5
                            color: Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.12)
                        }
                        GradientStop {
                            position: 1.0
                            color: Qt.rgba(1, 1, 1, 0.06)
                        }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    onPressed: win.startSystemMove()
                    onDoubleClicked: {
                        if (win.isMaximized)
                            win.showNormal();
                        else
                            win.showMaximized();
                    }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 8
                    spacing: 7

                    Image {
                        Layout.preferredWidth: 15
                        Layout.preferredHeight: 15
                        source: "qrc:/resources/icons/windrop_logo.svg"
                        sourceSize: Qt.size(30, 30)
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                    }

                    Text {
                        textFormat: Text.RichText
                        text: "<span style='color:#FFFFFF; font-weight:700;'>Win</span><span style='color:#F8B368; font-weight:700;'>Drop</span>"
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.letterSpacing: 0.2
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    Row {
                        spacing: 4

                        WindowControlBtn {
                            iconSource: "qrc:/resources/icons/minimize.svg"
                            onClicked: win.showMinimized()
                        }

                        WindowControlBtn {
                            iconSource: win.isMaximized ? "qrc:/resources/icons/restore.svg" : "qrc:/resources/icons/maximize.svg"
                            onClicked: {
                                if (win.isMaximized)
                                    win.showNormal();
                                else
                                    win.showMaximized();
                            }
                        }

                        WindowControlBtn {
                            iconSource: "qrc:/resources/icons/close.svg"
                            isClose: true
                            onClicked: win.hide()
                        }
                    }
                }
            }

            // 2. ЦЕНТРАЛЬНАЯ ОБЛАСТЬ (Вход ИЛИ Чистый мессенджер / Настройки)
            AuthView {
                visible: !AppController.isAuthenticated
                Layout.fillWidth: true
                Layout.fillHeight: true
                windowMinimized: win.visibility === Window.Minimized
            }

            StackLayout {
                visible: AppController.isAuthenticated
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: win.currentTab

                ChatView {
                    onOpenAddFriendRequested: {
                        win.addFriendMode = 0;
                        inviteCodeInput.text = "";
                        friendNameInput.text = "";
                        friendIpInput.text = "192.168.1.";
                        addFriendDialog.open();
                        inviteCodeInput.forceActiveFocus();
                    }
                    onOpenCreateGroupRequested: {
                        groupNameInput.text = "";
                        win.selectedGroupMembers = [];
                        createGroupDialog.open();
                        groupNameInput.forceActiveFocus();
                    }
                    onOpenSafetyCodeRequested: safetyCodeDialog.open()
                    onOpenSettingsRequested: win.currentTab = 1
                    onOpenAuditRequested: auditDialog.open()
                    onOpenImagePreviewRequested: function(filePath, fileName) {
                        win.openLightbox(filePath, fileName);
                    }
                }

                SettingsView {
                    onBackToChatRequested: win.currentTab = 0
                    onEditAliasRequested: {
                        aliasInput.text = AppController.deviceAlias;
                        aliasDialog.open();
                        aliasInput.forceActiveFocus();
                    }
                    onAboutRequested: aboutDialog.open()
                    onAuditRequested: auditDialog.open()
                }
            }

            // 3. НИЖНЯЯ СТРОКА СТАТУСА
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                color: Theme.barBg
                bottomLeftRadius: win.cornerRadius
                bottomRightRadius: win.cornerRadius

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 1
                    color: Theme.glassBorderSubtle
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 9

                    Rectangle {
                        Layout.preferredWidth: 7
                        Layout.preferredHeight: 7
                        radius: 4
                        color: !AppController.isAuthenticated ? Theme.accentOrange : (AppController.serverRunning ? Theme.accentMint : "#E85D4A")
                    }

                    Text {
                        text: !AppController.isAuthenticated ? "Хранилище заблокировано • Локальная криптозащита" : (AppController.serverRunning ? ("Онлайн • " + AppController.localIp + ":" + AppController.serverPort + " • " + AppController.myDeviceId) : "Сервер остановлен")
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        color: Theme.textSecondary
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    Text {
                        text: "v2.2"
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                }
            }
        }

        Rectangle {
            anchors.fill: parent
            radius: win.cornerRadius
            color: "transparent"
            border.width: win.isMaximized ? 0 : 1.5
            border.color: Theme.windowBorder
        }

        DropOverlay {
            anchors.fill: parent
            visible: dropArea.containsDrag
            z: 50
        }

        DropArea {
            id: dropArea
            anchors.fill: parent
            enabled: AppController.isAuthenticated
            onDropped: function (drop) {
                if (drop.hasUrls) {
                    win.currentTab = 0;
                    AppController.sendChatFiles(drop.urls);
                    drop.acceptProposedAction();
                }
            }
        }

        // Полноэкранный просмотрщик изображений (Lightbox)
        Rectangle {
            id: desktopLightbox
            visible: win.lightboxVisible
            anchors.fill: parent
            radius: win.cornerRadius
            color: Qt.rgba(7 / 255, 10 / 255, 9 / 255, 0.93)
            z: 100

            MouseArea {
                anchors.fill: parent
                onClicked: win.closeLightbox()
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 18
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Text {
                        Layout.fillWidth: true
                        text: win.lightboxTitle
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        color: Theme.textBright
                        elide: Text.ElideMiddle
                    }

                    Rectangle {
                        implicitWidth: lbOpenRow.implicitWidth + 20
                        implicitHeight: 32
                        radius: 10
                        color: lbOpenArea.containsMouse ? Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.28) : Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.16)
                        border.width: 1
                        border.color: Theme.glassBorderHover

                        RowLayout {
                            id: lbOpenRow
                            anchors.centerIn: parent
                            spacing: 6
                            Text {
                                text: "Открыть в системе"
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                color: Theme.accentGold
                            }
                        }

                        MouseArea {
                            id: lbOpenArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: AppController.openChatFile(win.lightboxFilePath, win.lightboxTitle)
                        }
                    }

                    IconActionButton {
                        implicitWidth: 32
                        implicitHeight: 32
                        iconSize: 13
                        iconSource: "qrc:/resources/icons/close.svg"
                        tooltipText: "Закрыть (Esc)"
                        onClicked: win.closeLightbox()
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    Image {
                        id: desktopLightboxImg
                        anchors.fill: parent
                        source: win.lightboxSource
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        cache: true
                        smooth: true
                        sourceSize.width: 1920
                        sourceSize.height: 1920
                        opacity: status === Image.Ready ? 1 : 0
                        Behavior on opacity {
                            NumberAnimation { duration: 120 }
                        }
                    }

                    Text {
                        visible: desktopLightboxImg.status === Image.Loading
                        anchors.centerIn: parent
                        text: "Загрузка..."
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        color: Theme.textMuted
                    }
                }
            }
        }

        // Зоны ресайза по краям
        MouseArea {
            visible: !win.isMaximized
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: 6
            cursorShape: Qt.SizeHorCursor
            onPressed: win.startSystemResize(Qt.LeftEdge)
        }
        MouseArea {
            visible: !win.isMaximized
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: 6
            cursorShape: Qt.SizeHorCursor
            onPressed: win.startSystemResize(Qt.RightEdge)
        }
        MouseArea {
            visible: !win.isMaximized
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 6
            cursorShape: Qt.SizeVerCursor
            onPressed: win.startSystemResize(Qt.TopEdge)
        }
        MouseArea {
            visible: !win.isMaximized
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            height: 6
            cursorShape: Qt.SizeVerCursor
            onPressed: win.startSystemResize(Qt.BottomEdge)
        }
        MouseArea {
            visible: !win.isMaximized
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            width: 12
            height: 12
            cursorShape: Qt.SizeFDiagCursor
            onPressed: win.startSystemResize(Qt.RightEdge | Qt.BottomEdge)
        }
    }

    // ==================== МОДАЛЬНЫЕ ДИАЛОГИ ====================

    // 1. Создать группу из друзей
    GlassDialog {
        id: createGroupDialog
        titleText: "Создать группу"
        primaryText: "Создать (" + win.selectedGroupMembers.length + ")"
        secondaryText: "Отмена"
        onAccepted: AppController.createGroupChat(groupNameInput.text, win.selectedGroupMembers)

        Text {
            text: "Название группы"
            font.family: Theme.fontFamily
            font.pixelSize: 12
            color: Theme.textSecondary
        }

        TextField {
            id: groupNameInput
            Layout.fillWidth: true
            height: 38
            color: Theme.textBright
            font.family: Theme.fontFamily
            font.pixelSize: 13
            placeholderText: "Например: Команда проекта"
            placeholderTextColor: Theme.textMuted
            background: Rectangle {
                radius: 10
                color: Qt.rgba(1, 1, 1, 0.06)
                border.width: 1
                border.color: groupNameInput.activeFocus ? Theme.glassBorderHover : Theme.glassBorder
            }
        }

        Text {
            text: "Выберите участников (друзья и устройства в сети):"
            font.family: Theme.fontFamily
            font.pixelSize: 12
            color: Theme.textSecondary
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 168
            radius: 12
            color: Qt.rgba(1, 1, 1, 0.04)
            border.width: 1
            border.color: Theme.glassBorderSubtle
            clip: true

            ListView {
                anchors.fill: parent
                anchors.margins: 6
                spacing: 4
                model: AppController.chatModel
                ScrollBar.vertical: WinDropScrollBar {}
                SmoothScrollHelper {}

                delegate: Rectangle {
                    readonly property bool isSelectable: !model.isBroadcast && !model.isGroup
                    readonly property bool isPicked: win.selectedGroupMembers.indexOf(model.chatId) >= 0

                    visible: isSelectable
                    width: parent ? parent.width : 300
                    height: isSelectable ? 40 : 0
                    radius: 10
                    color: isPicked ? Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.22) : (gmArea.containsMouse ? Qt.rgba(1, 1, 1, 0.06) : "transparent")
                    border.width: 1
                    border.color: isPicked ? Theme.glassBorderHover : "transparent"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 10

                        Rectangle {
                            Layout.preferredWidth: 18
                            Layout.preferredHeight: 18
                            radius: 5
                            color: isPicked ? Theme.accentOrange : "transparent"
                            border.width: 1.5
                            border.color: isPicked ? Theme.accentOrange : Theme.glassBorder

                            Image {
                                visible: isPicked
                                anchors.centerIn: parent
                                width: 12
                                height: 12
                                source: "qrc:/resources/icons/check.svg"
                                sourceSize: Qt.size(24, 24)
                                fillMode: Image.PreserveAspectFit
                            }
                        }

                        Text {
                            text: model.title
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            font.weight: isPicked ? Font.DemiBold : Font.Normal
                            color: Theme.textBright
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }

                        Text {
                            text: model.isOnline ? "онлайн" : "оффлайн"
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                            color: model.isOnline ? Theme.accentMint : Theme.textMuted
                        }
                    }

                    MouseArea {
                        id: gmArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: win.toggleGroupMember(model.chatId)
                    }
                }
            }
        }
    }

    // 2. Добавить друга (Код WD1 или Сеть/IP)
    GlassDialog {
        id: addFriendDialog
        titleText: "Добавить друга"
        primaryText: "Добавить"
        secondaryText: "Отмена"
        onAccepted: {
            if (win.addFriendMode === 0) {
                AppController.addFriendByInviteCode(inviteCodeInput.text);
            } else {
                AppController.addFriend(friendNameInput.text, friendIpInput.text);
            }
        }

        AnimatedSegmentedControl {
            Layout.fillWidth: true
            implicitHeight: 34
            model: ["Код-приглашение", "Локальная сеть / IP"]
            currentIndex: win.addFriendMode
            onIndexSelected: function (idx) {
                win.addFriendMode = idx;
            }
        }

        ColumnLayout {
            visible: win.addFriendMode === 0
            Layout.fillWidth: true
            spacing: 10

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                radius: 12
                color: copyInviteArea.containsMouse ? Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.16) : Qt.rgba(1, 1, 1, 0.05)
                border.width: 1
                border.color: copyInviteArea.containsMouse ? Theme.glassBorderHover : Theme.glassBorder

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 10

                    Image {
                        Layout.preferredWidth: 16
                        Layout.preferredHeight: 16
                        source: "qrc:/resources/icons/key.svg"
                        sourceSize: Qt.size(32, 32)
                        fillMode: Image.PreserveAspectFit
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Text {
                            text: "Скопировать мой код-приглашение"
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            color: Theme.textBright
                        }
                        Text {
                            text: "ID: " + AppController.myDeviceId + " • Ed25519 + IP"
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                            color: Theme.textSecondary
                        }
                    }

                    Image {
                        Layout.preferredWidth: 15
                        Layout.preferredHeight: 15
                        source: "qrc:/resources/icons/copy.svg"
                        sourceSize: Qt.size(30, 30)
                        fillMode: Image.PreserveAspectFit
                    }
                }

                MouseArea {
                    id: copyInviteArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: AppController.copyInviteCode()
                }
            }

            Text {
                text: "Вставьте код-приглашение друга (WD1:...):"
                font.family: Theme.fontFamily
                font.pixelSize: 12
                color: Theme.textSecondary
            }

            TextArea {
                id: inviteCodeInput
                Layout.fillWidth: true
                Layout.preferredHeight: 82
                placeholderText: "WD1:eyJuIjoi..."
                placeholderTextColor: Theme.textMuted
                color: Theme.textBright
                font.family: Theme.fontFamily
                font.pixelSize: 12
                wrapMode: TextArea.WrapAnywhere
                background: Rectangle {
                    radius: 10
                    color: Qt.rgba(1, 1, 1, 0.06)
                    border.width: 1
                    border.color: inviteCodeInput.activeFocus ? Theme.glassBorderHover : Theme.glassBorder
                }
            }
        }

        ColumnLayout {
            visible: win.addFriendMode === 1
            Layout.fillWidth: true
            spacing: 8

            ColumnLayout {
                visible: AppController.deviceModel.count > 0
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: "Устройства поблизости (нажмите для добавления):"
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                    color: Theme.textSecondary
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: AppController.deviceModel

                        Rectangle {
                            width: chipRow.implicitWidth + 18
                            height: 28
                            radius: 14
                            color: chipArea.containsMouse ? Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.24) : Qt.rgba(1, 1, 1, 0.07)
                            border.width: 1
                            border.color: chipArea.containsMouse ? Theme.glassBorderHover : Theme.glassBorder

                            Row {
                                id: chipRow
                                anchors.centerIn: parent
                                spacing: 5
                                Image {
                                    visible: model.signatureVerified
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 12
                                    height: 12
                                    source: "qrc:/resources/icons/shield_check.svg"
                                    sourceSize: Qt.size(24, 24)
                                    fillMode: Image.PreserveAspectFit
                                }
                                Text {
                                    text: model.alias + (model.peerDeviceId ? (" • " + model.peerDeviceId) : (" (" + model.ip + ")"))
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                    color: Theme.textBright
                                }
                            }

                            MouseArea {
                                id: chipArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    AppController.addFriendFromDevice(model.deviceId);
                                    addFriendDialog.close();
                                }
                            }
                        }
                    }
                }
            }

            Text {
                text: "Имя друга"
                font.family: Theme.fontFamily
                font.pixelSize: 12
                color: Theme.textSecondary
            }

            TextField {
                id: friendNameInput
                Layout.fillWidth: true
                height: 38
                color: Theme.textBright
                font.family: Theme.fontFamily
                font.pixelSize: 13
                placeholderText: "Например: Алексей"
                placeholderTextColor: Theme.textMuted
                background: Rectangle {
                    radius: 10
                    color: Qt.rgba(1, 1, 1, 0.06)
                    border.width: 1
                    border.color: Theme.glassBorder
                }
            }

            Text {
                text: "IP-адрес и порт"
                font.family: Theme.fontFamily
                font.pixelSize: 12
                color: Theme.textSecondary
            }

            TextField {
                id: friendIpInput
                Layout.fillWidth: true
                height: 38
                color: Theme.textBright
                font.family: Theme.fontFamily
                font.pixelSize: 13
                placeholderText: "192.168.1.115:8000"
                placeholderTextColor: Theme.textMuted
                onAccepted: {
                    AppController.addFriend(friendNameInput.text, friendIpInput.text);
                    addFriendDialog.close();
                }
                background: Rectangle {
                    radius: 10
                    color: Qt.rgba(1, 1, 1, 0.06)
                    border.width: 1
                    border.color: Theme.glassBorder
                }
            }
        }
    }

    // 3. Код безопасности (TOFU)
    GlassDialog {
        id: safetyCodeDialog
        titleText: "Код безопасности (TOFU)"
        primaryText: AppController.activeChatVerified ? "Готово" : "Подтвердить ключ"
        secondaryText: "Закрыть"
        showSecondary: !AppController.activeChatVerified
        onAccepted: {
            if (!AppController.activeChatVerified)
                AppController.verifyActiveChatFriend();
        }

        Text {
            text: "Сверьте этот 6-значный код с «" + AppController.activeChatTitle + "». Если числа совпадают, ключ подлинный."
            font.family: Theme.fontFamily
            font.pixelSize: 13
            color: Theme.textLight
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 68
            radius: 14
            color: Qt.rgba(1, 1, 1, 0.05)
            border.width: 1
            border.color: AppController.activeChatVerified ? Qt.rgba(116 / 255, 212 / 255, 192 / 255, 0.45) : Theme.glassBorderHover

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 2
                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: AppController.activeChatSafetyCode
                    font.family: Theme.fontFamily
                    font.pixelSize: 26
                    font.weight: Font.Bold
                    font.letterSpacing: 3
                    color: AppController.activeChatVerified ? Theme.accentMint : Theme.accentGold
                }
                Text {
                    Layout.alignment: Qt.AlignHCenter
                    text: "Device ID: " + AppController.activeChatDeviceId
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    color: Theme.textSecondary
                }
            }
        }
    }

    // 4. Редактирование имени устройства
    GlassDialog {
        id: aliasDialog
        titleText: "Имя устройства"
        primaryText: "Сохранить"
        secondaryText: "Отмена"
        onAccepted: AppController.deviceAlias = aliasInput.text

        TextField {
            id: aliasInput
            Layout.fillWidth: true
            height: 40
            color: Theme.textBright
            font.family: Theme.fontFamily
            font.pixelSize: 14
            onAccepted: {
                AppController.deviceAlias = aliasInput.text;
                aliasDialog.close();
            }
            background: Rectangle {
                radius: 10
                color: Qt.rgba(1, 1, 1, 0.06)
                border.width: 1
                border.color: Theme.glassBorder
            }
        }
    }

    // 5. Подтверждение входящего файла
    GlassDialog {
        id: incomingDialog
        titleText: "Входящий файл"
        primaryText: "Принять"
        secondaryText: "Отклонить"
        closePolicy: Popup.NoAutoClose
        onAccepted: AppController.respondIncomingTransfer(true)
        onRejected: AppController.respondIncomingTransfer(false)

        Text {
            text: "Пользователь «" + AppController.incomingSender + "» хочет отправить вам файл:"
            font.family: Theme.fontFamily
            font.pixelSize: 14
            color: Theme.textLight
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: incFileCol.implicitHeight + 20
            radius: 12
            color: Qt.rgba(1, 1, 1, 0.06)
            border.width: 1
            border.color: Theme.glassBorder

            ColumnLayout {
                id: incFileCol
                anchors.fill: parent
                anchors.margins: 10
                spacing: 4
                Text {
                    text: AppController.incomingFileName
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    color: Theme.textBright
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                }
                Text {
                    text: "Размер: " + AppController.incomingFileSize
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    color: Theme.accentGold
                }
            }
        }
    }

    // 6. Уведомление
    GlassDialog {
        id: notifDialog
        titleText: "WinDrop"
        primaryText: "Понятно"
        showSecondary: false

        Text {
            id: notifText
            font.family: Theme.fontFamily
            font.pixelSize: 14
            color: Theme.textLight
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
    }

    // 7. О программе
    GlassDialog {
        id: aboutDialog
        titleText: "О программе WinDrop"
        primaryText: "Закрыть"
        showSecondary: false

        Text {
            text: "WinDrop v2.2 (Release • Qt 6 QML • Windows & Android)\n\nДецентрализованный P2P-мессенджер с превью изображений, вставкой скриншотов (Ctrl+V), докачкой файлов (.wdpart), системным треем, Android Share, потоковой передачей каталогов (SHA-256), Ed25519 и ChaCha20."
            font.family: Theme.fontFamily
            font.pixelSize: 14
            color: Theme.textLight
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
    }

    // 8. Журнал аудита
    AuditLogDialog {
        id: auditDialog
    }
}
