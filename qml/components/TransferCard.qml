import QtQuick
import QtQuick.Layouts
import WinDrop

Rectangle {
    id: root
    visible: appController.transferActive
    implicitHeight: contentCol.implicitHeight + 32
    radius: 16
    color: Theme.transferBg
    border.width: 1
    border.color: Qt.rgba(245/255, 166/255, 68/255, 0.50)

    ColumnLayout {
        id: contentCol
        anchors.fill: parent
        anchors.leftMargin: 20
        anchors.rightMargin: 20
        anchors.topMargin: 16
        anchors.bottomMargin: 16
        spacing: 10

        RowLayout {
            Layout.fillWidth: true

            Text {
                text: appController.transferTitle
                font.family: Theme.fontFamily
                font.pixelSize: 15
                font.weight: Font.Bold
                color: Theme.textBright
                Layout.fillWidth: true
                elide: Text.ElideRight
            }

            Rectangle {
                implicitWidth: cancelLbl.implicitWidth + 36
                implicitHeight: 32
                radius: 16
                color: cancelArea.containsMouse ? Qt.rgba(245/255, 166/255, 68/255, 0.12) : "transparent"
                border.width: 1
                border.color: cancelArea.containsMouse ? Qt.rgba(245/255, 166/255, 68/255, 0.70) : Qt.rgba(245/255, 166/255, 68/255, 0.45)

                Text {
                    id: cancelLbl
                    anchors.centerIn: parent
                    text: appController.transferFinished ? "Закрыть" : "Отмена"
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    color: cancelArea.containsMouse ? Theme.accentGoldBright : Theme.accentGold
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

        Text {
            text: appController.transferFileInfo
            font.family: Theme.fontFamily
            font.pixelSize: 13
            color: "#D6CCC2"
            elide: Text.ElideMiddle
            Layout.fillWidth: true
        }

        // Прогресс-бар
        Rectangle {
            Layout.fillWidth: true
            height: 10
            radius: 5
            color: Qt.rgba(1, 1, 1, 0.08)

            Rectangle {
                width: parent.width * Math.max(0, Math.min(1, appController.transferProgress / 100.0))
                height: parent.height
                radius: 5
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Theme.accentOrange }
                    GradientStop { position: 1.0; color: Theme.accentCopper }
                }

                Behavior on width {
                    enabled: appController.animationsEnabled
                    NumberAnimation { duration: 120; easing.type: Easing.OutQuad }
                }
            }
        }

        Text {
            text: appController.transferStats
            font.family: Theme.fontFamily
            font.pixelSize: 12
            font.weight: appController.transferFinished ? Font.DemiBold : Font.Medium
            color: appController.transferFinished ? Theme.accentMint : Theme.accentGold
        }
    }
}
