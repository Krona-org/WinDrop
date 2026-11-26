import QtQuick
import QtQuick.Controls
import WinDrop

Rectangle {
    id: root
    property url iconSource
    property string tooltipText: ""
    property int iconSize: 16
    signal clicked()

    implicitWidth: 34
    implicitHeight: 34
    radius: width / 2
    color: mouseArea.containsMouse ? Qt.rgba(1, 1, 1, 0.13) : Qt.rgba(1, 1, 1, 0.05)
    border.width: 1
    border.color: mouseArea.containsMouse ? Theme.glassBorderHover : Theme.glassBorder

    Behavior on color {
        enabled: appController.animationsEnabled
        ColorAnimation { duration: 140 }
    }
    Behavior on border.color {
        enabled: appController.animationsEnabled
        ColorAnimation { duration: 140 }
    }

    Image {
        anchors.centerIn: parent
        width: root.iconSize
        height: root.iconSize
        source: root.iconSource
        sourceSize: Qt.size(root.iconSize * 2, root.iconSize * 2)
        fillMode: Image.PreserveAspectFit
        smooth: true
    }

    MouseArea {
        id: mouseArea
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }

    ToolTip.visible: mouseArea.containsMouse && root.tooltipText.length > 0
    ToolTip.text: root.tooltipText
    ToolTip.delay: 400
}
