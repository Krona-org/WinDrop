import QtQuick
import QtQuick.Layouts
import WinDrop

Item {
    id: root
    property bool isCurrentPage: true
    property bool windowMinimized: false

    signal infoRequested
    signal auditRequested

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: root.width < 520 ? 18 : 40
        anchors.rightMargin: root.width < 520 ? 18 : 40
        anchors.topMargin: 14
        anchors.bottomMargin: 24
        spacing: 0

        // Верхняя панель иконок (История, Инфо)
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Item {
                Layout.fillWidth: true
            }

            IconActionButton {
                iconSource: "qrc:/resources/icons/history.svg"
                iconSize: 16
                tooltipText: "Журнал аудита и истории передач"
                onClicked: root.auditRequested()
            }

            IconActionButton {
                iconSource: "qrc:/resources/icons/info.svg"
                iconSize: 16
                tooltipText: "О программе WinDrop"
                onClicked: root.infoRequested()
            }
        }

        Item {
            Layout.fillHeight: true
            Layout.preferredHeight: 2
        }

        // Центральный осенний анимированный логотип
        WindropAutumnLogo {
            Layout.alignment: Qt.AlignHCenter
            running: root.isCurrentPage && !root.windowMinimized && AppController.animationsEnabled
        }

        Item {
            Layout.preferredHeight: 20
        }

        // Имя устройства
        Text {
            Layout.alignment: Qt.AlignHCenter
            text: AppController.deviceAlias
            font.family: Theme.fontFamily
            font.pixelSize: 32
            font.weight: Font.Bold
            font.letterSpacing: -0.3
            color: Theme.textBright
        }

        Item {
            Layout.preferredHeight: 6
        }

        // LAN статус
        Text {
            Layout.alignment: Qt.AlignHCenter
            text: AppController.serverRunning ? ("LAN " + AppController.localIp + ":" + AppController.serverPort + " • Готов к получению") : "Сервер остановлен"
            font.family: Theme.fontFamily
            font.pixelSize: 14
            font.weight: Font.Medium
            color: AppController.serverRunning ? Theme.accentOrange : Theme.textSecondary
        }

        Item {
            Layout.preferredHeight: 10
        }

        // Криптографический Device ID (кликабельный для копирования)
        Rectangle {
            visible: AppController.myDeviceId.length > 0
            Layout.alignment: Qt.AlignHCenter
            implicitWidth: idPillRow.implicitWidth + 24
            implicitHeight: 28
            radius: 14
            color: idPillArea.containsMouse ? Qt.rgba(248 / 255, 179 / 255, 104 / 255, 0.16) : Qt.rgba(1, 1, 1, 0.05)
            border.width: 1
            border.color: idPillArea.containsMouse ? Theme.glassBorderHover : Theme.glassBorderSubtle

            RowLayout {
                id: idPillRow
                anchors.centerIn: parent
                spacing: 6

                Image {
                    Layout.preferredWidth: 13
                    Layout.preferredHeight: 13
                    source: "qrc:/resources/icons/key.svg"
                    sourceSize: Qt.size(26, 26)
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                }

                Text {
                    text: AppController.myDeviceId
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    color: Theme.textLight
                }

                Image {
                    Layout.preferredWidth: 12
                    Layout.preferredHeight: 12
                    source: "qrc:/resources/icons/copy.svg"
                    sourceSize: Qt.size(24, 24)
                    fillMode: Image.PreserveAspectFit
                    opacity: 0.65
                    smooth: true
                }
            }

            MouseArea {
                id: idPillArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: AppController.copyDeviceId()
            }
        }

        Item {
            Layout.fillHeight: true
            Layout.preferredHeight: 3
        }

        // Быстрое сохранение
        Text {
            Layout.alignment: Qt.AlignHCenter
            text: "Быстрое сохранение"
            font.family: Theme.fontFamily
            font.pixelSize: 13
            color: Theme.textLight
        }

        Item {
            Layout.preferredHeight: 10
        }

        AnimatedSegmentedControl {
            Layout.alignment: Qt.AlignHCenter
            model: ["Отключено", "Избранное", "Включено"]
            currentIndex: AppController.quickSaveMode
            onIndexSelected: function (idx) {
                AppController.quickSaveMode = idx;
            }
        }
    }
}
