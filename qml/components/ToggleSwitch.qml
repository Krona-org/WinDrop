import QtQuick
import WinDrop

Item {
    id: root
    property bool checked: false
    signal toggled(bool checked)

    implicitWidth: 46
    implicitHeight: 26

    Rectangle {
        id: track
        anchors.fill: parent
        radius: height / 2
        color: root.checked ? Theme.accentOrange : Qt.rgba(1, 1, 1, 0.14)
        border.width: 1
        border.color: root.checked ? Qt.rgba(1, 1, 1, 0.25) : Theme.glassBorder

        Behavior on color {
            enabled: AppController.animationsEnabled
            ColorAnimation { duration: 180 }
        }

        Rectangle {
            id: thumb
            width: 20
            height: 20
            radius: 10
            anchors.verticalCenter: parent.verticalCenter
            x: root.checked ? parent.width - width - 3 : 3
            color: root.checked ? "#241407" : "#EDE8E3"

            Behavior on x {
                enabled: AppController.animationsEnabled
                NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            root.checked = !root.checked
            root.toggled(root.checked)
        }
    }
}
