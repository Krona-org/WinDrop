import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import WinDrop

Item {
    id: root
    property bool windowMinimized: false

    // 0 = Вход в существующий профиль, 1 = Создать новый, 2 = Импорт .wdv
    property int authMode: appController.hasExistingProfile ? 0 : 1
    property string selectedProfileId: ""
    property bool rememberMe: true
    property url importFileUrl: ""
    property string importFileName: ""
    property string confirmDeleteId: ""

    readonly property bool isCompact: root.width < 460

    function syncSelectedProfile() {
        var list = appController.profiles
        if (!list || list.length === 0) {
            selectedProfileId = ""
            if (authMode === 0) authMode = 1
            return
        }
        var found = false
        for (var i = 0; i < list.length; ++i) {
            if (list[i].id === selectedProfileId) {
                found = true
                break
            }
        }
        if (!found) {
            selectedProfileId = list[0].id
        }
    }

    function submitAuth() {
        appController.clearAuthError()
        if (authMode === 0) {
            if (appController.unlockProfile(selectedProfileId, passField.text, rememberMe)) {
                passField.text = ""
            }
        } else if (authMode === 1) {
            if (appController.createProfile(nameField.text, passField.text, confirmField.text, rememberMe)) {
                passField.text = ""
                confirmField.text = ""
            }
        } else {
            if (appController.importProfile(importFileUrl, passField.text, rememberMe)) {
                passField.text = ""
                importFileUrl = ""
                importFileName = ""
            }
        }
    }

    function profileInitials(name) {
        if (!name || name.trim().length === 0) return "?"
        var parts = name.trim().split(/\s+/)
        if (parts.length >= 2) return (parts[0].charAt(0) + parts[1].charAt(0)).toUpperCase()
        return name.trim().substring(0, 2).toUpperCase()
    }

    Connections {
        target: appController
        function onProfilesChanged() {
            root.syncSelectedProfile()
        }
        function onAuthStateChanged() {
            root.syncSelectedProfile()
            if (!appController.isAuthenticated) {
                root.authMode = appController.hasExistingProfile ? 0 : 1
                root.confirmDeleteId = ""
            }
        }
    }

    Component.onCompleted: {
        syncSelectedProfile()
        if (authMode === 1) nameField.forceActiveFocus()
        else if (authMode === 0) passField.forceActiveFocus()
    }

    FileDialog {
        id: importVaultDialog
        title: "Выберите файл профиля WinDrop (.wdv)"
        // "Все файлы (*)" на первом месте, чтобы Android не скрывал кастомное расширение .wdv
        nameFilters: ["Все файлы (*)", "Профиль WinDrop (*.wdv)"]
        onAccepted: {
            root.importFileUrl = selectedFile
            var str = selectedFile.toString()
            var decoded = decodeURIComponent(str)
            var slash = Math.max(decoded.lastIndexOf("/"), decoded.lastIndexOf("\\"))
            root.importFileName = slash >= 0 ? decoded.substring(slash + 1) : decoded
            appController.clearAuthError()
            passField.forceActiveFocus()
        }
    }

    component ModeTabButton: Rectangle {
        property string label: ""
        property bool active: false
        signal clicked()

        Layout.fillWidth: true
        Layout.preferredHeight: 34
        radius: 10
        color: active
               ? Qt.rgba(245/255, 166/255, 68/255, 0.22)
               : (tabArea.containsMouse ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(1, 1, 1, 0.03))
        border.width: 1
        border.color: active ? Theme.accentGold : Theme.glassBorderSubtle

        Text {
            anchors.centerIn: parent
            text: label
            font.family: Theme.fontFamily
            font.pixelSize: 12
            font.weight: active ? Font.DemiBold : Font.Medium
            color: active ? Theme.accentGold : Theme.textLight
            elide: Text.ElideRight
        }

        MouseArea {
            id: tabArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: parent.clicked()
        }
    }

    Flickable {
        anchors.fill: parent
        contentWidth: width
        contentHeight: Math.max(height, authCard.height + 32)
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        Rectangle {
            id: authCard
            anchors.horizontalCenter: parent.horizontalCenter
            y: Math.max(16, (parent.height - height) / 2)
            width: Math.min(420, root.width - 24)
            height: cardCol.implicitHeight + 44
            radius: 20
            color: Qt.rgba(16/255, 21/255, 18/255, 0.92)
            border.width: 1
            border.color: Qt.rgba(248/255, 179/255, 104/255, 0.30)

            ColumnLayout {
                id: cardCol
                anchors.fill: parent
                anchors.leftMargin: root.isCompact ? 18 : 26
                anchors.rightMargin: root.isCompact ? 18 : 26
                anchors.topMargin: 20
                anchors.bottomMargin: 22
                spacing: 12

                // Компактный анимированный логотип
                Item {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 82
                    Layout.preferredHeight: 82

                    WindropAutumnLogo {
                        anchors.centerIn: parent
                        scale: 0.52
                        running: !root.windowMinimized && appController.animationsEnabled
                    }
                }

                // Заголовок
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: root.authMode === 0
                              ? "Вход в WinDrop"
                              : (root.authMode === 1 ? "Новый криптопрофиль" : "Импорт аккаунта (.wdv)")
                        font.family: Theme.fontFamily
                        font.pixelSize: 18
                        font.weight: Font.Bold
                        color: Theme.textBright
                    }

                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        text: root.authMode === 0
                              ? "Выберите локальный профиль и введите мастер-пароль."
                              : (root.authMode === 1
                                 ? "Автономный P2P-аккаунт с ключами Ed25519 без центрального сервера."
                                 : "Перенесите зашифрованный файл .wdv с телефона или другого ПК.")
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        color: Theme.textSecondary
                        lineHeight: 1.25
                    }
                }

                // Переключатель режимов: Вход / Создать / Импорт
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    ModeTabButton {
                        visible: appController.hasExistingProfile
                        label: "Войти"
                        active: root.authMode === 0
                        onClicked: {
                            root.authMode = 0
                            root.confirmDeleteId = ""
                            appController.clearAuthError()
                            passField.forceActiveFocus()
                        }
                    }

                    ModeTabButton {
                        label: "Новый"
                        active: root.authMode === 1
                        onClicked: {
                            root.authMode = 1
                            root.confirmDeleteId = ""
                            appController.clearAuthError()
                            nameField.forceActiveFocus()
                        }
                    }

                    ModeTabButton {
                        label: "Импорт .wdv"
                        active: root.authMode === 2
                        onClicked: {
                            root.authMode = 2
                            root.confirmDeleteId = ""
                            appController.clearAuthError()
                        }
                    }
                }

                // === РЕЖИМ 0: Список локальных профилей ===
                ColumnLayout {
                    visible: root.authMode === 0 && appController.profiles.length > 0
                    Layout.fillWidth: true
                    spacing: 5

                    Text {
                        text: "Аккаунты на этом устройстве (" + appController.profiles.length + ")"
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        font.weight: Font.Medium
                        color: Theme.textLight
                    }

                    ListView {
                        id: profilesListView
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(148, contentHeight)
                        clip: true
                        spacing: 6
                        model: appController.profiles

                        delegate: Rectangle {
                            required property var modelData
                            readonly property bool isSelected: modelData.id === root.selectedProfileId
                            readonly property bool confirmingDelete: modelData.id === root.confirmDeleteId

                            width: profilesListView.width
                            height: 46
                            radius: 12
                            color: isSelected
                                   ? Qt.rgba(245/255, 166/255, 68/255, 0.16)
                                   : (profArea.containsMouse ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(1, 1, 1, 0.04))
                            border.width: 1
                            border.color: isSelected ? Theme.accentGold : Theme.glassBorderSubtle

                            MouseArea {
                                id: profArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    root.selectedProfileId = modelData.id
                                    root.confirmDeleteId = ""
                                    appController.clearAuthError()
                                    passField.forceActiveFocus()
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 8
                                spacing: 10

                                Rectangle {
                                    Layout.preferredWidth: 30
                                    Layout.preferredHeight: 30
                                    radius: 15
                                    color: isSelected ? Theme.accentOrange : Qt.rgba(1, 1, 1, 0.10)

                                    Text {
                                        anchors.centerIn: parent
                                        text: root.profileInitials(modelData.displayName)
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 11
                                        font.weight: Font.Bold
                                        color: isSelected ? "#241407" : Theme.textBright
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.displayName
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                        color: Theme.textBright
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.deviceId && modelData.deviceId.length > 0
                                              ? modelData.deviceId
                                              : "Локальный профиль"
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 10
                                        color: isSelected ? Theme.accentGold : Theme.textMuted
                                        elide: Text.ElideRight
                                    }
                                }

                                // Кнопка удаления локального профиля (в 2 клика для защиты)
                                Rectangle {
                                    Layout.preferredWidth: confirmingDelete ? 68 : 28
                                    Layout.preferredHeight: 28
                                    radius: 8
                                    color: confirmingDelete
                                           ? Qt.rgba(232/255, 76/255, 61/255, 0.28)
                                           : (delArea.containsMouse ? Qt.rgba(232/255, 76/255, 61/255, 0.18) : "transparent")
                                    border.width: confirmingDelete ? 1 : 0
                                    border.color: Qt.rgba(232/255, 76/255, 61/255, 0.6)

                                    Image {
                                        visible: !confirmingDelete
                                        anchors.centerIn: parent
                                        width: 14; height: 14
                                        source: "qrc:/resources/icons/trash.svg"
                                        sourceSize: Qt.size(28, 28)
                                        fillMode: Image.PreserveAspectFit
                                        opacity: delArea.containsMouse ? 1.0 : 0.65
                                    }

                                    Text {
                                        visible: confirmingDelete
                                        anchors.centerIn: parent
                                        text: "Удалить?"
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                        color: "#FF9A8B"
                                    }

                                    MouseArea {
                                        id: delArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            if (confirmingDelete) {
                                                appController.deleteLocalProfile(modelData.id)
                                                root.confirmDeleteId = ""
                                            } else {
                                                root.confirmDeleteId = modelData.id
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // === РЕЖИМ 2: Выбор файла .wdv для импорта ===
                ColumnLayout {
                    visible: root.authMode === 2
                    Layout.fillWidth: true
                    spacing: 6

                    Text {
                        text: "Файл профиля (.wdv)"
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        color: Theme.textLight
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 44
                        radius: 11
                        color: pickFileArea.containsMouse
                               ? Qt.rgba(245/255, 166/255, 68/255, 0.12)
                               : Qt.rgba(1, 1, 1, 0.055)
                        border.width: 1
                        border.color: root.importFileName.length > 0 ? Theme.accentGold : Theme.glassBorder

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 9

                            Image {
                                Layout.preferredWidth: 18
                                Layout.preferredHeight: 18
                                source: "qrc:/resources/icons/folder.svg"
                                sourceSize: Qt.size(36, 36)
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                            }

                            Text {
                                Layout.fillWidth: true
                                text: root.importFileName.length > 0
                                      ? root.importFileName
                                      : "Выбрать файл .wdv..."
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                color: root.importFileName.length > 0 ? Theme.textBright : Theme.textMuted
                                elide: Text.ElideMiddle
                            }
                        }

                        MouseArea {
                            id: pickFileArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: importVaultDialog.open()
                        }
                    }
                }

                // === РЕЖИМ 1: Имя устройства / никнейм ===
                ColumnLayout {
                    visible: root.authMode === 1
                    Layout.fillWidth: true
                    spacing: 5

                    Text {
                        text: "Имя пользователя / никнейм"
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        color: Theme.textLight
                    }

                    TextField {
                        id: nameField
                        Layout.fillWidth: true
                        Layout.preferredHeight: 40
                        text: ""
                        placeholderText: "Например: Иван (Ноутбук)"
                        placeholderTextColor: Theme.textMuted
                        color: Theme.textBright
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        onTextChanged: appController.clearAuthError()
                        onAccepted: passField.forceActiveFocus()
                        background: Rectangle {
                            radius: 11
                            color: Qt.rgba(1, 1, 1, 0.055)
                            border.width: 1
                            border.color: nameField.activeFocus ? Theme.glassBorderHover : Theme.glassBorder
                        }
                    }
                }

                // Поле пароля / PIN (общее для всех режимов)
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 5

                    Text {
                        text: root.authMode === 1
                              ? "Мастер-пароль или PIN (от 4 символов)"
                              : (root.authMode === 2 ? "Мастер-пароль импортируемого профиля" : "Мастер-пароль или PIN")
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        color: Theme.textLight
                    }

                    TextField {
                        id: passField
                        Layout.fillWidth: true
                        Layout.preferredHeight: 40
                        echoMode: TextInput.Password
                        placeholderText: "••••••••"
                        placeholderTextColor: Theme.textMuted
                        color: Theme.textBright
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        onTextChanged: appController.clearAuthError()
                        onAccepted: {
                            if (root.authMode === 1) confirmField.forceActiveFocus()
                            else root.submitAuth()
                        }
                        background: Rectangle {
                            radius: 11
                            color: Qt.rgba(1, 1, 1, 0.055)
                            border.width: 1
                            border.color: passField.activeFocus ? Theme.glassBorderHover : Theme.glassBorder
                        }
                    }
                }

                // Подтверждение пароля (только при создании)
                ColumnLayout {
                    visible: root.authMode === 1
                    Layout.fillWidth: true
                    spacing: 5

                    Text {
                        text: "Подтвердите пароль"
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        color: Theme.textLight
                    }

                    TextField {
                        id: confirmField
                        Layout.fillWidth: true
                        Layout.preferredHeight: 40
                        echoMode: TextInput.Password
                        placeholderText: "••••••••"
                        placeholderTextColor: Theme.textMuted
                        color: Theme.textBright
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        onTextChanged: appController.clearAuthError()
                        onAccepted: root.submitAuth()
                        background: Rectangle {
                            radius: 11
                            color: Qt.rgba(1, 1, 1, 0.055)
                            border.width: 1
                            border.color: confirmField.activeFocus ? Theme.glassBorderHover : Theme.glassBorder
                        }
                    }
                }

                // Галочка «Запомнить меня»
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 26

                    RowLayout {
                        anchors.fill: parent
                        spacing: 9

                        Rectangle {
                            Layout.preferredWidth: 18
                            Layout.preferredHeight: 18
                            radius: 5
                            color: root.rememberMe ? Theme.accentOrange : Qt.rgba(1, 1, 1, 0.06)
                            border.width: 1
                            border.color: root.rememberMe ? Theme.accentGold : Theme.glassBorder

                            Text {
                                visible: root.rememberMe
                                anchors.centerIn: parent
                                text: "✓"
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                font.weight: Font.Bold
                                color: "#241407"
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: "Запомнить меня (входить без пароля)"
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            color: rememberArea.containsMouse ? Theme.textBright : Theme.textLight
                            elide: Text.ElideRight
                        }
                    }

                    MouseArea {
                        id: rememberArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.rememberMe = !root.rememberMe
                    }
                }

                // Сообщение об ошибке
                Rectangle {
                    visible: appController.authError.length > 0
                    Layout.fillWidth: true
                    Layout.preferredHeight: errTxt.implicitHeight + 14
                    radius: 10
                    color: Qt.rgba(232/255, 76/255, 61/255, 0.16)
                    border.width: 1
                    border.color: Qt.rgba(232/255, 76/255, 61/255, 0.45)

                    Text {
                        id: errTxt
                        anchors.fill: parent
                        anchors.margins: 7
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        wrapMode: Text.WordWrap
                        text: appController.authError
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        color: "#FF9A8B"
                    }
                }

                // Основная кнопка
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 42
                    Layout.topMargin: 2
                    radius: 21
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: submitArea.containsMouse ? "#FFB75E" : Theme.accentOrange }
                        GradientStop { position: 1.0; color: submitArea.containsMouse ? "#ED7B38" : Theme.accentCopper }
                    }
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.25)

                    Text {
                        anchors.centerIn: parent
                        text: root.authMode === 0
                              ? "Войти в профиль"
                              : (root.authMode === 1 ? "Создать профиль и ключи" : "Импортировать и войти")
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        font.weight: Font.Bold
                        color: "#241407"
                    }

                    MouseArea {
                        id: submitArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.submitAuth()
                    }
                }

                // Нижний бейдж шифрования
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 6

                    Image {
                        Layout.preferredWidth: 13
                        Layout.preferredHeight: 13
                        source: "qrc:/resources/icons/shield_check.svg"
                        sourceSize: Qt.size(26, 26)
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                    }

                    Text {
                        text: "PBKDF2-SHA256 • ChaCha20-HMAC • Ed25519"
                        font.family: Theme.fontFamily
                        font.pixelSize: 10
                        color: Theme.textMuted
                    }
                }
            }
        }
    }
}
