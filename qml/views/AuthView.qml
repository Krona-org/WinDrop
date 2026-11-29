import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import WinDrop

Item {
    id: root
    property bool windowMinimized: false

    // 0 = Вход, 1 = Новый аккаунт, 2 = Импорт (.wdv)
    property int authMode: appController.hasExistingProfile ? 0 : 1
    property string selectedProfileId: ""
    property bool rememberMe: true
    property bool showPassword: false
    property url importFileUrl: ""
    property string importFileName: ""
    property string confirmDeleteId: ""

    readonly property bool isWide: root.width >= 720
    readonly property bool canGoBack: authMode !== 0 && appController.hasExistingProfile
    readonly property var selectedProfile: findSelectedProfile(appController.profiles, selectedProfileId)

    function goBack() {
        if (canGoBack) {
            switchMode(0)
            return true
        }
        return false
    }

    function findSelectedProfile(list, pid) {
        if (!list || list.length === 0) return null
        for (var i = 0; i < list.length; ++i) {
            if (list[i].id === pid) return list[i]
        }
        return list[0]
    }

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

    function switchMode(newMode) {
        root.authMode = newMode
        root.confirmDeleteId = ""
        root.showPassword = false
        appController.clearAuthError()
        if (newMode === 1) nameField.forceActiveFocus()
        else if (newMode === 0) passField.forceActiveFocus()
    }

    function submitAuth() {
        appController.clearAuthError()
        if (authMode === 0) {
            if (appController.unlockProfile(selectedProfileId, passField.text, rememberMe)) {
                passField.text = ""
                showPassword = false
            }
        } else if (authMode === 1) {
            if (appController.createProfile(nameField.text, passField.text, confirmField.text, rememberMe)) {
                passField.text = ""
                confirmField.text = ""
                showPassword = false
            }
        } else {
            if (appController.importProfile(importFileUrl, passField.text, rememberMe)) {
                passField.text = ""
                importFileUrl = ""
                importFileName = ""
                showPassword = false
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
                root.showPassword = false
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
        title: "Выберите файл резервной копии профиля (.wdv)"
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

    component SidebarNavItem: Rectangle {
        property string label: ""
        property url iconSource
        property bool active: false
        signal clicked()

        Layout.fillWidth: true
        Layout.preferredHeight: 40
        radius: 11
        color: active
               ? Qt.rgba(245/255, 166/255, 68/255, 0.14)
               : (navArea.containsMouse ? Qt.rgba(1, 1, 1, 0.06) : "transparent")

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 10

            Image {
                Layout.preferredWidth: 16
                Layout.preferredHeight: 16
                source: iconSource
                sourceSize: Qt.size(32, 32)
                fillMode: Image.PreserveAspectFit
                opacity: active ? 1.0 : 0.72
                smooth: true
            }

            Text {
                Layout.fillWidth: true
                text: label
                font.family: Theme.fontFamily
                font.pixelSize: 13
                font.weight: active ? Font.DemiBold : Font.Medium
                color: active ? Theme.accentGold : Theme.textLight
                elide: Text.ElideRight
            }
        }

        MouseArea {
            id: navArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: parent.clicked()
        }
    }

    component TextLinkBtn: Item {
        property string label: ""
        property color normalColor: Theme.textSecondary
        property color hoverColor: Theme.accentGold
        signal clicked()

        implicitWidth: linkTxt.implicitWidth + 8
        implicitHeight: 28

        Text {
            id: linkTxt
            anchors.centerIn: parent
            text: parent.label
            font.family: Theme.fontFamily
            font.pixelSize: 12
            font.weight: Font.Medium
            color: linkArea.containsMouse ? parent.hoverColor : parent.normalColor
        }

        MouseArea {
            id: linkArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: parent.clicked()
        }
    }

    Flickable {
        anchors.fill: parent
        contentWidth: width
        contentHeight: Math.max(height, mainSurface.height + 36)
        clip: true
        ScrollBar.vertical: WinDropScrollBar {}
        SmoothScrollHelper { enablePressDelay: !root.isWide }

        // Главный стеклянный контейнер: Split-Card на Desktop, воздушная карточка на Mobile
        Rectangle {
            id: mainSurface
            anchors.horizontalCenter: parent.horizontalCenter
            y: Math.max(18, (parent.height - height) / 2)
            width: root.isWide ? Math.min(760, root.width - 48) : Math.min(400, root.width - 28)
            height: root.isWide
                    ? Math.max(468, rightCol.implicitHeight + 68)
                    : (rightCol.implicitHeight + 56)
            radius: root.isWide ? 24 : 22
            color: Qt.rgba(14/255, 18/255, 16/255, 0.86)
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.09)
            clip: true

            RowLayout {
                anchors.fill: parent
                spacing: 0

                // ================================================================
                // ЛЕВАЯ БРЕНДОВАЯ ПАНЕЛЬ (только Desktop >= 720px)
                // ================================================================
                Rectangle {
                    visible: root.isWide
                    Layout.preferredWidth: 278
                    Layout.fillHeight: true
                    gradient: Gradient {
                        orientation: Gradient.Vertical
                        GradientStop { position: 0.0; color: Qt.rgba(62/255, 34/255, 16/255, 0.56) }
                        GradientStop { position: 0.55; color: Qt.rgba(28/255, 21/255, 16/255, 0.62) }
                        GradientStop { position: 1.0; color: Qt.rgba(15/255, 18/255, 16/255, 0.78) }
                    }

                    // Деликатный правый разделитель
                    Rectangle {
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: 1
                        color: Qt.rgba(1, 1, 1, 0.07)
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 22
                        spacing: 14

                        // Бренд-заголовок
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            Item {
                                Layout.preferredWidth: 50
                                Layout.preferredHeight: 50

                                WindropAutumnLogo {
                                    anchors.centerIn: parent
                                    scale: 0.34
                                    running: !root.windowMinimized && appController.animationsEnabled
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2

                                Text {
                                    textFormat: Text.RichText
                                    text: "<span style='color:#FFFFFF; font-weight:700;'>Win</span><span style='color:#F8B368; font-weight:700;'>Drop</span>"
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 21
                                }

                                Text {
                                    text: "Приватный P2P-мессенджер"
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 11
                                    color: Theme.textSecondary
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            color: Qt.rgba(1, 1, 1, 0.07)
                        }

                        // Список сохранённых аккаунтов (чистые строки без коробок)
                        Text {
                            visible: appController.profiles.length > 0
                            text: "ПРОФИЛИ"
                            font.family: Theme.fontFamily
                            font.pixelSize: 10
                            font.weight: Font.Bold
                            font.letterSpacing: 1.1
                            color: Theme.textMuted
                        }

                        ListView {
                            id: sideProfilesList
                            visible: appController.profiles.length > 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            spacing: 4
                            model: appController.profiles

                            delegate: Rectangle {
                                required property var modelData
                                readonly property bool isSelected: root.authMode === 0 && modelData.id === root.selectedProfileId
                                readonly property bool confirmingDelete: modelData.id === root.confirmDeleteId

                                width: sideProfilesList.width
                                height: 50
                                radius: 12
                                color: isSelected
                                       ? Qt.rgba(245/255, 166/255, 68/255, 0.14)
                                       : (sideRowArea.containsMouse ? Qt.rgba(1, 1, 1, 0.05) : "transparent")

                                // Акцентная полоска слева у выбранного аккаунта
                                Rectangle {
                                    visible: isSelected
                                    anchors.left: parent.left
                                    anchors.leftMargin: 3
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 3
                                    height: 22
                                    radius: 2
                                    color: Theme.accentOrange
                                }

                                MouseArea {
                                    id: sideRowArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        root.selectedProfileId = modelData.id
                                        root.switchMode(0)
                                    }
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 8
                                    spacing: 10

                                    Rectangle {
                                        Layout.preferredWidth: 34
                                        Layout.preferredHeight: 34
                                        radius: 17
                                        gradient: Gradient {
                                            GradientStop { position: 0.0; color: isSelected ? "#F5A644" : "#3A3F3C" }
                                            GradientStop { position: 1.0; color: isSelected ? "#D46825" : "#252927" }
                                        }

                                        Text {
                                            anchors.centerIn: parent
                                            text: root.profileInitials(modelData.displayName)
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 12
                                            font.weight: Font.Bold
                                            color: isSelected ? "#1F1207" : Theme.textBright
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
                                            font.weight: isSelected ? Font.DemiBold : Font.Medium
                                            color: isSelected ? Theme.textBright : Theme.textLight
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: modelData.deviceId && modelData.deviceId.length > 0
                                                  ? modelData.deviceId
                                                  : "Локальный аккаунт"
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 10
                                            color: isSelected ? Theme.accentGold : Theme.textMuted
                                            elide: Text.ElideRight
                                        }
                                    }

                                    // Тихая кнопка удаления (видна при наведении или подтверждении)
                                    Rectangle {
                                        visible: sideRowArea.containsMouse || delSideArea.containsMouse || confirmingDelete
                                        Layout.preferredWidth: confirmingDelete ? 64 : 26
                                        Layout.preferredHeight: 26
                                        radius: 8
                                        color: confirmingDelete
                                               ? Qt.rgba(232/255, 76/255, 61/255, 0.28)
                                               : (delSideArea.containsMouse ? Qt.rgba(232/255, 76/255, 61/255, 0.16) : "transparent")

                                        Image {
                                            visible: !confirmingDelete
                                            anchors.centerIn: parent
                                            width: 13; height: 13
                                            source: "qrc:/resources/icons/trash.svg"
                                            sourceSize: Qt.size(26, 26)
                                            fillMode: Image.PreserveAspectFit
                                            opacity: delSideArea.containsMouse ? 1.0 : 0.6
                                        }

                                        Text {
                                            visible: confirmingDelete
                                            anchors.centerIn: parent
                                            text: "Удалить"
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 10
                                            font.weight: Font.DemiBold
                                            color: "#FF9A8B"
                                        }

                                        MouseArea {
                                            id: delSideArea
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

                        Item {
                            visible: appController.profiles.length === 0
                            Layout.fillHeight: true
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 1
                            color: Qt.rgba(1, 1, 1, 0.07)
                        }

                        // Действия внизу боковой панели
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 4

                            SidebarNavItem {
                                label: "Новый аккаунт"
                                iconSource: "qrc:/resources/icons/user_plus.svg"
                                active: root.authMode === 1
                                onClicked: root.switchMode(1)
                            }

                            SidebarNavItem {
                                label: "Перенести с устройства"
                                iconSource: "qrc:/resources/icons/folder.svg"
                                active: root.authMode === 2
                                onClicked: root.switchMode(2)
                            }
                        }
                    }
                }

                // ================================================================
                // ОСНОВНАЯ ПРАВАЯ ЗОНА (Desktop) / ЕДИНАЯ ЗОНА (Mobile)
                // ================================================================
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    ColumnLayout {
                        id: rightCol
                        anchors.centerIn: parent
                        width: Math.min(340, parent.width - (root.isWide ? 64 : 40))
                        spacing: 16

                        // Компактный бренд-заголовок (только на Mobile)
                        RowLayout {
                            visible: !root.isWide
                            Layout.alignment: Qt.AlignHCenter
                            spacing: 8

                            Image {
                                Layout.preferredWidth: 26
                                Layout.preferredHeight: 26
                                source: "qrc:/resources/icons/windrop_logo.svg"
                                sourceSize: Qt.size(52, 52)
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                            }

                            Text {
                                textFormat: Text.RichText
                                text: "<span style='color:#FFFFFF; font-weight:700;'>Win</span><span style='color:#F8B368; font-weight:700;'>Drop</span>"
                                font.family: Theme.fontFamily
                                font.pixelSize: 20
                            }
                        }

                        // === МОБИЛЬНЫЙ ПЕРЕКЛЮЧАТЕЛЬ ПРОФИЛЕЙ (круглые аватары + кружок "+") ===
                        Flickable {
                            visible: !root.isWide && root.authMode === 0 && appController.profiles.length > 1
                            Layout.fillWidth: true
                            Layout.preferredHeight: 74
                            contentWidth: Math.max(width, mobileAvatarRow.implicitWidth)
                            contentHeight: 74
                            clip: true
                            boundsBehavior: Flickable.StopAtBounds

                            Row {
                                id: mobileAvatarRow
                                anchors.horizontalCenter: parent.horizontalCenter
                                spacing: 14

                                Repeater {
                                    model: appController.profiles
                                    delegate: Item {
                                        required property var modelData
                                        readonly property bool isSel: modelData.id === root.selectedProfileId
                                        width: 58
                                        height: 74

                                        Column {
                                            anchors.centerIn: parent
                                            spacing: 5

                                            Rectangle {
                                                anchors.horizontalCenter: parent.horizontalCenter
                                                width: 46; height: 46; radius: 23
                                                color: "transparent"
                                                border.width: isSel ? 2 : 0
                                                border.color: Theme.accentGold

                                                Rectangle {
                                                    anchors.centerIn: parent
                                                    width: 40; height: 40; radius: 20
                                                    gradient: Gradient {
                                                        GradientStop { position: 0.0; color: isSel ? "#F5A644" : "#353B38" }
                                                        GradientStop { position: 1.0; color: isSel ? "#D46825" : "#222624" }
                                                    }

                                                    Text {
                                                        anchors.centerIn: parent
                                                        text: root.profileInitials(modelData.displayName)
                                                        font.family: Theme.fontFamily
                                                        font.pixelSize: 13
                                                        font.weight: Font.Bold
                                                        color: isSel ? "#1F1207" : Theme.textLight
                                                    }
                                                }
                                            }

                                            Text {
                                                width: 58
                                                horizontalAlignment: Text.AlignHCenter
                                                text: modelData.displayName
                                                font.family: Theme.fontFamily
                                                font.pixelSize: 11
                                                font.weight: isSel ? Font.DemiBold : Font.Normal
                                                color: isSel ? Theme.textBright : Theme.textMuted
                                                elide: Text.ElideRight
                                            }
                                        }

                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: {
                                                root.selectedProfileId = modelData.id
                                                root.confirmDeleteId = ""
                                                appController.clearAuthError()
                                            }
                                        }
                                    }
                                }

                                // Кружок "+" для нового профиля
                                Item {
                                    width: 58
                                    height: 74

                                    Column {
                                        anchors.centerIn: parent
                                        spacing: 5

                                        Rectangle {
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            width: 44; height: 44; radius: 22
                                            color: Qt.rgba(1, 1, 1, 0.06)
                                            border.width: 1
                                            border.color: Qt.rgba(1, 1, 1, 0.14)

                                            Text {
                                                anchors.centerIn: parent
                                                text: "+"
                                                font.family: Theme.fontFamily
                                                font.pixelSize: 20
                                                color: Theme.textLight
                                            }
                                        }

                                        Text {
                                            width: 58
                                            horizontalAlignment: Text.AlignHCenter
                                            text: "Новый"
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 11
                                            color: Theme.textMuted
                                        }
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.switchMode(1)
                                    }
                                }
                            }
                        }

                        // === ШАПКА РЕЖИМА 0 (ВХОД): Крупный аватар + имя + ID ===
                        ColumnLayout {
                            visible: root.authMode === 0 && root.selectedProfile !== null
                            Layout.fillWidth: true
                            spacing: 8

                            Item {
                                visible: root.isWide || appController.profiles.length <= 1
                                Layout.alignment: Qt.AlignHCenter
                                Layout.preferredWidth: 82
                                Layout.preferredHeight: 82

                                // Мягкое свечение вокруг аватара
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 82; height: 82; radius: 41
                                    color: Qt.rgba(245/255, 166/255, 68/255, 0.12)
                                }

                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 68; height: 68; radius: 34
                                    gradient: Gradient {
                                        GradientStop { position: 0.0; color: "#F7AF52" }
                                        GradientStop { position: 1.0; color: "#D16322" }
                                    }

                                    Text {
                                        anchors.centerIn: parent
                                        text: root.selectedProfile ? root.profileInitials(root.selectedProfile.displayName) : "?"
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 24
                                        font.weight: Font.Bold
                                        color: "#1F1207"
                                    }
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                text: root.selectedProfile ? root.selectedProfile.displayName : "WinDrop"
                                font.family: Theme.fontFamily
                                font.pixelSize: 21
                                font.weight: Font.Bold
                                color: Theme.textBright
                                elide: Text.ElideRight
                            }

                            Rectangle {
                                Layout.alignment: Qt.AlignHCenter
                                implicitWidth: idBadgeTxt.implicitWidth + 18
                                implicitHeight: 24
                                radius: 12
                                color: Qt.rgba(1, 1, 1, 0.05)

                                Text {
                                    id: idBadgeTxt
                                    anchors.centerIn: parent
                                    text: (root.selectedProfile && root.selectedProfile.deviceId && root.selectedProfile.deviceId.length > 0)
                                          ? root.selectedProfile.deviceId
                                          : "Локальное хранилище"
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 11
                                    font.weight: Font.Medium
                                    color: Theme.textSecondary
                                }
                            }
                        }

                        // === ШАПКА РЕЖИМА 1 / 2 (НОВЫЙ / ПЕРЕНОС) ===
                        ColumnLayout {
                            visible: root.authMode !== 0
                            Layout.fillWidth: true
                            spacing: 6

                            Text {
                                Layout.fillWidth: true
                                horizontalAlignment: root.isWide ? Text.AlignLeft : Text.AlignHCenter
                                text: root.authMode === 1 ? "Новый аккаунт" : "Перенос аккаунта"
                                font.family: Theme.fontFamily
                                font.pixelSize: 22
                                font.weight: Font.Bold
                                color: Theme.textBright
                            }

                            Text {
                                Layout.fillWidth: true
                                horizontalAlignment: root.isWide ? Text.AlignLeft : Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                text: root.authMode === 1
                                      ? "Создайте локальный профиль — ключи шифрования генерируются прямо на этом устройстве."
                                      : "Выберите файл .wdv, экспортированный с телефона или другого компьютера."
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                color: Theme.textSecondary
                                lineHeight: 1.35
                            }
                        }

                        // === ВЫБОР ФАЙЛА .wdv (режим 2) ===
                        Rectangle {
                            visible: root.authMode === 2
                            Layout.fillWidth: true
                            Layout.preferredHeight: 52
                            radius: 14
                            color: pickFileArea.containsMouse
                                   ? Qt.rgba(245/255, 166/255, 68/255, 0.12)
                                   : Qt.rgba(1, 1, 1, 0.05)
                            border.width: 1
                            border.color: root.importFileName.length > 0
                                          ? Qt.rgba(248/255, 179/255, 104/255, 0.65)
                                          : Qt.rgba(1, 1, 1, 0.10)

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 14
                                spacing: 11

                                Rectangle {
                                    Layout.preferredWidth: 32
                                    Layout.preferredHeight: 32
                                    radius: 9
                                    color: Qt.rgba(245/255, 166/255, 68/255, 0.14)

                                    Image {
                                        anchors.centerIn: parent
                                        width: 16; height: 16
                                        source: "qrc:/resources/icons/folder.svg"
                                        sourceSize: Qt.size(32, 32)
                                        fillMode: Image.PreserveAspectFit
                                        smooth: true
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    Text {
                                        Layout.fillWidth: true
                                        text: root.importFileName.length > 0
                                              ? root.importFileName
                                              : "Выбрать файл профиля (.wdv)"
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 13
                                        font.weight: Font.Medium
                                        color: root.importFileName.length > 0 ? Theme.textBright : Theme.textLight
                                        elide: Text.ElideMiddle
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: root.importFileName.length > 0 ? "Нажмите, чтобы выбрать другой" : "Загрузки / WinDrop"
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 11
                                        color: Theme.textMuted
                                    }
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

                        // === ПОЛЯ ВВОДА (чистый минимализм без нагромождения рамок) ===
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            // Имя (режим 1)
                            TextField {
                                id: nameField
                                visible: root.authMode === 1
                                Layout.fillWidth: true
                                Layout.preferredHeight: 46
                                leftPadding: 14
                                rightPadding: 14
                                placeholderText: "Ваше имя или никнейм"
                                placeholderTextColor: Theme.textMuted
                                color: Theme.textBright
                                font.family: Theme.fontFamily
                                font.pixelSize: 14
                                onTextChanged: appController.clearAuthError()
                                onAccepted: passField.forceActiveFocus()
                                background: Rectangle {
                                    radius: 13
                                    color: Qt.rgba(1, 1, 1, 0.06)
                                    border.width: 1
                                    border.color: nameField.activeFocus
                                                  ? Qt.rgba(248/255, 179/255, 104/255, 0.65)
                                                  : Qt.rgba(1, 1, 1, 0.08)
                                }
                            }

                            // Пароль с иконкой замка и кнопкой показать/скрыть
                            TextField {
                                id: passField
                                Layout.fillWidth: true
                                Layout.preferredHeight: 46
                                leftPadding: 40
                                rightPadding: 46
                                echoMode: root.showPassword ? TextInput.Normal : TextInput.Password
                                placeholderText: root.authMode === 1
                                                 ? "Придумайте пароль (от 4 символов)"
                                                 : (root.authMode === 2 ? "Пароль от этого профиля" : "Введите пароль или PIN")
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
                                    radius: 13
                                    color: Qt.rgba(1, 1, 1, 0.06)
                                    border.width: 1
                                    border.color: passField.activeFocus
                                                  ? Qt.rgba(248/255, 179/255, 104/255, 0.65)
                                                  : Qt.rgba(1, 1, 1, 0.08)
                                }

                                Image {
                                    anchors.left: parent.left
                                    anchors.leftMargin: 13
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 16; height: 16
                                    source: "qrc:/resources/icons/lock.svg"
                                    sourceSize: Qt.size(32, 32)
                                    fillMode: Image.PreserveAspectFit
                                    opacity: passField.activeFocus ? 0.85 : 0.45
                                    smooth: true
                                }

                                // Переключатель видимости пароля
                                Item {
                                    anchors.right: parent.right
                                    anchors.rightMargin: 6
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 34; height: 34

                                    Canvas {
                                        id: eyeCanvas
                                        anchors.centerIn: parent
                                        width: 18; height: 18
                                        property bool revealed: root.showPassword
                                        property bool hovered: eyeArea.containsMouse
                                        onRevealedChanged: requestPaint()
                                        onHoveredChanged: requestPaint()
                                        onPaint: {
                                            var ctx = getContext("2d")
                                            ctx.clearRect(0, 0, width, height)
                                            ctx.strokeStyle = hovered ? "#F8B368" : "#9A938A"
                                            ctx.lineWidth = 1.5
                                            ctx.lineCap = "round"
                                            ctx.lineJoin = "round"

                                            // Контур глаза
                                            ctx.beginPath()
                                            ctx.moveTo(1.5, 9)
                                            ctx.quadraticCurveTo(9, 2.5, 16.5, 9)
                                            ctx.quadraticCurveTo(9, 15.5, 1.5, 9)
                                            ctx.stroke()

                                            // Зрачок
                                            ctx.beginPath()
                                            ctx.arc(9, 9, 2.3, 0, Math.PI * 2)
                                            ctx.stroke()

                                            // Перечёркивание, если пароль скрыт
                                            if (!revealed) {
                                                ctx.beginPath()
                                                ctx.moveTo(3, 15)
                                                ctx.lineTo(15, 3)
                                                ctx.stroke()
                                            }
                                        }
                                    }

                                    MouseArea {
                                        id: eyeArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.showPassword = !root.showPassword
                                    }
                                }
                            }

                            // Подтверждение пароля (режим 1)
                            TextField {
                                id: confirmField
                                visible: root.authMode === 1
                                Layout.fillWidth: true
                                Layout.preferredHeight: 46
                                leftPadding: 40
                                rightPadding: 14
                                echoMode: root.showPassword ? TextInput.Normal : TextInput.Password
                                placeholderText: "Повторите пароль"
                                placeholderTextColor: Theme.textMuted
                                color: Theme.textBright
                                font.family: Theme.fontFamily
                                font.pixelSize: 14
                                onTextChanged: appController.clearAuthError()
                                onAccepted: root.submitAuth()
                                background: Rectangle {
                                    radius: 13
                                    color: Qt.rgba(1, 1, 1, 0.06)
                                    border.width: 1
                                    border.color: confirmField.activeFocus
                                                  ? Qt.rgba(248/255, 179/255, 104/255, 0.65)
                                                  : Qt.rgba(1, 1, 1, 0.08)
                                }

                                Image {
                                    anchors.left: parent.left
                                    anchors.leftMargin: 13
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 16; height: 16
                                    source: "qrc:/resources/icons/key.svg"
                                    sourceSize: Qt.size(32, 32)
                                    fillMode: Image.PreserveAspectFit
                                    opacity: confirmField.activeFocus ? 0.85 : 0.45
                                    smooth: true
                                }
                            }
                        }

                        // Строка «Запомнить меня» с плавным переключателем + (на мобильном) удаление текущего профиля
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Item {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 26

                                RowLayout {
                                    anchors.fill: parent
                                    spacing: 10

                                    Rectangle {
                                        Layout.preferredWidth: 18
                                        Layout.preferredHeight: 18
                                        radius: 6
                                        color: root.rememberMe ? Theme.accentOrange : Qt.rgba(1, 1, 1, 0.06)
                                        border.width: 1
                                        border.color: root.rememberMe ? Theme.accentOrange : Qt.rgba(1, 1, 1, 0.16)

                                        Canvas {
                                            visible: root.rememberMe
                                            anchors.centerIn: parent
                                            width: 12; height: 12
                                            onVisibleChanged: if (visible) requestPaint()
                                            onPaint: {
                                                var ctx = getContext("2d")
                                                ctx.clearRect(0, 0, width, height)
                                                ctx.strokeStyle = "#1E1106"
                                                ctx.lineWidth = 2.0
                                                ctx.lineCap = "round"
                                                ctx.lineJoin = "round"
                                                ctx.beginPath()
                                                ctx.moveTo(2.2, 6.2)
                                                ctx.lineTo(4.9, 9.0)
                                                ctx.lineTo(9.8, 3.3)
                                                ctx.stroke()
                                            }
                                        }
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: "Запомнить меня"
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 13
                                        color: remArea.containsMouse ? Theme.textBright : Theme.textLight
                                    }
                                }

                                MouseArea {
                                    id: remArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: root.rememberMe = !root.rememberMe
                                }
                            }

                            // На мобильном: компактная ссылка удаления выбранного профиля
                            TextLinkBtn {
                                visible: !root.isWide && root.authMode === 0 && root.selectedProfile !== null
                                label: root.confirmDeleteId === root.selectedProfileId ? "Точно удалить?" : "Удалить"
                                normalColor: root.confirmDeleteId === root.selectedProfileId ? "#FF9A8B" : Theme.textMuted
                                hoverColor: "#FF9A8B"
                                onClicked: {
                                    if (root.confirmDeleteId === root.selectedProfileId) {
                                        appController.deleteLocalProfile(root.selectedProfileId)
                                        root.confirmDeleteId = ""
                                    } else {
                                        root.confirmDeleteId = root.selectedProfileId
                                    }
                                }
                            }
                        }

                        // Ошибка авторизации
                        Rectangle {
                            visible: appController.authError.length > 0
                            Layout.fillWidth: true
                            Layout.preferredHeight: errTxt.implicitHeight + 16
                            radius: 12
                            color: Qt.rgba(232/255, 76/255, 61/255, 0.14)
                            border.width: 1
                            border.color: Qt.rgba(232/255, 76/255, 61/255, 0.36)

                            Text {
                                id: errTxt
                                anchors.fill: parent
                                anchors.margins: 8
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                wrapMode: Text.WordWrap
                                text: appController.authError
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                color: "#FFA294"
                            }
                        }

                        // Главная кнопка действия
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 46
                            radius: 13
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0.0; color: submitArea.containsMouse ? "#FBB85E" : "#F09E3C" }
                                GradientStop { position: 1.0; color: submitArea.containsMouse ? "#E47533" : "#D36322" }
                            }

                            Text {
                                anchors.centerIn: parent
                                text: root.authMode === 0
                                      ? "Войти"
                                      : (root.authMode === 1 ? "Создать аккаунт" : "Восстановить и войти")
                                font.family: Theme.fontFamily
                                font.pixelSize: 14
                                font.weight: Font.Bold
                                color: "#1E1106"
                            }

                            MouseArea {
                                id: submitArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.submitAuth()
                            }
                        }

                        // Мобильная нижняя навигация чистыми текстовыми ссылками (без рамок)
                        RowLayout {
                            visible: !root.isWide
                            Layout.alignment: Qt.AlignHCenter
                            spacing: 14

                            TextLinkBtn {
                                visible: root.authMode !== 0 && appController.hasExistingProfile
                                label: "← Назад ко входу"
                                onClicked: root.switchMode(0)
                            }

                            TextLinkBtn {
                                visible: root.authMode !== 1
                                label: "Новый аккаунт"
                                onClicked: root.switchMode(1)
                            }

                            Rectangle {
                                visible: (root.authMode === 0) || (root.authMode === 1 && appController.hasExistingProfile)
                                Layout.preferredWidth: 3
                                Layout.preferredHeight: 3
                                radius: 2
                                color: Theme.textMuted
                            }

                            TextLinkBtn {
                                visible: root.authMode !== 2
                                label: "Перенести (.wdv)"
                                onClicked: root.switchMode(2)
                            }
                        }
                    }
                }
            }
        }
    }
}
