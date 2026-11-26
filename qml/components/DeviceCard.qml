import QtQuick
import QtQuick.Layouts
import WinDrop

Rectangle {
    id: root
    property string deviceId: ""
    property string alias: ""
    property string ip: ""
    property string deviceType: ""
    property bool isOnline: true

    signal sendRequested(string deviceId)

    implicitHeight: 72
    radius: 16
    color: mouseArea.containsMouse ? Theme.glassBgHover : Theme.glassBg
    border.width: 1
    border.color: mouseArea.containsMouse ? Theme.glassBorderHover : Theme.glassBorder

    Behavior on color {
        enabled: appController.animationsEnabled
        ColorAnimation { duration: 150 }
    }
    Behavior on border.color {
        enabled: appController.animationsEnabled
        ColorAnimation { duration: 150 }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        spacing: 14

        // Иконка типа устройства
        Rectangle {
            Layout.preferredWidth: 38
            Layout.preferredHeight: 38
            radius: 19
            color: Qt.rgba(1, 1, 1, 0.05)
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.10)

            Image {
                anchors.centerIn: parent
                width: 20
                height: 20
                source: (root.deviceType === "Android" || root.deviceType === "iOS")
                        ? "qrc:/resources/icons/phone.svg"
                        : "qrc:/resources/icons/laptop.svg"
                sourceSize: Qt.size(40, 40)
                fillMode: Image.PreserveAspectFit
                smooth: true
            }
        }

        // Информация об устройстве
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3

            RowLayout {
                spacing: 8

                Text {
                    text: root.alias
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    color: Theme.textBright
                    elide: Text.ElideRight
                }

                Rectangle {
                    visible: root.isOnline
                    implicitWidth: badgeText.implicitWidth + 14
                    implicitHeight: 18
                    radius: 8
                    color: Qt.rgba(220/255, 110/255, 45/255, 0.22)
                    border.width: 1
                    border.color: Qt.rgba(245/255, 166/255, 68/255, 0.45)

                    Text {
                        id: badgeText
                        anchors.centerIn: parent
                        text: "В сети"
                        font.family: Theme.fontFamily
                        font.pixelSize: 10
                        font.weight: Font.Bold
                        color: Theme.accentGold
                    }
                }
            }

            Text {
                text: root.deviceType + " • " + root.ip
                font.family: Theme.fontFamily
                font.pixelSize: 12
                color: Theme.textSecondary
                elide: Text.ElideRight
                Layout.fillWidth: true
            }
        }

        Text {
            text: "Отправить  ➔"
            font.family: Theme.fontFamily
            font.pixelSize: 13
            font.weight: Font.DemiBold
            color: mouseArea.containsMouse ? Theme.accentGoldBright : Theme.accentGold
        }
    }

    MouseArea {
        id: mouseArea
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.sendRequested(root.deviceId)
    }
}
