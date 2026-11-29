import QtQuick
import QtQuick.Layouts
import WinDrop

Rectangle {
    id: root
    visible: appController.transferActive
    implicitHeight: contentCol.implicitHeight + 28
    radius: 16
    color: Theme.transferBg
    border.width: 1
    border.color: Qt.rgba(245/255, 166/255, 68/255, 0.50)
    clip: true

    ColumnLayout {
        id: contentCol
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.topMargin: 14
        spacing: 9

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Text {
                text: appController.transferTitle
                font.family: Theme.fontFamily
                font.pixelSize: 14
                font.weight: Font.Bold
                color: Theme.textBright
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                elide: Text.ElideRight
            }

            Rectangle {
                Layout.preferredWidth: cancelLbl.implicitWidth + 28
                Layout.preferredHeight: 30
                radius: 15
                color: cancelArea.containsMouse ? Qt.rgba(245/255, 166/255, 68/255, 0.12) : "transparent"
                border.width: 1
                border.color: cancelArea.containsMouse ? Qt.rgba(245/255, 166/255, 68/255, 0.70) : Qt.rgba(245/255, 166/255, 68/255, 0.45)

                Text {
                    id: cancelLbl
                    anchors.centerIn: parent
                    text: appController.transferFinished ? "Закрыть" : "Отмена"
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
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
            Layout.minimumWidth: 0
        }

        // Прогресс-бар
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 8
            radius: 4
            color: Qt.rgba(1, 1, 1, 0.08)
            clip: true

            Rectangle {
                width: parent.width * Math.max(0, Math.min(1, appController.transferProgress / 100.0))
                height: parent.height
                radius: 4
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
            elide: Text.ElideMiddle
            Layout.fillWidth: true
            Layout.minimumWidth: 0
        }
    }
}
