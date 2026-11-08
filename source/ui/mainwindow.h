#pragma once

#include "client.h"
#include "discovery.h"
#include "server.h"

#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <vector>

#include "localsendmodels.h"

class AnimatedStackedWidget;
class WindropAutumnLogo;
class DropOverlayWidget;
class TransferCardWidget;
class TitleBarWidget;

class MainWindow : public QMainWindow {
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
  void onManualIpInput();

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
  bool nativeEvent(const QByteArray &eventType, void *message,
                   qintptr *result) override;

private:
  WinDrop::Net::Server *m_server = nullptr;
  WinDrop::Net::Client *m_client = nullptr;
  WinDrop::Net::DiscoveryService *m_discovery = nullptr;

  QString m_selectedFilePath;
  QString m_downloadFolder;
  QString m_deviceAlias = "WinDrop Master";
  bool m_quickSave = false;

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
  QWidget *m_pickerSection = nullptr;
  QFrame *m_selectionCard = nullptr;
  QLabel *m_selectionCountLabel = nullptr;
  QLabel *m_selectionSizeLabel = nullptr;
  QLabel *m_thumbnailPreview = nullptr;
  QVBoxLayout *m_devicesListLayout = nullptr;

  // Вкладка "Получить"
  QLabel *m_aliasLabel = nullptr;
  QLabel *m_hashLabel = nullptr;

  // Кнопка папки загрузок в настройках
  QPushButton *m_btnSavePath = nullptr;

  // Данные
  std::vector<PayloadItem> m_selectedPayload;
  std::vector<DeviceItem> m_devices;

  void setupUI();
  void setupTopBar(QVBoxLayout *mainVBox);
  void setupBottomBar(QVBoxLayout *mainVBox);
  void setupSidebar(QHBoxLayout *root);
  QWidget *createReceiveView();
  QWidget *createSendView();
  QWidget *createSettingsView();

  void updateSelectionVisibility(bool animated = true);
  void populateDeviceCards();
};
