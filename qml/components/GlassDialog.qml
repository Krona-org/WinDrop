import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import WinDrop

Popup {
    id: root
    anchors.centerIn: Overlay.overlay
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    padding: 0

    property string titleText: ""
    property string primaryText: "ОК"
    property string secondaryText: "Отмена"
    property bool showSecondary: true
    default property alias bodyData: bodyContainer.data

    signal accepted()
    signal rejected()

    Overlay.modal: Rectangle {
        color: Qt.rgba(0, 0, 0, 0.58)
    }

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 150; easing.type: Easing.OutCubic }
        NumberAnimation { property: "scale"; from: 0.94; to: 1.0; duration: 150; easing.type: Easing.OutCubic }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 110; easing.type: Easing.InCubic }
    }

    background: Rectangle {
        implicitWidth: Math.min(420, Overlay.overlay ? Overlay.overlay.width - 28 : 360)
        radius: 18
        color: Qt.rgba(16/255, 22/255, 19/255, 0.96)
        border.width: 1
        border.color: Theme.glassBorderHover
    }

    contentItem: ColumnLayout {
        spacing: 16

        Item {
            Layout.fillWidth: true
            Layout.topMargin: 20
            Layout.leftMargin: 24
            Layout.rightMargin: 24
            implicitHeight: titleLabel.implicitHeight

            Text {
                id: titleLabel
                text: root.titleText
                font.family: Theme.fontFamily
                font.pixelSize: 16
                font.weight: Font.Bold
                color: Theme.accentGold
                width: parent.width
                elide: Text.ElideRight
            }
        }

        ColumnLayout {
            id: bodyContainer
            Layout.fillWidth: true
            Layout.leftMargin: 24
            Layout.rightMargin: 24
            spacing: 10
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 24
            Layout.rightMargin: 24
            Layout.bottomMargin: 20
            spacing: 10

            Item { Layout.fillWidth: true }

            Rectangle {
                visible: root.showSecondary
                implicitWidth: secLbl.implicitWidth + 36
                implicitHeight: 36
                radius: 18
                color: secArea.containsMouse ? Qt.rgba(245/255, 166/255, 68/255, 0.12) : "transparent"
                border.width: 1
                border.color: secArea.containsMouse ? Qt.rgba(245/255, 166/255, 68/255, 0.70) : Qt.rgba(245/255, 166/255, 68/255, 0.45)

                Text {
                    id: secLbl
                    anchors.centerIn: parent
                    text: root.secondaryText
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    color: Theme.accentGold
                }

                MouseArea {
                    id: secArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        root.rejected()
                        root.close()
                    }
                }
            }

            Rectangle {
                implicitWidth: primLbl.implicitWidth + 40
                implicitHeight: 36
                radius: 18
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: primArea.containsMouse ? "#FFB75E" : Theme.accentOrange }
                    GradientStop { position: 1.0; color: primArea.containsMouse ? "#ED7B38" : Theme.accentCopper }
                }
                border.width: 1
                border.color: Qt.rgba(1, 1, 1, 0.25)

                Text {
                    id: primLbl
                    anchors.centerIn: parent
                    text: root.primaryText
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.Bold
                    color: "#241407"
                }

                MouseArea {
                    id: primArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        root.accepted()
                        root.close()
                    }
                }
            }
        }
    }
}
