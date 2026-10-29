#pragma once
#include <QString>

namespace ThemeColors {
    inline constexpr const char* AccentGold        = "#F8B368";
    inline constexpr const char* AccentOrange      = "#F5A644";
    inline constexpr const char* AccentCopper      = "#E06C2B";
    inline constexpr const char* AccentCopperDark  = "#BE551E";
    inline constexpr const char* TextPrimary       = "#EDE8E3";
    inline constexpr const char* TextSecondary     = "#A89F95";
    inline constexpr const char* TextMuted         = "#7B8A85";
    inline constexpr const char* GlassBg           = "rgba(18, 24, 21, 0.82)";
    inline constexpr const char* GlassBgHover      = "rgba(28, 38, 32, 0.94)";
    inline constexpr const char* GlassBorder       = "rgba(255, 255, 255, 0.12)";
    inline constexpr const char* GlassBorderHover  = "rgba(245, 166, 68, 0.50)";
}

class LocalSendTheme {
public:
    static QString getQSS() {
        return R"(
            /* Премиальная палитра WinDrop (Темное матовое стекло & Inter font) */
            * {
                font-family: "Inter", "Segoe UI Variable Text", "Segoe UI", sans-serif;
                font-size: 13.5px;
                color: #EDE8E3;
            }

            QMainWindow {
                background: transparent;
            }

            /* Внешняя аккуратная рамка по периметру окна */
            QWidget#centralWidget {
                background: transparent;
                border: 1.5px solid rgba(255, 255, 255, 0.14);
                border-radius: 14px;
            }

