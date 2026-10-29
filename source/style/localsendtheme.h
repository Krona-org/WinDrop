#pragma once
#include <QString>

class LocalSendTheme {
public:
    static QString getQSS() {
        return R"(
            /* Осенняя премиальная палитра WinDrop (Frosted Glass & Inter font) */
            * {
                font-family: "Inter", "Segoe UI Variable Text", "Segoe UI", sans-serif;
                font-size: 13.5px;
                color: #EDE8E3;
            }

            /* Полупрозрачные подложки под обои autumn_bg.jpg */
            QMainWindow {
                background: transparent;
            }

            QWidget#centralWidget {
                background: transparent;
            }

            /* Левый сайдбар навигации: полупрозрачное темное стекло с тонкой серой каймой */
            #sidebarRail {
                background-color: rgba(12, 16, 14, 0.84);
                border-right: 1px solid rgba(255, 255, 255, 0.08);
            }

            #appBrandTitle {
                font-size: 26px;
                font-weight: 800;
                color: #FFFFFF;
                letter-spacing: -0.5px;
            }

            /* Вкладки навигации */
            QPushButton.navTabBtn {
                background-color: transparent;
                border: 1px solid transparent;
                border-radius: 20px;
                padding: 11px 18px;
                text-align: left;
                font-size: 14px;
                font-weight: 500;
                color: #D6CCC2;
            }

            QPushButton.navTabBtn:hover {
                background-color: rgba(255, 255, 255, 0.06);
                border: 1px solid rgba(255, 255, 255, 0.12);
                color: #FFFFFF;
            }

            /* Активная вкладка: мягкое стекло с золотисто-янтарным свечением */
            QPushButton.navTabBtn:checked {
                background-color: rgba(220, 110, 45, 0.22);
                color: #F8B368;
                font-weight: 600;
                border: 1px solid rgba(245, 166, 68, 0.45);
            }

            /* Заголовки категорий */
            QLabel.settingsCategoryHeader {
                font-size: 15px;
                font-weight: 700;
                color: #F8B368;
                margin-top: 16px;
                margin-bottom: 8px;
            }

            QLabel.sectionHeader {
                font-size: 15px;
                font-weight: 600;
                color: #F8B368;
            }

            QLabel.settingItemLabel {
                font-size: 14px;
                color: #E6DFD8;
            }

            /* Карточки устройств и выборки: Frosted Glass с серой полупрозрачной обводкой */
            QFrame.selectionCard, QFrame.deviceBannerCard {
                background-color: rgba(18, 24, 21, 0.72);
                border-radius: 16px;
                border: 1px solid rgba(255, 255, 255, 0.12);
            }

            QFrame.deviceBannerCard:hover {
                background-color: rgba(26, 34, 30, 0.85);
                border: 1px solid rgba(245, 166, 68, 0.45);
            }

            QPushButton.settingButton {
                background-color: transparent;
                border: none;
                padding: 4px 6px;
                font-size: 14px;
                font-weight: 500;
                color: #EDE8E3;
            }

            QPushButton.settingButton:hover {
                color: #F8B368;
            }

            /* Плитки выбора данных: Frosted Glass с тонкой серой рамкой */
            QPushButton.tileActionBtn {
                background-color: rgba(24, 32, 28, 0.75);
                border: 1px solid rgba(255, 255, 255, 0.12);
                border-radius: 14px;
                padding: 10px 14px;
                font-size: 13px;
                font-weight: 500;
                color: #EDE8E3;
                min-width: 95px;
                min-height: 80px;
            }

            QPushButton.tileActionBtn:hover {
                background-color: rgba(34, 44, 38, 0.88);
                border: 1px solid rgba(245, 166, 68, 0.45);
            }

            /* Круглые кнопки действий */
            QPushButton.iconActionBtn {
                background-color: rgba(255, 255, 255, 0.04);
                border: 1px solid rgba(255, 255, 255, 0.10);
                border-radius: 18px;
                font-size: 16px;
                color: #D6CCC2;
                min-width: 36px;
                min-height: 36px;
                max-width: 36px;
                max-height: 36px;
            }

            QPushButton.iconActionBtn:hover {
                background-color: rgba(255, 255, 255, 0.10);
                color: #FFFFFF;
                border: 1px solid rgba(245, 166, 68, 0.5);
            }

            /* Осенняя акцентная кнопка (Gold Amber Pill) */
            QPushButton.mintPillBtn, QPushButton#btnAddFile {
                background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #F5A644, stop:1 #E06C2B);
                color: #241407;
                border: 1px solid rgba(255, 255, 255, 0.2);
                border-radius: 18px;
                padding: 8px 22px;
                font-size: 13.5px;
                font-weight: 700;
            }

            QPushButton.mintPillBtn:hover, QPushButton#btnAddFile:hover {
                background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #FFB75E, stop:1 #ED7B38);
                border-color: rgba(255, 255, 255, 0.35);
            }

            QPushButton.mintPillBtn:pressed, QPushButton#btnAddFile:pressed {
                background-color: #CC581A;
            }

            QPushButton.textActionBtn, QPushButton#btnEditSelection {
                background: transparent;
                border: 1px solid rgba(255, 255, 255, 0.12);
                color: #F8B368;
                font-size: 13.5px;
                font-weight: 600;
                padding: 7px 18px;
                border-radius: 18px;
            }

            QPushButton.textActionBtn:hover, QPushButton#btnEditSelection:hover {
                background-color: rgba(255, 255, 255, 0.08);
                color: #FFC98A;
                border-color: rgba(245, 166, 68, 0.4);
            }

            /* Сегментированный переключатель "Быстрое сохранение" */
            #segmentedContainer {
                background-color: rgba(14, 18, 16, 0.7);
                border: 1px solid rgba(255, 255, 255, 0.12);
                border-radius: 20px;
                padding: 3px;
            }

            #settingsPageTitle {
                font-size: 20px;
                font-weight: 600;
                color: #FFFFFF;
                margin-bottom: 10px;
            }

            /* Ссылка устранения неисправностей */
            QLabel#troubleshootLink {
                color: #F8B368;
                font-size: 13px;
                font-weight: 600;
            }

            QLabel#troubleshootHint {
                color: #A89F95;
                font-size: 12.5px;
            }

            /* Скроллбары */
            QScrollBar:vertical {
                border: none;
                background: transparent;
                width: 6px;
                margin: 0px;
            }

            QScrollBar::handle:vertical {
                background: rgba(255, 255, 255, 0.16);
                min-height: 25px;
                border-radius: 3px;
            }

            QScrollBar::handle:vertical:hover {
                background: #F8B368;
            }

            QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
                height: 0px;
            }
        )";
    }
};
