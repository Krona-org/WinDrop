import QtQuick
import WinDrop

Rectangle {
    id: root
    property string text: ""
    property url iconSource
    signal clicked()

    implicitWidth: 104
    implicitHeight: 82
    radius: 14
    color: mouseArea.containsMouse ? Theme.tileBgHover : Theme.tileBg
    border.width: 1
    border.color: mouseArea.containsMouse ? Theme.glassBorderHover : Theme.glassBorder
    scale: mouseArea.pressed ? 0.96 : (mouseArea.containsMouse ? 1.02 : 1.0)

    Behavior on color {
        enabled: AppController.animationsEnabled
        ColorAnimation { duration: 150 }
    }
    Behavior on border.color {
        enabled: AppController.animationsEnabled
        ColorAnimation { duration: 150 }
    }
    Behavior on scale {
        enabled: AppController.animationsEnabled
        NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
    }

    Column {
        anchors.centerIn: parent
        spacing: 9

        Image {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 22
            height: 22
            source: root.iconSource
            sourceSize: Qt.size(44, 44)
            fillMode: Image.PreserveAspectFit
            smooth: true
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.text
            font.family: Theme.fontFamily
            font.pixelSize: 13
            font.weight: Font.Medium
            color: Theme.textPrimary
        }
    }

    MouseArea {
        id: mouseArea
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