            /* Верхняя полоса (TitleBar Header) */
            #topWindowBar {
                background-color: rgba(12, 16, 14, 0.90);
                border-bottom: 1px solid rgba(255, 255, 255, 0.08);
                border-top-left-radius: 13px;
                border-top-right-radius: 13px;
            }

            #topBarTitle {
                font-size: 14.5px;
                font-weight: 700;
                letter-spacing: 0.2px;
            }

            /* Нижняя полоса (StatusBar Footer) */
            #bottomStatusBar {
                background-color: rgba(12, 16, 14, 0.90);
                border-top: 1px solid rgba(255, 255, 255, 0.08);
                border-bottom-left-radius: 13px;
                border-bottom-right-radius: 13px;
            }

            #bottomStatusText {
                font-size: 12px;
                color: #A89F95;
            }

            #bottomStatusLink {
                font-size: 12px;
                color: #F8B368;
                font-weight: 500;
            }

            #bottomStatusLink:hover {
                color: #FFC98A;
                text-decoration: underline;
            }

            /* Кнопки управления окном */
            #windowControlsCluster {
                background: transparent;
                border: none;
            }

            QPushButton.titleBarBtn {
                background-color: rgba(255, 255, 255, 0.05);
                border: 1px solid rgba(255, 255, 255, 0.08);
                border-radius: 6px;
                min-width: 30px;
                min-height: 24px;
                max-width: 30px;
                max-height: 24px;
            }

            QPushButton.titleBarBtn:hover {
                background-color: rgba(255, 255, 255, 0.16);
                border-color: rgba(255, 255, 255, 0.22);
            }

            QPushButton#titleBarBtnClose:hover {
                background-color: #E81123;
                border-color: #E81123;
            }

            /* Левый сайдбар навигации: между верхней и нижней полосой */
            #sidebarRail {
                background-color: rgba(12, 16, 14, 0.78);
                border-right: 1px solid rgba(255, 255, 255, 0.08);
            }

            /* Вкладки навигации */
            QPushButton.navTabBtn {
                background-color: transparent;
                border: 1px solid transparent;
                border-radius: 16px;
                padding: 10px 16px;
                text-align: left;
                font-size: 13.5px;
                font-weight: 500;
                color: #D6CCC2;
            }

            QPushButton.navTabBtn:hover {
                background-color: rgba(255, 255, 255, 0.07);
                border: 1px solid rgba(255, 255, 255, 0.12);
                color: #FFFFFF;
            }

            /* Активная вкладка: мягкое стекло с золотисто-янтарным свечением */
            QPushButton.navTabBtn:checked {
                background-color: rgba(220, 110, 45, 0.28);
                color: #F8B368;
                font-weight: 600;
                border: 1px solid rgba(245, 166, 68, 0.50);
            }

            /* Заголовки категорий */
            QLabel.settingsCategoryHeader {
                font-size: 15px;
                font-weight: 700;
                color: #F8B368;
                margin-top: 14px;
                margin-bottom: 6px;
            }

            QLabel.sectionHeader {
                font-size: 15px;
                font-weight: 600;
                color: #F8B368;
            }

            QLabel.settingItemLabel {
                font-size: 13.5px;
                color: #E6DFD8;
            }

            /* Карточки устройств и выборки: глубокое темное матовое стекло с защитой от размытия */
            QFrame.selectionCard, QFrame.deviceBannerCard {
                background-color: rgba(18, 24, 21, 0.82);
                border-radius: 16px;
                border: 1px solid rgba(255, 255, 255, 0.12);
            }

            QFrame.deviceBannerCard:hover {
                background-color: rgba(28, 38, 32, 0.94);
                border: 1px solid rgba(245, 166, 68, 0.55);
            }

            QPushButton.settingButton {
                background-color: transparent;
                border: none;
                padding: 4px 6px;
                font-size: 13.5px;
                font-weight: 500;
                color: #EDE8E3;
            }

            QPushButton.settingButton:hover {
                color: #F8B368;
            }

            /* Плитки выбора данных */
            QPushButton.tileActionBtn {
                background-color: rgba(22, 30, 26, 0.82);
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
                background-color: rgba(34, 46, 39, 0.94);
                border: 1px solid rgba(245, 166, 68, 0.50);
            }

            /* Круглые кнопки действий */
            QPushButton.iconActionBtn {
                background-color: rgba(255, 255, 255, 0.06);
                border: 1px solid rgba(255, 255, 255, 0.12);
                border-radius: 18px;
                font-size: 16px;
                color: #D6CCC2;
                min-width: 36px;
                min-height: 36px;
                max-width: 36px;
                max-height: 36px;
            }

            QPushButton.iconActionBtn:hover {
                background-color: rgba(255, 255, 255, 0.14);
                color: #FFFFFF;
                border: 1px solid rgba(245, 166, 68, 0.5);
            }

            /* Осенняя акцентная кнопка-пилюля (Gold Amber Pill) */
            QPushButton.amberPillBtn, 
            QPushButton.mintPillBtn, 
            QPushButton#btnAddFile, 
            QPushButton#btnAddSelection,
            QPushButton[class="amberPillBtn"] {
                background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #F5A644, stop:1 #E06C2B);
                color: #241407;
                border: 1px solid rgba(255, 255, 255, 0.25);
                border-radius: 18px;
                padding: 8px 22px;
                font-size: 13.5px;
                font-weight: 700;
            }

            QPushButton.amberPillBtn:hover, 
            QPushButton.mintPillBtn:hover, 
            QPushButton#btnAddFile:hover, 
            QPushButton#btnAddSelection:hover,
            QPushButton[class="amberPillBtn"]:hover {
                background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #FFB75E, stop:1 #ED7B38);
                border-color: rgba(255, 255, 255, 0.45);
            }

            QPushButton.amberPillBtn:pressed, 
            QPushButton.mintPillBtn:pressed, 
            QPushButton#btnAddFile:pressed, 
            QPushButton#btnAddSelection:pressed,
            QPushButton[class="amberPillBtn"]:pressed {
                background-color: #CC581A;
            }

            /* Вторичная кнопка-пилюля (Outlined Amber Pill) */
            QPushButton.textActionBtn, 
            QPushButton#btnEditSelection,
            QPushButton[class="textActionBtn"] {
                background: transparent;
                border: 1px solid rgba(245, 166, 68, 0.45);
                color: #F8B368;
                font-size: 13.5px;
                font-weight: 600;
                padding: 7px 20px;
                border-radius: 18px;
            }

            QPushButton.textActionBtn:hover, 
            QPushButton#btnEditSelection:hover,
            QPushButton[class="textActionBtn"]:hover {
                background-color: rgba(245, 166, 68, 0.12);
                color: #FFC98A;
                border-color: rgba(245, 166, 68, 0.70);
            }

            /* Сегментированный переключатель "Быстрое сохранение" */
            #segmentedContainer {
                background-color: rgba(14, 18, 16, 0.85);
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

            /* Плашка активной передачи */
            QFrame#transferCard {
                background-color: rgba(20, 28, 24, 0.90);
                border-radius: 16px;
                border: 1px solid rgba(245, 166, 68, 0.50);
            }

            QProgressBar#transferProgressBar {
                background-color: rgba(255, 255, 255, 0.08);
                border: none;
                border-radius: 6px;
                height: 10px;
                text-align: center;
            }

            QProgressBar#transferProgressBar::chunk {
                background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #F5A644, stop:1 #E06C2B);
                border-radius: 6px;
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
