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
    width: Math.min(820, Overlay.overlay ? Overlay.overlay.width - 24 : 760)
    height: Math.min(540, Overlay.overlay ? Overlay.overlay.height - 48 : 500)

    readonly property bool isCompact: root.width < 560
    property string selectedCategory: "ALL"

    readonly property var categoryOptions: [
        { key: "ALL",      label: "Все" },
        { key: "TRANSFER", label: "Передачи" },
        { key: "MESSAGE",  label: "Сообщения" },
        { key: "AUTH",     label: "Безопасность" },
        { key: "NETWORK",  label: "Сеть" },
        { key: "SERVER",   label: "Сервер" }
    ]

    function statusColor(st) {
        if (st === "SUCCESS") return Theme.accentMint
        if (st === "WARN")    return Theme.accentOrange
        if (st === "ERROR")   return "#FF7B6B"
        return "#9BB8D3"
    }

    function statusBg(st) {
        if (st === "SUCCESS") return Qt.rgba(116/255, 212/255, 192/255, 0.14)
        if (st === "WARN")    return Qt.rgba(245/255, 166/255, 68/255, 0.16)
        if (st === "ERROR")   return Qt.rgba(232/255, 76/255, 61/255, 0.18)
        return Qt.rgba(155/255, 184/255, 211/255, 0.12)
    }

    Overlay.modal: Rectangle {
        color: Qt.rgba(0, 0, 0, 0.62)
    }

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 150; easing.type: Easing.OutCubic }
        NumberAnimation { property: "scale"; from: 0.96; to: 1.0; duration: 150; easing.type: Easing.OutCubic }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 110; easing.type: Easing.InCubic }
    }

    background: Rectangle {
        radius: 18
        color: Qt.rgba(14/255, 19/255, 16/255, 0.97)
        border.width: 1
        border.color: Theme.glassBorderHover
    }

    contentItem: ColumnLayout {
        anchors.fill: parent
        anchors.margins: root.isCompact ? 14 : 20
        spacing: 10

        // Заголовок
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Image {
                Layout.preferredWidth: 18; Layout.preferredHeight: 18
                source: "qrc:/resources/icons/history.svg"
                sourceSize: Qt.size(36, 36)
                fillMode: Image.PreserveAspectFit
            }

            Text {
                text: "Журнал аудита"
                font.family: Theme.fontFamily
                font.pixelSize: root.isCompact ? 15 : 16
                font.weight: Font.Bold
                color: Theme.accentGold
            }

            Rectangle {
                Layout.preferredWidth: countLbl.implicitWidth + 14
                Layout.preferredHeight: 22
                radius: 11
                color: Qt.rgba(1, 1, 1, 0.06)
                border.width: 1; border.color: Theme.glassBorderSubtle

                Text {
                    id: countLbl
                    anchors.centerIn: parent
                    text: appController.auditModel.count + " / " + appController.auditModel.totalCount
                    font.family: Theme.fontFamily; font.pixelSize: 11; color: Theme.textSecondary
                }
            }

            Item { Layout.fillWidth: true }

            IconActionButton {
                implicitWidth: 30; implicitHeight: 30; iconSize: 14
                iconSource: "qrc:/resources/icons/close.svg"
                onClicked: root.close()
            }
        }

        // Прокручиваемая строка фильтров (не вылезает на узких экранах Android!)
        Flickable {
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            contentWidth: catRow.implicitWidth
            contentHeight: 30
            clip: true
            flickableDirection: Flickable.HorizontalFlick

            Row {
                id: catRow
                spacing: 6

                Repeater {
                    model: root.categoryOptions

                    Rectangle {
                        readonly property bool active: root.selectedCategory === modelData.key
                        width: catLbl.implicitWidth + 18
                        height: 28
                        radius: 14
                        color: active ? Qt.rgba(245/255, 166/255, 68/255, 0.22) : Qt.rgba(1, 1, 1, 0.05)
                        border.width: 1
                        border.color: active ? Theme.glassBorderHover : Theme.glassBorderSubtle

                        Text {
                            id: catLbl
                            anchors.centerIn: parent
                            text: modelData.label
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                            font.weight: active ? Font.DemiBold : Font.Medium
                            color: active ? Theme.accentGold : Theme.textLight
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                root.selectedCategory = modelData.key
                                appController.setAuditFilter(root.selectedCategory, auditSearch.text)
                            }
                        }
                    }
                }
            }
        }

        // Поиск
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 32
            radius: 10
            color: Qt.rgba(1, 1, 1, 0.05)
            border.width: 1
            border.color: auditSearch.activeFocus ? Theme.glassBorderHover : Theme.glassBorderSubtle

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10; anchors.rightMargin: 10
                spacing: 6

                Image {
                    Layout.preferredWidth: 13; Layout.preferredHeight: 13
                    source: "qrc:/resources/icons/search.svg"
                    sourceSize: Qt.size(26, 26)
                    fillMode: Image.PreserveAspectFit
                    opacity: 0.6
                }

                TextInput {
                    id: auditSearch
                    Layout.fillWidth: true
                    color: Theme.textBright
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                    clip: true
                    onTextChanged: appController.setAuditFilter(root.selectedCategory, text)

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "Поиск по логу..."
                        font.family: Theme.fontFamily; font.pixelSize: 12; color: Theme.textMuted
                        visible: !auditSearch.text
                    }
                }
            }
        }

        // Таблица / Карточки аудита
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 13
            color: Qt.rgba(10/255, 14/255, 12/255, 0.72)
            border.width: 1
            border.color: Theme.glassBorderSubtle
            clip: true

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                // Шапка таблицы (только на широких экранах)
                Rectangle {
                    visible: !root.isCompact
                    Layout.fillWidth: true
                    Layout.preferredHeight: 32
                    color: Qt.rgba(1, 1, 1, 0.04)

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12; anchors.rightMargin: 12
                        spacing: 10
                        Text { Layout.preferredWidth: 128; text: "Время"; font.family: Theme.fontFamily; font.pixelSize: 11; font.weight: Font.DemiBold; color: Theme.textSecondary }
                        Text { Layout.preferredWidth: 78;  text: "Категория"; font.family: Theme.fontFamily; font.pixelSize: 11; font.weight: Font.DemiBold; color: Theme.textSecondary }
                        Text { Layout.preferredWidth: 68;  text: "Статус"; font.family: Theme.fontFamily; font.pixelSize: 11; font.weight: Font.DemiBold; color: Theme.textSecondary }
                        Text { Layout.preferredWidth: 108; text: "Источник"; font.family: Theme.fontFamily; font.pixelSize: 11; font.weight: Font.DemiBold; color: Theme.textSecondary }
                        Text { Layout.fillWidth: true;     text: "Описание события"; font.family: Theme.fontFamily; font.pixelSize: 11; font.weight: Font.DemiBold; color: Theme.textSecondary }
                        Text { Layout.preferredWidth: 64;  text: "Хеш"; horizontalAlignment: Text.AlignRight; font.family: Theme.fontFamily; font.pixelSize: 11; font.weight: Font.DemiBold; color: Theme.textSecondary }
                    }

                    Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.glassBorderSubtle }
                }

                ListView {
                    id: auditList
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: appController.auditModel
                    ScrollBar.vertical: WinDropScrollBar {}
                    SmoothScrollHelper { enablePressDelay: root.isCompact }

                    delegate: Rectangle {
                        width: auditList.width
                        height: root.isCompact ? (compactCol.implicitHeight + 16) : 36
                        color: index % 2 === 0 ? "transparent" : Qt.rgba(1, 1, 1, 0.025)

                        // Десктопная строка таблицы
                        RowLayout {
                            visible: !root.isCompact
                            anchors.fill: parent
                            anchors.leftMargin: 12; anchors.rightMargin: 12
                            spacing: 10

                            Text { Layout.preferredWidth: 128; text: model.timestamp; font.family: Theme.fontFamily; font.pixelSize: 11; color: Theme.textSecondary }
                            Text { Layout.preferredWidth: 78; text: model.category; font.family: Theme.fontFamily; font.pixelSize: 11; font.weight: Font.DemiBold; color: Theme.accentGold; elide: Text.ElideRight }
                            Item {
                                Layout.preferredWidth: 68; Layout.preferredHeight: 20
                                Rectangle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: stLbl.implicitWidth + 12; height: 18; radius: 9; color: root.statusBg(model.status)
                                    Text { id: stLbl; anchors.centerIn: parent; text: model.status; font.family: Theme.fontFamily; font.pixelSize: 10; font.weight: Font.Bold; color: root.statusColor(model.status) }
                                }
                            }
                            Text { Layout.preferredWidth: 108; text: model.source; font.family: Theme.fontFamily; font.pixelSize: 11; color: Theme.textLight; elide: Text.ElideRight }
                            Text { Layout.fillWidth: true; text: model.details; font.family: Theme.fontFamily; font.pixelSize: 12; color: Theme.textBright; elide: Text.ElideRight }
                            Text { Layout.preferredWidth: 64; horizontalAlignment: Text.AlignRight; text: model.hash; font.family: Theme.fontFamily; font.pixelSize: 10; color: Theme.textMuted }
                        }

                        // Мобильная компактная 2-строчная карточка
                        ColumnLayout {
                            id: compactCol
                            visible: root.isCompact
                            anchors.left: parent.left; anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 10; anchors.rightMargin: 10
                            spacing: 4

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Text { text: model.category; font.family: Theme.fontFamily; font.pixelSize: 11; font.weight: Font.Bold; color: Theme.accentGold }

                                Rectangle {
                                    Layout.preferredWidth: mStLbl.implicitWidth + 10
                                    Layout.preferredHeight: 16
                                    radius: 8
                                    color: root.statusBg(model.status)
                                    Text { id: mStLbl; anchors.centerIn: parent; text: model.status; font.family: Theme.fontFamily; font.pixelSize: 9; font.weight: Font.Bold; color: root.statusColor(model.status) }
                                }

                                Item { Layout.fillWidth: true }

                                Text { text: model.timestamp.slice(11); font.family: Theme.fontFamily; font.pixelSize: 10; color: Theme.textMuted }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: model.details
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                color: Theme.textBright
                                wrapMode: Text.WordWrap
                            }
                        }

                        Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Qt.rgba(1, 1, 1, 0.03) }
                    }

                    Text {
                        visible: auditList.count === 0
                        anchors.centerIn: parent
                        text: "Записей аудита пока нет"
                        font.family: Theme.fontFamily; font.pixelSize: 13; color: Theme.textMuted
                    }
                }
            }
        }

        // Адаптивная панель кнопок внизу
        Flow {
            Layout.fillWidth: true
            spacing: 8

            Rectangle {
                width: verifyRow.implicitWidth + 20
                height: 32
                radius: 16
                color: verifyArea.containsMouse ? Qt.rgba(116/255, 212/255, 192/255, 0.16) : Qt.rgba(116/255, 212/255, 192/255, 0.08)
                border.width: 1; border.color: Qt.rgba(116/255, 212/255, 192/255, 0.35)

                RowLayout {
                    id: verifyRow; anchors.centerIn: parent; spacing: 5
                    Image { Layout.preferredWidth: 13; Layout.preferredHeight: 13; source: "qrc:/resources/icons/shield_check.svg"; sourceSize: Qt.size(26, 26); fillMode: Image.PreserveAspectFit }
                    Text { text: root.isCompact ? "SHA-256" : "Проверить целостность (SHA-256)"; font.family: Theme.fontFamily; font.pixelSize: 11; font.weight: Font.DemiBold; color: Theme.accentMint }
                }
                MouseArea { id: verifyArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: appController.verifyAuditIntegrity() }
            }

            Rectangle {
                visible: !root.isCompact
                width: openLbl.implicitWidth + 20
                height: 32
                radius: 16
                color: openArea.containsMouse ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(1, 1, 1, 0.04)
                border.width: 1; border.color: Theme.glassBorder
                Text { id: openLbl; anchors.centerIn: parent; text: "Открыть файл лога"; font.family: Theme.fontFamily; font.pixelSize: 11; color: Theme.textPrimary }
                MouseArea { id: openArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: appController.openAuditLogFile() }
            }

            Rectangle {
                width: clearLbl.implicitWidth + 20
                height: 32
                radius: 16
                color: clearArea.containsMouse ? Qt.rgba(232/255, 76/255, 61/255, 0.16) : "transparent"
                border.width: 1; border.color: Qt.rgba(232/255, 76/255, 61/255, 0.40)
                Text { id: clearLbl; anchors.centerIn: parent; text: "Очистить"; font.family: Theme.fontFamily; font.pixelSize: 11; color: "#FF9A8B" }
                MouseArea { id: clearArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: appController.clearAuditLog() }
            }
        }
    }
}
