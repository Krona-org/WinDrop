import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import WinDrop

Item {
    id: root

    readonly property bool isCompact: root.width < 520

    signal editAliasRequested()
    signal aboutRequested()
    signal auditRequested()
    signal backToChatRequested()

    FolderDialog {
        id: downloadFolderDialog
        title: "Выберите папку для сохранения файлов"
        onAccepted: AppController.setDownloadFolderFromUrl(selectedFolder)
    }

    component SettingsCard: Rectangle {
        default property alias content: cardCol.data
        property string headerTitle: ""

        Layout.fillWidth: true
        implicitHeight: cardCol.implicitHeight + (root.isCompact ? 26 : 32)
        radius: 16
        color: Theme.glassBg
        border.width: 1
        border.color: Theme.glassBorder
        clip: true

        ColumnLayout {
            id: cardCol
            anchors.fill: parent
            anchors.leftMargin: root.isCompact ? 14 : 20
            anchors.rightMargin: root.isCompact ? 14 : 20
            anchors.topMargin: root.isCompact ? 13 : 16
            anchors.bottomMargin: root.isCompact ? 13 : 16
            spacing: 12

            Text {
                text: headerTitle
                font.family: Theme.fontFamily
                font.pixelSize: root.isCompact ? 14 : 15
                font.weight: Font.Bold
                color: Theme.accentGold
                Layout.fillWidth: true
                elide: Text.ElideRight
            }
        }
    }

    component SettingActionText: Item {
        property string text: ""
        signal clicked()

        readonly property real maxAllowed: root.isCompact ? Math.max(120, root.width * 0.44) : 280
        implicitWidth: Math.min(maxAllowed, txt.implicitWidth + 8)
        implicitHeight: 28
        Layout.maximumWidth: maxAllowed

        Text {
            id: txt
            anchors.verticalCenter: parent.verticalCenter
            anchors.right: parent.right
            width: Math.min(implicitWidth, parent.width)
            horizontalAlignment: Text.AlignRight
            text: parent.text
            font.family: Theme.fontFamily
            font.pixelSize: root.isCompact ? 13 : 14
            font.weight: Font.Medium
            color: area.containsMouse ? Theme.accentGold : Theme.textPrimary
            elide: Text.ElideMiddle
        }

        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: parent.clicked()
        }
    }

    component SettingRow: RowLayout {
        property string label: ""
        default property alias control: controlSlot.data

        Layout.fillWidth: true
        spacing: 10

        Text {
            text: label
            font.family: Theme.fontFamily
            font.pixelSize: root.isCompact ? 13 : 14
            color: "#E6DFD8"
            Layout.fillWidth: true
            Layout.minimumWidth: 90
            wrapMode: Text.WordWrap
        }

        RowLayout {
            id: controlSlot
            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
            spacing: 8
        }
    }

    Flickable {
        id: settingsScroll
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: settingsRootCol.implicitHeight
        ScrollBar.vertical: WinDropScrollBar {}
        SmoothScrollHelper {
            enablePressDelay: root.isCompact
        }

        ColumnLayout {
            id: settingsRootCol
            width: settingsScroll.width
            spacing: 14

            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: root.isCompact ? 12 : 40
                Layout.rightMargin: root.isCompact ? 12 : 40
                Layout.topMargin: root.isCompact ? 14 : 20
                Layout.bottomMargin: 32
                spacing: 12

                // Заголовок с кнопкой возврата в чат
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Rectangle {
                        implicitWidth: root.isCompact ? 36 : (backRow.implicitWidth + 22)
                        implicitHeight: 36
                        radius: 18
                        color: backArea.containsMouse ? Qt.rgba(245/255, 166/255, 68/255, 0.16) : Qt.rgba(1, 1, 1, 0.06)
                        border.width: 1
                        border.color: backArea.containsMouse ? Theme.glassBorderHover : Theme.glassBorderSubtle

                        RowLayout {
                            id: backRow
                            anchors.centerIn: parent
                            spacing: 6

                            Image {
                                Layout.preferredWidth: 16
                                Layout.preferredHeight: 16
                                source: "qrc:/resources/icons/arrow_left.svg"
                                sourceSize: Qt.size(32, 32)
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                            }

                            Text {
                                visible: !root.isCompact
                                text: "Назад в чат"
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                font.weight: Font.Medium
                                color: Theme.textBright
                            }
                        }

                        MouseArea {
                            id: backArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.backToChatRequested()
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: "Настройки"
                        font.family: Theme.fontFamily
                        font.pixelSize: root.isCompact ? 18 : 20
                        font.weight: Font.DemiBold
                        color: Theme.textBright
                    }

                    Item { Layout.preferredWidth: root.isCompact ? 36 : 110 }
                }

                // 0. БЕЗОПАСНОСТЬ И КРИПТОПРОФИЛЬ
                SettingsCard {
                    headerTitle: "Безопасность и профиль"

                    SettingRow {
                        label: "ID устройства"
                        SettingActionText {
                            text: AppController.myDeviceId + " ⧉"
                            onClicked: AppController.copyDeviceId()
                        }
                    }
                    SettingRow {
                        label: "Код-приглашение"
                        SettingActionText {
                            text: "Скопировать WD1"
                            onClicked: AppController.copyInviteCode()
                        }
                    }
                    SettingRow {
                        label: "Шифрование"
                        Text {
                            text: "ChaCha20 • Ed25519"
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            color: Theme.accentMint
                            elide: Text.ElideRight
                            Layout.maximumWidth: root.isCompact ? 150 : 240
                        }
                    }
                    SettingRow {
                        label: "Перенос профиля"
                        SettingActionText {
                            text: "Экспорт .wdv"
                            onClicked: AppController.exportProfileToDownloads()
                        }
                    }
                    SettingRow {
                        label: "Журнал аудита"
                        SettingActionText {
                            text: "Таблица (" + AppController.auditModel.totalCount + ")"
                            onClicked: root.auditRequested()
                        }
                    }
                    SettingRow {
                        label: "Аккаунт"
                        SettingActionText {
                            text: "Сменить / Выйти"
                            onClicked: AppController.lockProfile()
                        }
                    }
                }

                // 1. ПОЛУЧЕНИЕ И ИСТОРИЯ
                SettingsCard {
                    headerTitle: "Файлы и история"

                    SettingRow {
                        label: "Автоприём от друзей"
                        ToggleSwitch {
                            checked: AppController.quickSaveFriends
                            onToggled: function(on) { AppController.quickSaveFriends = on }
                        }
                    }
                    SettingRow {
                        label: "Автоприём от всех (Quick Save)"
                        ToggleSwitch {
                            checked: AppController.quickSave
                            onToggled: function(on) { AppController.quickSave = on }
                        }
                    }
                    SettingRow {
                        visible: Qt.platform.os === "android"
                        label: "Доступ к хранилищу"
                        SettingActionText {
                            text: AppController.androidStorageGranted
                                  ? "Разрешён ✓"
                                  : "Выдать доступ →"
                            onClicked: AppController.requestAndroidStorageAccess()
                        }
                    }
                    SettingRow {
                        label: "Папка загрузок"
                        SettingActionText {
                            text: AppController.downloadFolder
                            onClicked: Qt.platform.os === "android"
                                       ? (AppController.androidStorageGranted
                                          ? AppController.openDownloadFolder()
                                          : AppController.requestAndroidStorageAccess())
                                       : downloadFolderDialog.open()
                        }
                    }
                    SettingRow {
                        label: "Сохранять историю чатов"
                        ToggleSwitch {
                            checked: AppController.saveHistory
                            onToggled: function(on) { AppController.saveHistory = on }
                        }
                    }
                }

                // 2. СЕТЬ
                SettingsCard {
                    headerTitle: "Сеть"

                    SettingRow {
                        label: "Локальный сервер"
                        IconActionButton {
                            iconSource: "qrc:/resources/icons/refresh.svg"
                            iconSize: 15
                            tooltipText: "Перезапустить сервер"
                            onClicked: AppController.restartServer()
                        }
                        IconActionButton {
                            iconSource: "qrc:/resources/icons/stop.svg"
                            iconSize: 15
                            tooltipText: "Остановить сервер"
                            onClicked: AppController.stopServer()
                        }
                    }
                    SettingRow {
                        label: "Имя устройства"
                        SettingActionText {
                            text: AppController.deviceAlias
                            onClicked: root.editAliasRequested()
                        }
                    }
                }

                // 3. ОБЩИЕ И ДРУГОЕ
                SettingsCard {
                    headerTitle: "Интерфейс и о программе"

                    SettingRow {
                        label: "Анимации"
                        ToggleSwitch {
                            checked: AppController.animationsEnabled
                            onToggled: function(on) { AppController.animationsEnabled = on }
                        }
                    }
                    SettingRow {
                        label: "О WinDrop"
                        SettingActionText {
                            text: "Открыть"
                            onClicked: root.aboutRequested()
                        }
                    }
                }
            }
        }
    }
}
