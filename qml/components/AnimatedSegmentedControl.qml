import QtQuick
import WinDrop

Rectangle {
    id: root

    property var model: ["Отключено", "Избранное", "Включено"]
    property int currentIndex: 0
    signal indexSelected(int index)

    implicitWidth: 320
    implicitHeight: 40
    radius: 20
    color: Qt.rgba(14/255, 18/255, 16/255, 0.85)
    border.width: 1
    border.color: Theme.glassBorder

    readonly property real segmentWidth: (width - 6) / Math.max(1, model.length)

    // Скользящая янтарная капсула
    Rectangle {
        id: pill
        y: 3
        x: 3 + root.currentIndex * root.segmentWidth
        width: root.segmentWidth
        height: root.height - 6
        radius: 17
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Theme.accentOrange }
            GradientStop { position: 1.0; color: Theme.accentCopper }
        }

        Behavior on x {
            enabled: appController.animationsEnabled
            NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
        }
    }

    Row {
        anchors.fill: parent
        anchors.margins: 3

        Repeater {
            model: root.model

            Item {
                width: root.segmentWidth
                height: root.height - 6

                Text {
                    anchors.centerIn: parent
                    text: modelData
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    font.weight: index === root.currentIndex ? Font.DemiBold : Font.Medium
                    color: index === root.currentIndex ? "#241407" : Theme.textLight

                    Behavior on color {
                        enabled: appController.animationsEnabled
                        ColorAnimation { duration: 150 }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (root.currentIndex !== index) {
                            root.currentIndex = index
                            root.indexSelected(index)
                        }
                    }
                }
            }
        }
    }
}
