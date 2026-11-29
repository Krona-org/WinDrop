import QtQuick
import QtQuick.Controls
import WinDrop

ScrollBar {
    id: control
    policy: ScrollBar.AsNeeded
    hoverEnabled: true
    minimumSize: 0.08
    padding: 2

    contentItem: Rectangle {
        implicitWidth: (control.hovered || control.pressed) ? 7 : 4
        implicitHeight: 40
        radius: width / 2
        color: control.pressed
               ? Theme.accentOrange
               : (control.hovered ? Theme.accentGold : Qt.rgba(1, 1, 1, 0.28))
        opacity: (control.active || control.hovered || control.pressed) ? 0.92 : 0.0

        Behavior on implicitWidth {
            NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
        }
        Behavior on opacity {
            NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
        }
    }

    background: Item {}
}
