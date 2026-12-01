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
    property string viewerRootPath: ""
    property string viewerCurrentPath: ""
    property string viewerTitle: ""
    property var viewerEntries: []

    property bool lightboxVisible: false
    property string lightboxFilePath: ""
    property string lightboxTitle: ""
    property url lightboxSource: ""

    function openLightbox(filePath, title) {
        Qt.inputMethod.hide()
        win.lightboxFilePath = filePath
        win.lightboxTitle = title
        win.lightboxSource = AppController.imagePreviewUrl(filePath)
        win.lightboxVisible = true
    }

    function closeLightbox() {
        win.lightboxVisible = false
        win.lightboxSource = ""
    }

    function openFolderViewer(rootPath, title) {
        win.viewerRootPath = rootPath
        win.viewerCurrentPath = rootPath
        win.viewerTitle = title
        win.viewerEntries = AppController.listFolderEntries(rootPath)
        folderViewerDialog.open()
    }

    function navigateFolderViewer(dirPath) {
        win.viewerCurrentPath = dirPath
        win.viewerEntries = AppController.listFolderEntries(dirPath)
    }

    onCurrentTabChanged: AppController.setCurrentTabIndex(currentTab)

    readonly property bool canGoBack: win.lightboxVisible
                                      || folderViewerDialog.opened
                                      || auditDialog.opened
                                      || createGroupDialog.opened
                                      || addFriendDialog.opened
                                      || safetyCodeDialog.opened
                                      || aliasDialog.opened
                                      || notifDialog.opened
                                      || aboutDialog.opened
                                      || incomingDialog.opened
                                      || (!AppController.isAuthenticated && authView.canGoBack)
                                      || (AppController.isAuthenticated && (win.currentTab !== 0 || mobileChatView.inConversation))

    onCanGoBackChanged: AppController.setAndroidCanGoBack(canGoBack)
    Component.onCompleted: AppController.setAndroidCanGoBack(canGoBack)

    function handleAndroidBack() {
        if (win.lightboxVisible) {
            win.closeLightbox()
            return true
        }
        if (folderViewerDialog.opened) {
            if (win.viewerCurrentPath !== win.viewerRootPath) {
                win.navigateFolderViewer(AppController.parentFolderPath(win.viewerCurrentPath, win.viewerRootPath))
            } else {
                folderViewerDialog.close()
            }
            return true
        }
        if (auditDialog.opened)       { auditDialog.close(); return true }
        if (createGroupDialog.opened) { createGroupDialog.close(); return true }
        if (addFriendDialog.opened)   { addFriendDialog.close(); return true }
        if (safetyCodeDialog.opened)  { safetyCodeDialog.close(); return true }
        if (aliasDialog.opened)       { aliasDialog.close(); return true }
        if (notifDialog.opened)       { notifDialog.close(); return true }
        if (aboutDialog.opened)       { aboutDialog.close(); return true }
        if (incomingDialog.opened)    { return true }
        if (!AppController.isAuthenticated && authView.canGoBack) {
            return authView.goBack()
        }
        if (win.currentTab !== 0)     { win.currentTab = 0; return true }
        if (mobileChatView.inConversation) {
            Qt.inputMethod.hide()
            mobileChatView.inConversation = false
            return true
        }
        return false
    }

    onClosing: function(close) {
        if (handleAndroidBack()) {
            close.accepted = false
        }
    }

    function toggleGroupMember(cid) {
        var list = win.selectedGroupMembers.slice()
        var idx = list.indexOf(cid)
        if (idx >= 0) list.splice(idx, 1)
        else list.push(cid)
        win.selectedGroupMembers = list
    }

    Connections {
        target: AppController

        function onAndroidBackPressed() {
            win.handleAndroidBack()
        }

        function onFolderViewerRequested(rootPath, title) {
            win.openFolderViewer(rootPath, title)
        }

        function onNotificationRequested(title, message, isError) {
            notifDialog.titleText = title
            notifText.text = message
            notifDialog.open()
        }

        function onIncomingPromptChanged() {
            if (AppController.incomingPromptVisible) incomingDialog.open()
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

    // Весь экран без верхней плашки: нижний отступ автоматически равен высоте открытой клавиатуры
    Item {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.bottomMargin: AppController.androidKeyboardHeight

        AuthView {
            id: authView
            anchors.fill: parent
            visible: !AppController.isAuthenticated
            windowMinimized: false
        }

        ColumnLayout {
            anchors.fill: parent
            visible: AppController.isAuthenticated
            spacing: 0

            // Баннер системного Android «Поделиться → WinDrop»
            Rectangle {
                visible: AppController.hasPendingShare
                Layout.fillWidth: true
                Layout.preferredHeight: 64
                color: Qt.rgba(52/255, 31/255, 16/255, 0.96)

                Rectangle {
                    anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                    height: 1; color: Theme.glassBorderHover
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12; anchors.rightMargin: 10
                    spacing: 8

                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 2
                        Text {
                            text: "Поделиться → " + AppController.activeChatTitle
                            font.family: Theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold; color: Theme.accentGold
                            elide: Text.ElideRight; Layout.fillWidth: true
                        }
                        Text {
                            text: AppController.pendingShareSummary
                            font.family: Theme.fontFamily; font.pixelSize: 11; color: Theme.textBright
                            elide: Text.ElideRight; Layout.fillWidth: true
                        }
                    }

                    Rectangle {
                        Layout.preferredWidth: 82; Layout.preferredHeight: 32; radius: 10
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0.0; color: Theme.accentOrange }
                            GradientStop { position: 1.0; color: Theme.accentCopper }
                        }
                        Text {
                            anchors.centerIn: parent; text: "Отправить"
                            font.family: Theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold; color: "#241407"
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                AppController.sendPendingShareToActiveChat()
                                win.currentTab = 0
                                mobileChatView.inConversation = true
                            }
                        }
                    }

                    IconActionButton {
                        implicitWidth: 30; implicitHeight: 30; iconSize: 12
                        iconSource: "qrc:/resources/icons/close.svg"
                        onClicked: AppController.discardPendingShare()
                    }
                }
            }

            StackLayout {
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
                    onOpenImagePreviewRequested: function(filePath, fileName) {
                        win.openLightbox(filePath, fileName)
                    }
                }

                SettingsView {
                    onBackToChatRequested: win.currentTab = 0
                    onEditAliasRequested: {
                        aliasInput.text = AppController.deviceAlias
                        aliasDialog.open()
                    }
                    onAboutRequested: aboutDialog.open()
                    onAuditRequested: auditDialog.open()
                }
            }
        }
    }

    // Полноэкранный просмотрщик изображений (Lightbox)
    Rectangle {
        visible: win.lightboxVisible
        anchors.fill: parent
        color: Qt.rgba(6/255, 9/255, 8/255, 0.96)
        z: 100

        MouseArea {
            anchors.fill: parent
            onClicked: win.closeLightbox()
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 14
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    Layout.fillWidth: true
                    text: win.lightboxTitle
                    font.family: Theme.fontFamily; font.pixelSize: 14; font.weight: Font.DemiBold; color: Theme.textBright
                    elide: Text.ElideMiddle
                }

                Rectangle {
                    Layout.preferredWidth: 86; Layout.preferredHeight: 34; radius: 10
                    color: Qt.rgba(245/255, 166/255, 68/255, 0.18)
                    border.width: 1; border.color: Theme.glassBorderHover
                    Text {
                        anchors.centerIn: parent; text: "Открыть"
                        font.family: Theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold; color: Theme.accentGold
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: AppController.openChatFile(win.lightboxFilePath, win.lightboxTitle)
                    }
                }

                IconActionButton {
                    implicitWidth: 34; implicitHeight: 34; iconSize: 14
                    iconSource: "qrc:/resources/icons/close.svg"
                    onClicked: win.closeLightbox()
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                Image {
                    id: mobileLightboxImg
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
                    visible: mobileLightboxImg.status === Image.Loading
                    anchors.centerIn: parent
                    text: "Загрузка..."
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    color: Theme.textMuted
                }
            }
        }
    }

    // ==================== МОДАЛЬНЫЕ ДИАЛОГИ ====================

    GlassDialog {
        id: createGroupDialog
        titleText: "Создать группу"
        primaryText: "Создать (" + win.selectedGroupMembers.length + ")"
        secondaryText: "Отмена"
        onAccepted: AppController.createGroupChat(groupNameInput.text, win.selectedGroupMembers)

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
                model: AppController.chatModel
                ScrollBar.vertical: WinDropScrollBar {}
                SmoothScrollHelper { enablePressDelay: true }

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
            if (win.addFriendMode === 0) AppController.addFriendByInviteCode(inviteCodeInput.text)
            else AppController.addFriend(friendNameInput.text, friendIpInput.text)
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
                Text { anchors.centerIn: parent; text: "Скопировать мой код (" + AppController.myDeviceId + ")"; font.family: Theme.fontFamily; font.pixelSize: 12; font.weight: Font.DemiBold; color: Theme.accentGold }
                MouseArea { anchors.fill: parent; onClicked: AppController.copyInviteCode() }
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
        primaryText: AppController.activeChatVerified ? "Готово" : "Подтвердить"
        secondaryText: "Закрыть"
        showSecondary: !AppController.activeChatVerified
        onAccepted: { if (!AppController.activeChatVerified) AppController.verifyActiveChatFriend() }

        Text { Layout.alignment: Qt.AlignHCenter; text: AppController.activeChatSafetyCode; font.family: Theme.fontFamily; font.pixelSize: 28; font.weight: Font.Bold; font.letterSpacing: 3; color: AppController.activeChatVerified ? Theme.accentMint : Theme.accentGold }
    }

    GlassDialog {
        id: aliasDialog; titleText: "Имя устройства"; primaryText: "Сохранить"; secondaryText: "Отмена"
        onAccepted: AppController.deviceAlias = aliasInput.text
        TextField { id: aliasInput; Layout.fillWidth: true; height: 40; color: Theme.textBright; font.family: Theme.fontFamily; font.pixelSize: 14; background: Rectangle { radius: 10; color: Qt.rgba(1, 1, 1, 0.06); border.width: 1; border.color: Theme.glassBorder } }
    }

    GlassDialog {
        id: incomingDialog; titleText: "Входящий файл"; primaryText: "Принять"; secondaryText: "Отклонить"; closePolicy: Popup.NoAutoClose
        onAccepted: AppController.respondIncomingTransfer(true)
        onRejected: AppController.respondIncomingTransfer(false)
        Text { text: AppController.incomingSender + " отправляет файл:\n" + AppController.incomingFileName + " (" + AppController.incomingFileSize + ")"; font.family: Theme.fontFamily; font.pixelSize: 13; color: Theme.textLight; wrapMode: Text.WordWrap; Layout.fillWidth: true }
    }

    GlassDialog {
        id: notifDialog; titleText: "WinDrop"; primaryText: "Понятно"; showSecondary: false
        Text { id: notifText; font.family: Theme.fontFamily; font.pixelSize: 13; color: Theme.textLight; wrapMode: Text.WordWrap; Layout.fillWidth: true }
    }

    GlassDialog {
        id: aboutDialog; titleText: "О WinDrop"; primaryText: "Закрыть"; showSecondary: false
        Text { text: "WinDrop v2.2.6 (Release • build 14 • Qt 6 QML • Windows & Android)\n\nДецентрализованный P2P-мессенджер с превью изображений и коллажами фото (JPEG/PNG/WebP/HEIC), системным «Поделиться → WinDrop», докачкой файлов (.wdpart), параллельным приёмом, ответами и ссылками, потоковой передачей каталогов (SHA-256) и аудитом."; font.family: Theme.fontFamily; font.pixelSize: 13; color: Theme.textLight; wrapMode: Text.WordWrap; Layout.fillWidth: true }
    }

    // Встроенный проводник принятого каталога (Android / Mobile)
    GlassDialog {
        id: folderViewerDialog
        titleText: win.viewerTitle.length > 0 ? win.viewerTitle : "Каталог"
        primaryText: "Закрыть"
        showSecondary: false

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Rectangle {
                visible: win.viewerCurrentPath !== win.viewerRootPath
                Layout.preferredWidth: 32; Layout.preferredHeight: 32; radius: 16
                color: Qt.rgba(1, 1, 1, 0.08)
                border.width: 1; border.color: Theme.glassBorderSubtle
                Image {
                    anchors.centerIn: parent; width: 15; height: 15
                    source: "qrc:/resources/icons/arrow_left.svg"
                    sourceSize: Qt.size(30, 30); fillMode: Image.PreserveAspectFit
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: win.navigateFolderViewer(AppController.parentFolderPath(win.viewerCurrentPath, win.viewerRootPath))
                }
            }

            Text {
                Layout.fillWidth: true
                text: win.viewerCurrentPath === win.viewerRootPath
                      ? ("Файлы (" + win.viewerEntries.length + ")")
                      : win.viewerCurrentPath.substring(win.viewerRootPath.length)
                font.family: Theme.fontFamily; font.pixelSize: 12; color: Theme.accentGold
                elide: Text.ElideLeft
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(340, Math.max(140, win.height * 0.44))
            radius: 12
            color: Qt.rgba(1, 1, 1, 0.04)
            border.width: 1; border.color: Theme.glassBorderSubtle
            clip: true

            Text {
                visible: win.viewerEntries.length === 0
                anchors.centerIn: parent
                text: "Папка пуста"
                font.family: Theme.fontFamily; font.pixelSize: 13; color: Theme.textMuted
            }

            ListView {
                id: fvList
                anchors.fill: parent
                anchors.margins: 6
                spacing: 4
                model: win.viewerEntries
                ScrollBar.vertical: WinDropScrollBar {}
                SmoothScrollHelper { enablePressDelay: true }

                delegate: Rectangle {
                    required property var modelData
                    width: fvList.width
                    height: 48
                    radius: 10
                    color: fvRowArea.pressed ? Qt.rgba(245/255, 166/255, 68/255, 0.16) : Qt.rgba(1, 1, 1, 0.03)

                    MouseArea {
                        id: fvRowArea
                        anchors.fill: parent
                        onClicked: {
                            if (modelData.isDir) {
                                win.navigateFolderViewer(modelData.path)
                            } else {
                                AppController.openChatFile(modelData.path, modelData.name)
                            }
                        }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10; anchors.rightMargin: 8
                        spacing: 10

                        Image {
                            Layout.preferredWidth: 18; Layout.preferredHeight: 18
                            source: modelData.isDir ? "qrc:/resources/icons/folder.svg" : "qrc:/resources/icons/file.svg"
                            sourceSize: Qt.size(36, 36)
                            fillMode: Image.PreserveAspectFit
                        }

                        ColumnLayout {
                            Layout.fillWidth: true; spacing: 1
                            Text {
                                Layout.fillWidth: true
                                text: modelData.name
                                font.family: Theme.fontFamily; font.pixelSize: 13; font.weight: Font.Medium
                                color: Theme.textBright; elide: Text.ElideRight
                            }
                            Text {
                                Layout.fillWidth: true
                                text: modelData.sizeText
                                font.family: Theme.fontFamily; font.pixelSize: 11
                                color: Theme.textMuted; elide: Text.ElideRight
                            }
                        }

                        // Кнопка «Сохранить в Загрузки» для отдельного файла из каталога
                        Rectangle {
                            visible: !modelData.isDir
                            Layout.preferredWidth: 74; Layout.preferredHeight: 28; radius: 8
                            color: saveDlArea.pressed ? Qt.rgba(245/255, 166/255, 68/255, 0.25) : Qt.rgba(245/255, 166/255, 68/255, 0.12)
                            border.width: 1; border.color: Qt.rgba(245/255, 166/255, 68/255, 0.35)

                            Text {
                                anchors.centerIn: parent
                                text: "Загрузки"
                                font.family: Theme.fontFamily; font.pixelSize: 11; font.weight: Font.DemiBold
                                color: Theme.accentGold
                            }

                            MouseArea {
                                id: saveDlArea
                                anchors.fill: parent
                                onClicked: AppController.exportLocalFileToDownloads(modelData.path)
                            }
                        }
                    }
                }
            }
        }
    }

    AuditLogDialog {
        id: auditDialog
    }
}
