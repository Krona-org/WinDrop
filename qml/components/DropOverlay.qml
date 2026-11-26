import QtQuick
import WinDrop

Rectangle {
    id: root
    color: Qt.rgba(10/255, 14/255, 12/255, 0.88)
    radius: 14

    // Пунктирная янтарная рамка
    Canvas {
        anchors.fill: parent
        anchors.margins: 24
        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            ctx.fillStyle = Qt.rgba(24/255, 32/255, 28/255, 0.55)
            ctx.strokeStyle = Qt.rgba(245/255, 166/255, 68/255, 0.86)
            ctx.lineWidth = 2.2
            ctx.setLineDash([8, 6])

            var r = 18
            var w = width - 2
            var h = height - 2
            var x = 1
            var y = 1

            ctx.beginPath()
            ctx.moveTo(x + r, y)
            ctx.lineTo(x + w - r, y)
            ctx.quadraticCurveTo(x + w, y, x + w, y + r)
            ctx.lineTo(x + w, y + h - r)
            ctx.quadraticCurveTo(x + w, y + h, x + w - r, y + h)
            ctx.lineTo(x + r, y + h)
            ctx.quadraticCurveTo(x, y + h, x, y + h - r)
            ctx.lineTo(x, y + r)
            ctx.quadraticCurveTo(x, y, x + r, y)
            ctx.closePath()
            ctx.fill()
            ctx.stroke()
        }
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
    }

    Column {
        anchors.centerIn: parent
        spacing: 12

        Image {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 56
            height: 56
            source: "qrc:/resources/icons/drop.svg"
            sourceSize: Qt.size(112, 112)
            smooth: true
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "Отпустите файлы или папки здесь для отправки"
            font.family: Theme.fontFamily
            font.pixelSize: 18
            font.weight: Font.Bold
            color: Theme.textBright
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "WinDrop автоматически подготовит их к быстрой передаче"
            font.family: Theme.fontFamily
            font.pixelSize: 13
            color: Theme.textSecondary
        }
    }
}
