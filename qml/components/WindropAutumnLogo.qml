import QtQuick

Item {
    id: root
    width: 160
    height: 160

    property bool running: true

    // 1. Мягкое фоновое сияние (halo glow)
    Rectangle {
        anchors.centerIn: parent
        width: 136
        height: 136
        radius: 68
        color: Qt.rgba(235/255, 138/255, 62/255, 50/255)
    }

    // 2. Внешнее орбитальное кольцо из 12 золотистых сегментов-дуг
    Canvas {
        id: outerRing
        anchors.fill: parent
        antialiasing: true
        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            var cx = width / 2
            var cy = height / 2
            var outerR = 64
            var innerR = 56
            var segments = 12
            var spanDeg = 20

            for (var i = 0; i < segments; ++i) {
                var startRad = (i * 30 + 5) * Math.PI / 180
                var endRad = (i * 30 + 5 + spanDeg) * Math.PI / 180

                ctx.beginPath()
                ctx.arc(cx, cy, outerR, startRad, endRad, false)
                ctx.arc(cx, cy, innerR, endRad, startRad, true)
                ctx.closePath()

                var alpha = (i % 2 === 0) ? (220 / 255) : (160 / 255)
                ctx.fillStyle = Qt.rgba(245/255, 166/255, 68/255, alpha)
                ctx.fill()
            }
        }

        RotationAnimation on rotation {
            from: 0
            to: 360
            duration: 9600
            loops: Animation.Infinite
            running: root.running
        }
    }

    // 3. Внутреннее контр-вращающееся кольцо из 6 теплых дуг
    Canvas {
        id: innerRing
        anchors.fill: parent
        antialiasing: true
        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            var cx = width / 2
            var cy = height / 2
            var outerR = 48
            var innerR = 42
            var segments = 6
            var spanDeg = 40

            for (var i = 0; i < segments; ++i) {
                var startRad = (i * 60 + 10) * Math.PI / 180
                var endRad = (i * 60 + 10 + spanDeg) * Math.PI / 180

                ctx.beginPath()
                ctx.arc(cx, cy, outerR, startRad, endRad, false)
                ctx.arc(cx, cy, innerR, endRad, startRad, true)
                ctx.closePath()

                ctx.fillStyle = Qt.rgba(230/255, 110/255, 45/255, 190/255)
                ctx.fill()
            }
        }

        RotationAnimation on rotation {
            from: 360
            to: 0
            duration: 6400
            loops: Animation.Infinite
            running: root.running
        }
    }

    // 4. Центральный пульсирующий логотип WinDrop
    Image {
        id: centerLogo
        anchors.centerIn: parent
        width: 60
        height: 60
        source: "qrc:/resources/icons/windrop_logo.svg"
        sourceSize: Qt.size(120, 120)
        smooth: true
        mipmap: true

        SequentialAnimation on scale {
            loops: Animation.Infinite
            running: root.running
            NumberAnimation { to: 1.05; duration: 1100; easing.type: Easing.InOutSine }
            NumberAnimation { to: 0.96; duration: 1100; easing.type: Easing.InOutSine }
        }
    }
}
