#pragma once

#include <QMainWindow>
#include <QStackedWidget>
#include <QPushButton>
#include <QLabel>
#include <QLineEdit>
#include <QFrame>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPixmap>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QResizeEvent>
#include <vector>

#include "localsendmodels.h"

class AnimatedStackedWidget;
class WindropAutumnLogo;
class DropOverlayWidget;
class TransferCardWidget;
class TitleBarWidget;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void switchNavTab(int index);
    void onSelectFile();
    void onSelectFolder();
    void onSelectText();
    void onSelectPaste();
    void onClearSelection();
    void onDeviceClicked(const QString &deviceId);
    void onRefreshDevices();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;

private:
    QPixmap m_bgPixmap;
    QPixmap m_cachedBg;

    TitleBarWidget *m_titleBar = nullptr;
    DropOverlayWidget *m_dropOverlay = nullptr;
    AnimatedStackedWidget *m_pagesStack = nullptr;
    WindropAutumnLogo *m_logoWidget = nullptr;
    TransferCardWidget *m_transferCard = nullptr;

    // Кнопки левого сайдбара
    QPushButton *m_tabReceiveBtn = nullptr;
    QPushButton *m_tabSendBtn = nullptr;
    QPushButton *m_tabSettingsBtn = nullptr;

    // Вкладка "Отправить"
    QWidget *m_pickerSection = nullptr;        // Блок с 4 плитками: [Файл] [Папка] [Текст] [Вставить]
    QFrame *m_selectionCard = nullptr;         // Карточка "Выборка" (Файлов: N, Размер: X)
    QLabel *m_selectionCountLabel = nullptr;
    QLabel *m_selectionSizeLabel = nullptr;
    QLabel *m_thumbnailPreview = nullptr;
    QVBoxLayout *m_devicesListLayout = nullptr;

    // Вкладка "Получить"
    QLabel *m_aliasLabel = nullptr;
    QLabel *m_hashLabel = nullptr;

    // Данные
    std::vector<PayloadItem> m_selectedPayload;
    std::vector<DeviceItem> m_devices;

    void setupUI();
    void setupTopBar(QVBoxLayout *mainVBox);
    void setupBottomBar(QVBoxLayout *mainVBox);
    void setupSidebar(QHBoxLayout *root);
    QWidget* createReceiveView();
    QWidget* createSendView();
    QWidget* createSettingsView();

    void updateSelectionVisibility(bool animated = true);
    void populateDeviceCards();
};
