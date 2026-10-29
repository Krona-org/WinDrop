#pragma once
#include <QString>

class ThemeStyle {
public:
    static QString getApplicationStyle() {
        return R"(
            /* Основные стили приложения WinDrop */
            QWidget {
                font-family: "Segoe UI", -apple-system, BlinkMacSystemFont, Roboto, "Helvetica Neue", Arial, sans-serif;
                font-size: 13px;
                color: #E2E8F0;
                background-color: transparent;
                outline: none;
            }

            QMainWindow {
                background-color: #0B0E14;
            }

            /* Боковая панель навигации (Rail) */
            #navRail {
                background-color: #080A0F;
                border-right: 1px solid #1E2330;
            }

            #navRail QPushButton {
                background-color: transparent;
                border: none;
                border-radius: 12px;
                padding: 10px;
                color: #64748B;
                font-size: 14px;
                font-weight: 600;
            }

            #navRail QPushButton:hover {
                background-color: #171B26;
                color: #CBD5E1;
            }

            #navRail QPushButton:checked {
                background-color: #1E2538;
                color: #38BDF8;
                border-left: 3px solid #38BDF8;
            }

            /* Панель списка чатов / комнат */
            #sidebarWidget {
                background-color: #0F131D;
                border-right: 1px solid #1E2330;
            }

            #searchLineEdit {
                background-color: #171C28;
                border: 1px solid #252D3F;
                border-radius: 10px;
                padding: 8px 12px;
                color: #F1F5F9;
                font-size: 13px;
            }
            #searchLineEdit:focus {
                border: 1px solid #38BDF8;
                background-color: #1A2130;
            }

            /* Вкладки фильтров чатов (Все, Личные, Группы, Файлы) */
            #filterContainer QPushButton {
                background-color: #171C28;
                border: 1px solid #232B3E;
                border-radius: 14px;
                padding: 5px 12px;
                color: #94A3B8;
                font-size: 12px;
                font-weight: 500;
            }
            #filterContainer QPushButton:hover {
                background-color: #202738;
                color: #E2E8F0;
            }
            #filterContainer QPushButton:checked {
                background-color: #0284C7;
                color: #FFFFFF;
                border: 1px solid #38BDF8;
            }

            /* Список элементов */
            QListWidget {
                background-color: transparent;
                border: none;
                padding: 4px;
            }
            QListWidget::item {
                border-radius: 10px;
                padding: 8px;
                margin-bottom: 3px;
                background-color: transparent;
            }
            QListWidget::item:hover {
                background-color: #161C2A;
            }
            QListWidget::item:selected {
                background-color: #1B2335;
                border-left: 3px solid #38BDF8;
            }

            /* Центральная область чата */
            #chatAreaWidget {
                background-color: #0B0E14;
            }

            #chatHeaderWidget {
                background-color: #0F131D;
                border-bottom: 1px solid #1E2330;
                padding: 10px 20px;
            }

            /* Область сообщений */
            #messagesScrollArea {
                background-color: #0B0E14;
                border: none;
            }
            #messagesContainer {
                background-color: #0B0E14;
            }

            /* Нижняя панель ввода сообщения */
            #inputAreaWidget {
                background-color: #0F131D;
                border-top: 1px solid #1E2330;
                padding: 12px 16px;
            }

            #messageInput {
                background-color: #171C28;
                border: 1px solid #252D3F;
                border-radius: 12px;
                padding: 10px 14px;
                color: #F8FAFC;
                font-size: 14px;
            }
            #messageInput:focus {
                border: 1px solid #0284C7;
                background-color: #1A2232;
            }

            /* Кнопки действий (Отправить, прикрепить файл, аудио) */
            QPushButton#btnSend {
                background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #0284C7, stop:1 #2563EB);
                color: white;
                border: none;
                border-radius: 12px;
                padding: 10px 20px;
                font-size: 13px;
                font-weight: 600;
            }
            QPushButton#btnSend:hover {
                background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #0EA5E9, stop:1 #3B82F6);
            }
            QPushButton#btnSend:pressed {
                background-color: #0369A1;
            }

            QPushButton.toolBtn {
                background-color: #171C28;
                border: 1px solid #252D3F;
                border-radius: 10px;
                color: #94A3B8;
                padding: 8px 12px;
                font-weight: 500;
            }
            QPushButton.toolBtn:hover {
                background-color: #232C3E;
                color: #F1F5F9;
                border-color: #38BDF8;
            }

            /* Правая боковая панель с деталями/участниками/аудитом */
            #detailsWidget {
                background-color: #0F131D;
                border-left: 1px solid #1E2330;
            }

            /* Скроллбары */
            QScrollBar:vertical {
                border: none;
                background: transparent;
                width: 6px;
                margin: 0px;
            }
            QScrollBar::handle:vertical {
                background: #252E42;
                min-height: 25px;
                border-radius: 3px;
            }
            QScrollBar::handle:vertical:hover {
                background: #38BDF8;
            }
            QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
                height: 0px;
            }
            QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
                background: none;
            }

            /* Поля авторизации / настроек сервера */
            QLineEdit.authInput {
                background-color: #171C28;
                border: 1px solid #252D3F;
                border-radius: 8px;
                padding: 8px 12px;
                color: #FFFFFF;
            }
            QLineEdit.authInput:focus {
                border: 1px solid #38BDF8;
            }
        )";
    }
};

