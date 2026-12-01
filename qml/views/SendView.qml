import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import WinDrop

Item {
    id: root

    signal openTextInputRequested()
    signal openManualIpRequested()

    FileDialog {
        id: fileDialog
        title: "Выбрать файл для передачи"
        fileMode: FileDialog.OpenFiles
        nameFilters: [
            "Все поддерживаемые (*.*)",
            "Архивы (*.zip *.rar *.7z *.tar *.gz *.bz2 *.xz *.iso)",
            "Видео (*.mp4 *.mkv *.avi *.mov *.wmv *.webm *.m4v)",
            "Музыка и аудио (*.mp3 *.wav *.flac *.aac *.ogg *.m4a *.opus)",
            "Изображения (*.png *.jpg *.jpeg *.gif *.webp *.bmp *.svg)",
            "Документы (*.pdf *.docx *.doc *.txt *.rtf *.xlsx *.xls *.pptx)"
        ]
        onAccepted: AppController.selectLocalFiles(selectedFiles)
    }

    FolderDialog {
        id: folderDialog
        title: "Выбрать папку"
        onAccepted: AppController.selectLocalFolder(selectedFolder)
    }

    Flickable {
        id: sendScroll
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: sendRootCol.implicitHeight
        ScrollBar.vertical: WinDropScrollBar {}
        SmoothScrollHelper {
            enablePressDelay: root.width < 520
        }

        ColumnLayout {
            id: sendRootCol
            width: sendScroll.width
            spacing: 14

            Item { Layout.preferredHeight: 10 }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: root.width < 520 ? 16 : 40
                Layout.rightMargin: root.width < 520 ? 16 : 40
                Layout.bottomMargin: 24
                spacing: 14

                // 1. БЛОК ВЫБОРКИ (4 плитки)
                ColumnLayout {
                    visible: !AppController.hasSelection
                    opacity: visible ? 1.0 : 0.0
                    Layout.fillWidth: true
                    spacing: 12

                    Behavior on opacity {
                        enabled: AppController.animationsEnabled
                        NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
                    }

                    Text {
                        text: "Выборка данных"
                        font.family: Theme.fontFamily
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        color: Theme.accentGold
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 10

                        TileActionButton {
                            text: "Файл"
                            iconSource: "qrc:/resources/icons/file.svg"
                            onClicked: fileDialog.open()
                        }

                        TileActionButton {
                            text: "Папка"
                            iconSource: "qrc:/resources/icons/folder.svg"
                            onClicked: folderDialog.open()
                        }

                        TileActionButton {
                            text: "Текст"
                            iconSource: "qrc:/resources/icons/text.svg"
                            onClicked: root.openTextInputRequested()
                        }

                        TileActionButton {
                            text: "Вставить"
                            iconSource: "qrc:/resources/icons/paste.svg"
                            onClicked: AppController.selectFromClipboard()
                        }
                    }
                }

                // 2. КАРТОЧКА ВЫБОРКИ
                Rectangle {
                    visible: AppController.hasSelection
                    opacity: visible ? 1.0 : 0.0
                    Layout.fillWidth: true
                    implicitHeight: selCardCol.implicitHeight + 36
                    radius: 16
                    color: Theme.glassBg
                    border.width: 1
                    border.color: Theme.glassBorder

                    Behavior on opacity {
                        enabled: AppController.animationsEnabled
                        NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
                    }

                    ColumnLayout {
                        id: selCardCol
                        anchors.fill: parent
                        anchors.leftMargin: 20
                        anchors.rightMargin: 20
                        anchors.topMargin: 18
                        anchors.bottomMargin: 18
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true

                            Text {
                                text: "Выбранные элементы"
                                font.family: Theme.fontFamily
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                                color: Theme.accentGold
                            }

                            Item { Layout.fillWidth: true }

                            Rectangle {
                                width: 28
                                height: 28
                                radius: 14
                                color: closeSelArea.containsMouse ? Qt.rgba(1, 1, 1, 0.15) : Qt.rgba(1, 1, 1, 0.05)
                                border.width: 1
                                border.color: closeSelArea.containsMouse ? Qt.rgba(1, 1, 1, 0.25) : Qt.rgba(1, 1, 1, 0.10)

                                Image {
                                    anchors.centerIn: parent
                                    width: 12
                                    height: 12
                                    source: "qrc:/resources/icons/close.svg"
                                    sourceSize: Qt.size(24, 24)
                                }

                                MouseArea {
                                    id: closeSelArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: AppController.clearSelection()
                                }
                            }
                        }

                        Text {
                            text: "Файлов: " + AppController.selectionCount + (AppController.selectionName ? (" • " + AppController.selectionName) : "")
                            font.family: Theme.fontFamily
                            font.pixelSize: 14
                            color: Theme.textLight
                            elide: Text.ElideMiddle
                            Layout.fillWidth: true
                        }

                        Text {
                            text: "Размер: " + AppController.selectionSize
                            font.family: Theme.fontFamily
                            font.pixelSize: 14
                            color: Theme.textLight
                        }

                        Rectangle {
                            width: 46
                            height: 42
                            radius: 10
                            color: Qt.rgba(1, 1, 1, 0.06)
                            border.width: 1
                            border.color: Theme.glassBorder

                            Image {
                                anchors.centerIn: parent
                                width: 20
                                height: 20
                                source: AppController.selectionIcon
                                sourceSize: Qt.size(40, 40)
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            Item { Layout.fillWidth: true }

                            Rectangle {
                                implicitWidth: editLbl.implicitWidth + 40
                                implicitHeight: 36
                                radius: 18
                                color: editArea.containsMouse ? Qt.rgba(245/255, 166/255, 68/255, 0.12) : "transparent"
                                border.width: 1
                                border.color: editArea.containsMouse ? Qt.rgba(245/255, 166/255, 68/255, 0.70) : Qt.rgba(245/255, 166/255, 68/255, 0.45)

                                Text {
                                    id: editLbl
                                    anchors.centerIn: parent
                                    text: "Редактировать"
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                    color: editArea.containsMouse ? Theme.accentGoldBright : Theme.accentGold
                                }

                                MouseArea {
                                    id: editArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: fileDialog.open()
                                }
                            }

                            Rectangle {
                                implicitWidth: addLbl.implicitWidth + 44
                                implicitHeight: 36
                                radius: 18
                                gradient: Gradient {
                                    orientation: Gradient.Horizontal
                                    GradientStop { position: 0.0; color: addArea.containsMouse ? "#FFB75E" : Theme.accentOrange }
                                    GradientStop { position: 1.0; color: addArea.containsMouse ? "#ED7B38" : Theme.accentCopper }
                                }
                                border.width: 1
                                border.color: addArea.containsMouse ? Qt.rgba(1, 1, 1, 0.45) : Qt.rgba(1, 1, 1, 0.25)

                                Text {
                                    id: addLbl
                                    anchors.centerIn: parent
                                    text: "＋ Добавить"
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 14
                                    font.weight: Font.Bold
                                    color: "#241407"
                                }

                                MouseArea {
                                    id: addArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: fileDialog.open()
                                }
                            }
                        }
                    }
                }

                // 3. ПЛАШКА АКТИВНОЙ ПЕРЕДАЧИ
                TransferCard {
                    Layout.fillWidth: true
                }

                Item { Layout.preferredHeight: 6 }

                // 4. СЕКЦИЯ: Устройства поблизости
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Text {
                        text: "Устройства поблизости"
                        font.family: Theme.fontFamily
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        color: Theme.accentGold
                    }

                    Item { Layout.preferredWidth: 6 }

                    IconActionButton {
                        iconSource: "qrc:/resources/icons/refresh.svg"
                        tooltipText: "Поиск устройств в сети"
                        onClicked: AppController.refreshDevices()
                    }

                    IconActionButton {
                        iconSource: "qrc:/resources/icons/target.svg"
                        tooltipText: "Ручной ввод адреса"
                        onClicked: root.openManualIpRequested()
                    }

                    IconActionButton {
                        iconSource: "qrc:/resources/icons/heart.svg"
                        tooltipText: "Избранные устройства"
                    }

                    IconActionButton {
                        iconSource: "qrc:/resources/icons/settings.svg"
                        tooltipText: "Настройки обнаружения"
                    }

                    Item { Layout.fillWidth: true }
                }

                // 5. Список устройств или пустое состояние
                ColumnLayout {
                    visible: AppController.deviceModel.count === 0
                    Layout.fillWidth: true
                    Layout.topMargin: 28
                    Layout.bottomMargin: 24
                    spacing: 10

                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: 52
                        Layout.preferredHeight: 52
                        radius: 26
                        color: Qt.rgba(245/255, 166/255, 68/255, 0.10)
                        border.width: 1
                        border.color: Qt.rgba(245/255, 166/255, 68/255, 0.30)

                        Image {
                            anchors.centerIn: parent
                            width: 24
                            height: 24
                            source: "qrc:/resources/icons/radar.svg"
                            sourceSize: Qt.size(48, 48)
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                        }
                    }

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: "Поиск устройств поблизости..."
                        font.family: Theme.fontFamily
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        color: Theme.textBright
                    }

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        horizontalAlignment: Text.AlignHCenter
                        text: "Откройте WinDrop на другом ПК на вкладке «Получить»,\nили нажмите значок мишени выше для прямого ввода IP."
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        color: Theme.textSecondary
                    }
                }

                ColumnLayout {
                    visible: AppController.deviceModel.count > 0
                    Layout.fillWidth: true
                    spacing: 8

                    Repeater {
                        model: AppController.deviceModel

                        delegate: DeviceCard {
                            Layout.fillWidth: true
                            deviceId: model.deviceId
                            alias: model.alias
                            ip: model.ip
                            deviceType: model.deviceType
                            isOnline: model.isOnline
                            onSendRequested: function(id) {
                                AppController.sendToDevice(id)
                            }
                        }
                    }
                }
            }
        }
    }
}
