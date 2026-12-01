import QtQuick
import WinDrop

// Коллаж-сетка для пачки фотографий (2 / 3 / 4+ фото с бейджем "+N")
Item {
    id: root

    property var albumInfo: ({ count: 0, paths: [], names: [] })
    property real gridWidth: 264

    signal photoClicked(string filePath, string fileName)
    signal openAllClicked()

    readonly property var paths: (albumInfo && albumInfo.paths) ? albumInfo.paths : []
    readonly property var names: (albumInfo && albumInfo.names) ? albumInfo.names : []
    readonly property int totalCount: (albumInfo && albumInfo.count) ? albumInfo.count : 0
    readonly property int shownCount: Math.min(4, paths.length)
    readonly property int extraCount: Math.max(0, totalCount - 4)
    readonly property real gap: 3

    implicitWidth: gridWidth
    implicitHeight: shownCount === 2 ? 142 : (shownCount === 3 ? 236 : 218)

    component AlbumTile: Rectangle {
        id: tile
        property string imgPath: ""
        property string imgName: ""
        property int moreBadgeCount: 0

        radius: 8
        clip: true
        color: Qt.rgba(0, 0, 0, 0.30)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.08)

        Image {
            anchors.fill: parent
            source: tile.imgPath.length > 0 ? appController.imagePreviewUrl(tile.imgPath) : ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            smooth: true
            sourceSize.width: 360
            opacity: status === Image.Ready ? 1 : 0
            Behavior on opacity {
                NumberAnimation { duration: 120 }
            }
        }

        // Тёмная стеклянная накладка "+N" на последней плитке, если фото больше 4
        Rectangle {
            visible: tile.moreBadgeCount > 0
            anchors.fill: parent
            color: Qt.rgba(8 / 255, 11 / 255, 10 / 255, 0.62)

            Text {
                anchors.centerIn: parent
                text: "+" + tile.moreBadgeCount
                font.family: Theme.fontFamily
                font.pixelSize: 22
                font.weight: Font.Bold
                color: Theme.textBright
            }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                if (tile.moreBadgeCount > 0)
                    root.openAllClicked()
                else if (tile.imgPath.length > 0)
                    root.photoClicked(tile.imgPath, tile.imgName)
            }
        }
    }

    // 2 фото рядом
    Row {
        visible: root.shownCount === 2
        anchors.fill: parent
        spacing: root.gap

        AlbumTile {
            width: (root.width - root.gap) / 2
            height: root.height
            imgPath: (root.shownCount === 2 && root.paths.length > 0) ? root.paths[0] : ""
            imgName: (root.shownCount === 2 && root.names.length > 0) ? root.names[0] : ""
        }
        AlbumTile {
            width: (root.width - root.gap) / 2
            height: root.height
            imgPath: (root.shownCount === 2 && root.paths.length > 1) ? root.paths[1] : ""
            imgName: (root.shownCount === 2 && root.names.length > 1) ? root.names[1] : ""
        }
    }

    // 3 фото: 1 крупное сверху + 2 снизу
    Column {
        visible: root.shownCount === 3
        anchors.fill: parent
        spacing: root.gap

        AlbumTile {
            width: root.width
            height: 132
            imgPath: (root.shownCount === 3 && root.paths.length > 0) ? root.paths[0] : ""
            imgName: (root.shownCount === 3 && root.names.length > 0) ? root.names[0] : ""
        }

        Row {
            width: root.width
            height: root.height - 132 - root.gap
            spacing: root.gap

            AlbumTile {
                width: (root.width - root.gap) / 2
                height: parent.height
                imgPath: (root.shownCount === 3 && root.paths.length > 1) ? root.paths[1] : ""
                imgName: (root.shownCount === 3 && root.names.length > 1) ? root.names[1] : ""
            }
            AlbumTile {
                width: (root.width - root.gap) / 2
                height: parent.height
                imgPath: (root.shownCount === 3 && root.paths.length > 2) ? root.paths[2] : ""
                imgName: (root.shownCount === 3 && root.names.length > 2) ? root.names[2] : ""
            }
        }
    }

    // 4+ фото: сетка 2x2, на 4-й плитке бейдж "+N"
    Grid {
        visible: root.shownCount >= 4
        anchors.fill: parent
        columns: 2
        spacing: root.gap

        Repeater {
            model: root.shownCount >= 4 ? 4 : 0
            delegate: AlbumTile {
                required property int index
                width: (root.width - root.gap) / 2
                height: (root.height - root.gap) / 2
                imgPath: index < root.paths.length ? root.paths[index] : ""
                imgName: index < root.names.length ? root.names[index] : ""
                moreBadgeCount: (index === 3) ? root.extraCount : 0
            }
        }
    }
}
