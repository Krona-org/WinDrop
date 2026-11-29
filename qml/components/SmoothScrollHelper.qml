import QtQuick

WheelHandler {
    id: helper

    property Flickable flickTarget: null
    property bool enablePressDelay: false
    property real baseWheelStep: 90
    property int animDuration: 105
    property real maxFlickSpeed: 7000
    property real deceleration: 3200
    property int listCacheBuffer: 1400

    target: null
    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad

    property Flickable _flick: null
    readonly property bool _touchDragEnabled: Qt.platform.os === "android" || Qt.platform.os === "ios" || helper.enablePressDelay
    property real _targetY: 0
    property double _lastWheelMs: 0
    property real _speedBoost: 1.0
    property int _lastDir: 0

    function stop() {
        _wheelAnim.stop();
    }

    function applyPhysics() {
        var f = helper._flick;
        if (!f)
            return;
        f.interactive = helper._touchDragEnabled;
        f.maximumFlickVelocity = helper.maxFlickSpeed;
        f.flickDeceleration = helper.deceleration;
        f.boundsBehavior = helper._touchDragEnabled ? Flickable.DragOverBounds : Flickable.StopAtBounds;
        f.synchronousDrag = true;
        f.pixelAligned = false;
        f.pressDelay = helper._touchDragEnabled ? 60 : 0;
        if (f.cacheBuffer !== undefined) {
            f.cacheBuffer = helper.listCacheBuffer;
        }
    }

    function resolveAndAttach() {
        var f = helper.flickTarget;
        if (!f) {
            if (helper.parent && helper.parent.contentHeight !== undefined && helper.parent.flickDeceleration !== undefined) {
                f = helper.parent;
            } else if (helper.parent && helper.parent.parent
                       && helper.parent.parent.contentHeight !== undefined
                       && helper.parent.parent.flickDeceleration !== undefined) {
                f = helper.parent.parent;
            }
        }
        if (!f)
            return;

        helper._flick = f;

        // Flickable::flickableData помещает дочерние объекты в contentItem (у ListView его width == 0).
        // Перепривязываем WheelHandler напрямую к самому Flickable/ListView, чтобы колесо мыши
        // перехватывалось по всей области вьюпорта.
        if (helper.parent !== f) {
            helper.parent = f;
        }

        applyPhysics();
    }

    Component.onCompleted: resolveAndAttach()
    onFlickTargetChanged: resolveAndAttach()
    on_TouchDragEnabledChanged: applyPhysics()

    property NumberAnimation _wheelAnim: NumberAnimation {
        target: helper._flick
        property: "contentY"
        duration: helper.animDuration
        easing.type: Easing.OutCubic
    }

    property Connections _dragConn: Connections {
        target: helper._flick
        ignoreUnknownSignals: true

        function onDraggingChanged() {
            if (helper._flick && helper._flick.dragging) {
                helper._wheelAnim.stop();
            }
        }

        function onFlickingChanged() {
            if (helper._flick && helper._flick.flicking) {
                helper._wheelAnim.stop();
            }
        }
    }

    onWheel: function(event) {
        var f = helper._flick;
        if (!f || f.contentHeight <= f.height + 1) {
            event.accepted = false;
            return;
        }

        var minY = f.originY;
        var maxY = f.originY + Math.max(0, f.contentHeight - f.height);

        // Высокоточный тачпад — 1:1 попиксельная прокрутка без лишней инерции
        if (event.pixelDelta && event.pixelDelta.y !== 0) {
            helper._wheelAnim.stop();
            f.contentY = Math.max(minY, Math.min(maxY, f.contentY - event.pixelDelta.y));
            event.accepted = true;
            return;
        }

        var angleY = event.angleDelta ? event.angleDelta.y : 0;
        if (angleY === 0) {
            event.accepted = false;
            return;
        }

        var now = Date.now();
        var dir = angleY > 0 ? -1 : 1;
        var dt = now - helper._lastWheelMs;

        // Умеренное ускорение при быстром вращении колеса без «скольжения»
        if (dt < 120 && dir === helper._lastDir) {
            helper._speedBoost = Math.min(1.75, helper._speedBoost * 1.18);
        } else if (dt > 180 || dir !== helper._lastDir) {
            helper._speedBoost = 1.0;
        }
        helper._lastWheelMs = now;
        helper._lastDir = dir;

        var steps = -angleY / 120.0;
        var delta = steps * helper.baseWheelStep * helper._speedBoost;

        var baseY = helper._wheelAnim.running ? helper._targetY : f.contentY;
        var destY = Math.max(minY, Math.min(maxY, baseY + delta));

        helper._targetY = destY;
        helper._wheelAnim.stop();
        helper._wheelAnim.from = f.contentY;
        helper._wheelAnim.to = destY;
        helper._wheelAnim.start();
        event.accepted = true;
    }
}
