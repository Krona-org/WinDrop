import QtQuick
import QtQuick.Layouts
import WinDrop

// Компактная плавающая полоса прогресса передачи (в стиле Telegram / Discord)
Rectangle {
    id: root
    visible: appController.transferActive
    implicitHeight: 48
    radius: 12
    color: Qt.rgba(16 / 255, 22 / 255, 19 / 255, 0.94)
    border.width: 1
    border.color: appController.transferFinished
                  ? Qt.rgba(116 / 255, 212 / 255, 192 / 255, 0.45)
                  : Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.38)
    clip: true

    // Автоматически скрываем завершённую плашку через 4 секунды
    Timer {
        id: autoHideTimer
        interval: 4000
        repeat: false
        onTriggered: {
            if (appController.transferFinished) {
                appController.cancelTransfer()
            }
        }
    }

    Connections {
        target: appController
        function onTransferStateChanged() {
            if (appController.transferActive && appController.transferFinished) {
                autoHideTimer.restart()
            } else {
                autoHideTimer.stop()
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 8
        anchors.bottomMargin: 3
        spacing: 10

        // Компактный круглый бейдж с процентом или галочкой
        Rectangle {
            Layout.preferredWidth: 32
            Layout.preferredHeight: 32
            radius: 16
            color: appController.transferFinished
                   ? Qt.rgba(116 / 255, 212 / 255, 192 / 255, 0.18)
                   : Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.16)
            border.width: 1
            border.color: appController.transferFinished
                          ? Qt.rgba(116 / 255, 212 / 255, 192 / 255, 0.55)
                          : Qt.rgba(245 / 255, 166 / 255, 68 / 255, 0.50)

            Text {
                anchors.centerIn: parent
                text: appController.transferFinished ? "✓" : (appController.transferProgress + "%")
                font.family: Theme.fontFamily
                font.pixelSize: appController.transferFinished ? 14 : 10
                font.weight: Font.Bold
                color: appController.transferFinished ? Theme.accentMint : Theme.accentGold
            }
        }

        // Две компактные строки: название и живая статистика
        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: 1

            RowLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 6

                Text {
                    text: appController.transferTitle
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    color: Theme.textBright
                    elide: Text.ElideRight
                    Layout.maximumWidth: 165
                }

                Text {
                    visible: appController.transferFileInfo.length > 0
                    text: "• " + appController.transferFileInfo
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                    color: Theme.textSecondary
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                }
            }

            Text {
                text: appController.transferStats
                font.family: Theme.fontFamily
                font.pixelSize: 11
                font.weight: appController.transferFinished ? Font.DemiBold : Font.Normal
                color: appController.transferFinished ? Theme.accentMint : Theme.accentGold
                elide: Text.ElideMiddle
                Layout.fillWidth: true
                Layout.minimumWidth: 0
            }
        }

        // Компактная кнопка закрытия/отмены
        Rectangle {
            Layout.preferredWidth: 26
            Layout.preferredHeight: 26
            radius: 13
            color: cancelArea.containsMouse ? Qt.rgba(1, 1, 1, 0.12) : "transparent"

            Image {
                anchors.centerIn: parent
                width: 11
                height: 11
                source: "qrc:/resources/icons/close.svg"
                sourceSize: Qt.size(22, 22)
                fillMode: Image.PreserveAspectFit
                opacity: cancelArea.containsMouse ? 1.0 : 0.7
            }

            MouseArea {
                id: cancelArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: appController.cancelTransfer()
            }
        }
    }

    // Тонкая полоса прогресса по нижней кромке
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 3
        color: Qt.rgba(1, 1, 1, 0.06)

        Rectangle {
            width: parent.width * Math.max(0, Math.min(1, appController.transferProgress / 100.0))
            height: parent.height
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: appController.transferFinished ? Theme.accentMint : Theme.accentOrange }
                GradientStop { position: 1.0; color: appController.transferFinished ? Theme.accentMint : Theme.accentCopper }
            }

            Behavior on width {
                enabled: appController.animationsEnabled
                NumberAnimation { duration: 120; easing.type: Easing.OutQuad }
            }
        }
    }
}
