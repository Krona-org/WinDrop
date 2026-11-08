#include "mainwindow.h"
#include "animatedsegmentedcontrol.h"
#include "animatedstackedwidget.h"
#include "animatedtilebutton.h"
#include "devicecardwidget.h"
#include "dropoverlaywidget.h"
#include "localsendtheme.h"
#include "messageinputdialog.h"
#include "titlebarwidget.h"
#include "toggleswitch.h"
#include "transfercardwidget.h"
#include "windropautumnlogo.h"

#include <QClipboard>
#include <QEasingCurve>
#include <QFileDialog>
#include <QInputDialog>
#include <QStandardPaths>
#include <QFileInfo>
#include <QGraphicsOpacityEffect>
#include <QGuiApplication>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPropertyAnimation>
#include <QScrollArea>

#ifdef Q_OS_WIN
#include <windows.h>
#include <windowsx.h>
#endif

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
  setWindowTitle("WinDrop");
  setWindowIcon(QIcon(":/resources/icons/windrop_logo.svg"));
  resize(1040, 700);
  setMinimumSize(860, 560);

  setWindowFlags(Qt::FramelessWindowHint | Qt::WindowSystemMenuHint |
                 Qt::WindowMinMaxButtonsHint);
  setAttribute(Qt::WA_TranslucentBackground);
  setAcceptDrops(true);

  m_bgPixmap.load(":/resources/images/autumn_bg.jpg");
  setStyleSheet(LocalSendTheme::getQSS());

  // Список устройств чист (наполняется реальным поиском по сети)
  m_devices.clear();

  // 1. Запуск сервера с автоматическим портом
  m_server = new WinDrop::Net::Server(this);
  m_server->start(8000);
  m_downloadFolder = m_server->getDownloadFolder();

  // 2. Подтверждение приема файлов на стороне получателя
  m_server->setConfirmCallback([this](const QString &fileName, uint64_t size, const QString &sender) -> bool {
      bool accepted = false;
      QMetaObject::invokeMethod(this, [this, fileName, size, sender, &accepted]() {
          double mb = size / (1024.0 * 1024.0);
          QString sizeStr = (mb >= 1.0) ? QString::number(mb, 'f', 2) + " МБ" : QString::number(size / 1024.0, 'f', 1) + " КБ";
          auto btn = QMessageBox::question(
              this,
              "Входящий файл",
              QString("Пользователь «%1» хочет отправить вам файл:\n\n%2 (%3)\n\nПринять файл?")
                  .arg(sender, fileName, sizeStr),
              QMessageBox::Yes | QMessageBox::No,
              QMessageBox::Yes
          );
          accepted = (btn == QMessageBox::Yes);
      }, Qt::BlockingQueuedConnection);
      return accepted;
  });

  // 3. Отслеживание прогресса получения файла на стороне сервера
  connect(m_server, &WinDrop::Net::Server::fileTransferStarted, this, [this](const QString &fileName, uint64_t totalBytes, const QString &sender) {
      switchNavTab(1); // Переключаемся или показываем плашку прогресса
      if (m_transferCard) {
          m_transferCard->startTransferReal(sender, fileName, QString::number(totalBytes / 1024.0, 'f', 1) + " KB");
      }
  });

  connect(m_server, &WinDrop::Net::Server::fileTransferProgress, this, [this](const QString &fileName, uint64_t receivedBytes, uint64_t totalBytes) {
      if (m_transferCard) {
          m_transferCard->updateRealProgress(receivedBytes, totalBytes);
      }
  });

  connect(m_server, &WinDrop::Net::Server::fileTransferCompleted, this, [this](const QString &fileName, const QString &savedPath, uint64_t totalBytes) {
      if (m_transferCard) {
          m_transferCard->finishRealTransfer();
      }
  });

  // 4. Клиент и служба автоматического обнаружения устройств по UDP
  m_client = new WinDrop::Net::Client(this);

  m_discovery = new WinDrop::Net::DiscoveryService(this);
  QString localIp = WinDrop::Net::Server::getLocalIpAddress();
  m_discovery->start(m_deviceAlias, localIp, m_server->getPort());

  connect(m_discovery, &WinDrop::Net::DiscoveryService::devicesUpdated, this, [this](const std::vector<DeviceItem> &devs) {
      m_devices = devs;
      populateDeviceCards();
  });

  setupUI();

  // Показываем вкладку "Получить" (Receive) по умолчанию
  switchNavTab(0);
}

MainWindow::~MainWindow() {}

void MainWindow::resizeEvent(QResizeEvent *event) {
  QMainWindow::resizeEvent(event);

  // Подготавливаем фон со скруглёнными углами, матовым затемнением и темной
  // рамкой
  if (!m_bgPixmap.isNull() && width() > 0 && height() > 0) {
    QPixmap scaled = m_bgPixmap.scaled(size(), Qt::KeepAspectRatioByExpanding,
                                       Qt::SmoothTransformation);

    m_cachedBg = QPixmap(size());
    m_cachedBg.fill(Qt::transparent);

    QPainter p(&m_cachedBg);
    p.setRenderHint(QPainter::Antialiasing);

    QPainterPath path;
    path.addRoundedRect(rect(), 14, 14);
    p.setClipPath(path);

    p.drawPixmap(0, 0, scaled);

    // Затемняющий оверлей для глубокого матового стекла (комфортный контраст
    // текста и карточек)
    p.fillRect(rect(), QColor(10, 14, 12, 165));

    // Аккуратная темная рамка по периметру окна
    p.setPen(QPen(QColor(255, 255, 255, 36), 1.5));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(rect().adjusted(0.75, 0.75, -0.75, -0.75), 14, 14);
  }

  if (m_dropOverlay && centralWidget()) {
    m_dropOverlay->setGeometry(centralWidget()->rect());
  }
}

void MainWindow::paintEvent(QPaintEvent *event) {
  QMainWindow::paintEvent(event);

  QPainter p(this);
  if (!m_cachedBg.isNull()) {
    // Мгновенная отрисовка готового растра без тяжелого setClipPath на каждый
    // кадр
    p.drawPixmap(0, 0, m_cachedBg);
  }
}

void MainWindow::mousePressEvent(QMouseEvent *event) {
  QMainWindow::mousePressEvent(event);
  if (event->button() == Qt::LeftButton && event->position().y() <= 46) {
#ifdef Q_OS_WIN
    ReleaseCapture();
    SendMessage(reinterpret_cast<HWND>(winId()), WM_NCLBUTTONDOWN, HTCAPTION,
                0);
    event->accept();
#endif
  }
}

void MainWindow::mouseDoubleClickEvent(QMouseEvent *event) {
  QMainWindow::mouseDoubleClickEvent(event);
  if (event->button() == Qt::LeftButton && event->position().y() <= 46) {
    if (isMaximized()) {
      showNormal();
      if (m_titleBar)
        m_titleBar->updateMaximizeButton(false);
    } else {
      showMaximized();
      if (m_titleBar)
        m_titleBar->updateMaximizeButton(true);
    }
    event->accept();
  }
}

void MainWindow::changeEvent(QEvent *event) {
  QMainWindow::changeEvent(event);
  if (event->type() == QEvent::WindowStateChange) {
    if (isMinimized()) {
      if (m_logoWidget)
        m_logoWidget->pauseAnimation();
    } else {
      if (m_pagesStack && m_pagesStack->currentIndex() == 0 && m_logoWidget) {
        m_logoWidget->resumeAnimation();
      }
    }

    if (m_titleBar) {
      m_titleBar->updateMaximizeButton(isMaximized());
    }
  }
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event) {
  if (event->mimeData()->hasUrls() || event->mimeData()->hasText()) {
    event->acceptProposedAction();
    if (m_dropOverlay && centralWidget()) {
      m_dropOverlay->setGeometry(centralWidget()->rect());
      m_dropOverlay->show();
      m_dropOverlay->raise();
    }
  }
}

void MainWindow::dragMoveEvent(QDragMoveEvent *event) {
  if (event->mimeData()->hasUrls() || event->mimeData()->hasText()) {
    event->acceptProposedAction();
  }
}

void MainWindow::dragLeaveEvent(QDragLeaveEvent *event) {
  if (m_dropOverlay) {
    m_dropOverlay->hide();
  }
  event->accept();
}

void MainWindow::dropEvent(QDropEvent *event) {
  if (m_dropOverlay) {
    m_dropOverlay->hide();
  }

  const QMimeData *mime = event->mimeData();
  if (mime->hasUrls()) {
    m_selectedPayload.clear();
    const QList<QUrl> urls = mime->urls();
    for (const QUrl &url : urls) {
      QString localPath = url.toLocalFile();
      if (!localPath.isEmpty()) {
        QFileInfo fi(localPath);
        PayloadType type = fi.isDir() ? PayloadType::Folder : PayloadType::File;
        QString sizeStr =
            fi.isDir() ? "Папка"
                       : QString::number(fi.size() / 1024.0, 'f', 1) + " KB";
        m_selectedPayload.push_back(
            {QString("drop_%1").arg(m_selectedPayload.size()), fi.fileName(),
             sizeStr, type, ""});
      }
    }

    if (!m_selectedPayload.empty()) {
      switchNavTab(1); // Переключаемся на экран отправки
      updateSelectionVisibility();
    }
    event->acceptProposedAction();
  } else if (mime->hasText()) {
    QString text = mime->text().trimmed();
    if (!text.isEmpty()) {
      m_selectedPayload.clear();
      m_selectedPayload.push_back(
          {"id_drop_text", "Текстовое сообщение",
           QString::number(text.toUtf8().size()) + " байт", PayloadType::Text,
           text});
      switchNavTab(1);
      updateSelectionVisibility();
    }
    event->acceptProposedAction();
  }
}

bool MainWindow::nativeEvent(const QByteArray &eventType, void *message,
                             qintptr *result) {
#ifdef Q_OS_WIN
  if (eventType == "windows_generic_MSG") {
    MSG *msg = static_cast<MSG *>(message);
    if (msg->message == WM_NCHITTEST) {
      POINT pt = {GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam)};
      RECT rc;
      GetWindowRect(msg->hwnd, &rc);

      const int border = 8;
      bool left = pt.x >= rc.left && pt.x < rc.left + border;
      bool right = pt.x < rc.right && pt.x >= rc.right - border;
      bool top = pt.y >= rc.top && pt.y < rc.top + border;
      bool bottom = pt.y < rc.bottom && pt.y >= rc.bottom - border;

      if (top && left) {
        *result = HTTOPLEFT;
        return true;
      }
      if (top && right) {
        *result = HTTOPRIGHT;
        return true;
      }
      if (bottom && left) {
        *result = HTBOTTOMLEFT;
        return true;
      }
      if (bottom && right) {
        *result = HTBOTTOMRIGHT;
        return true;
      }
      if (left) {
        *result = HTLEFT;
        return true;
      }
      if (right) {
        *result = HTRIGHT;
        return true;
      }
      if (top) {
        *result = HTTOP;
        return true;
      }
      if (bottom) {
        *result = HTBOTTOM;
        return true;
      }
    }
  }
#endif
  return QMainWindow::nativeEvent(eventType, message, result);
}

void MainWindow::setupUI() {
  auto *central = new QWidget(this);
  central->setObjectName("centralWidget");
  setCentralWidget(central);

  auto *mainVBox = new QVBoxLayout(central);
  mainVBox->setContentsMargins(0, 0, 0, 0);
  mainVBox->setSpacing(0);

  // 1. Верхняя полоса (Title / Header bar)
  setupTopBar(mainVBox);

  // 2. Центральная область (Сайдбар слева + Контент справа)
  auto *contentRow = new QHBoxLayout();
  contentRow->setContentsMargins(0, 0, 0, 0);
  contentRow->setSpacing(0);

  setupSidebar(contentRow);

  m_pagesStack = new AnimatedStackedWidget(central);
  m_pagesStack->addWidget(createReceiveView());  // 0: Получить
  m_pagesStack->addWidget(createSendView());     // 1: Отправить
  m_pagesStack->addWidget(createSettingsView()); // 2: Настройки

  contentRow->addWidget(m_pagesStack, 1);
  mainVBox->addLayout(contentRow, 1);

  // 3. Нижняя полоса (Status / Footer bar)
  setupBottomBar(mainVBox);

  m_dropOverlay = new DropOverlayWidget(central);
}

void MainWindow::setupTopBar(QVBoxLayout *mainVBox) {
  auto *topBar = new QWidget(this);
  topBar->setObjectName("topWindowBar");
  topBar->setFixedHeight(40);

  auto *layout = new QHBoxLayout(topBar);
  layout->setContentsMargins(16, 0, 10, 0);
  layout->setSpacing(10);

  // Логотип и название WinDrop слева в верхней полосе
  auto *logoIcon = new QLabel(topBar);
  logoIcon->setFixedSize(24, 24);
  logoIcon->setPixmap(
      QIcon(":/resources/icons/windrop_logo.svg").pixmap(24, 24));
  logoIcon->setScaledContents(true);
  layout->addWidget(logoIcon);

  auto *brandTitle = new QLabel(topBar);
  brandTitle->setObjectName("topBarTitle");
  brandTitle->setText(
      "<span style='color: #FFFFFF; font-weight: 700;'>Win</span><span "
      "style='color: #F8B368; font-weight: 700;'>Drop</span>");
  layout->addWidget(brandTitle);

  layout->addStretch();

  // Кнопки управления окном
  m_titleBar = new TitleBarWidget(topBar);
  layout->addWidget(m_titleBar);

  mainVBox->addWidget(topBar);
}

void MainWindow::setupBottomBar(QVBoxLayout *mainVBox) {
  auto *bottomBar = new QWidget(this);
  bottomBar->setObjectName("bottomStatusBar");
  bottomBar->setFixedHeight(32);

  auto *layout = new QHBoxLayout(bottomBar);
  layout->setContentsMargins(18, 0, 18, 0);
  layout->setSpacing(10);

  // Статус готовности к приему
  auto *statusDot = new QLabel("●", bottomBar);
  statusDot->setStyleSheet("color: #74D4C0; font-size: 11px;");
  layout->addWidget(statusDot);

  auto *statusText =
      new QLabel("Готов к передаче • 192.168.1.42 (Порт 53317)", bottomBar);
  statusText->setObjectName("bottomStatusText");
  layout->addWidget(statusText);

  layout->addStretch();

  // Ссылка на устранение неполадок
  auto *troubleLink = new QLabel("Устранение неисправностей", bottomBar);
  troubleLink->setObjectName("bottomStatusLink");
  troubleLink->setCursor(Qt::PointingHandCursor);
  layout->addWidget(troubleLink);

  auto *versionLabel = new QLabel("• v1.2", bottomBar);
  versionLabel->setObjectName("bottomStatusText");
  layout->addWidget(versionLabel);

  mainVBox->addWidget(bottomBar);
}

void MainWindow::setupSidebar(QHBoxLayout *root) {
  auto *sidebar = new QWidget(this);
  sidebar->setObjectName("sidebarRail");
  sidebar->setFixedWidth(210);

  auto *layout = new QVBoxLayout(sidebar);
  layout->setContentsMargins(14, 16, 14, 16);
  layout->setSpacing(8);

  // Кнопка 1: Получить
  m_tabReceiveBtn = new QPushButton("  Получить", sidebar);
  m_tabReceiveBtn->setIcon(QIcon(":/resources/icons/wifi.svg"));
  m_tabReceiveBtn->setIconSize(QSize(20, 20));
  m_tabReceiveBtn->setProperty("class", "navTabBtn");
  m_tabReceiveBtn->setCheckable(true);
  m_tabReceiveBtn->setCursor(Qt::PointingHandCursor);

  // Кнопка 2: Отправить
  m_tabSendBtn = new QPushButton("  Отправить", sidebar);
  m_tabSendBtn->setIcon(QIcon(":/resources/icons/send.svg"));
  m_tabSendBtn->setIconSize(QSize(20, 20));
  m_tabSendBtn->setProperty("class", "navTabBtn");
  m_tabSendBtn->setCheckable(true);
  m_tabSendBtn->setChecked(true);
  m_tabSendBtn->setCursor(Qt::PointingHandCursor);

  // Кнопка 3: Настройки
  m_tabSettingsBtn = new QPushButton("  Настройки", sidebar);
  m_tabSettingsBtn->setIcon(QIcon(":/resources/icons/settings.svg"));
  m_tabSettingsBtn->setIconSize(QSize(20, 20));
  m_tabSettingsBtn->setProperty("class", "navTabBtn");
  m_tabSettingsBtn->setCheckable(true);
  m_tabSettingsBtn->setCursor(Qt::PointingHandCursor);

  layout->addWidget(m_tabReceiveBtn);
  layout->addWidget(m_tabSendBtn);
  layout->addWidget(m_tabSettingsBtn);

  layout->addStretch();

  connect(m_tabReceiveBtn, &QPushButton::clicked, this,
          [this]() { switchNavTab(0); });
  connect(m_tabSendBtn, &QPushButton::clicked, this,
          [this]() { switchNavTab(1); });
  connect(m_tabSettingsBtn, &QPushButton::clicked, this,
          [this]() { switchNavTab(2); });

  root->addWidget(sidebar);
}

void MainWindow::switchNavTab(int index) {
  m_tabReceiveBtn->setChecked(index == 0);
  m_tabSendBtn->setChecked(index == 1);
  m_tabSettingsBtn->setChecked(index == 2);
  m_pagesStack->slideToPage(index);

  // Оптимизация: запускаем таймер логотипа только когда открыт экран "Получить"
  if (m_logoWidget) {
    if (index == 0) {
      m_logoWidget->resumeAnimation();
    } else {
      m_logoWidget->pauseAnimation();
    }
  }
}

// ----------------- ЭКРАН: ПОЛУЧИТЬ -----------------
QWidget *MainWindow::createReceiveView() {
  auto *page = new QWidget(this);
  auto *layout = new QVBoxLayout(page);
  layout->setContentsMargins(40, 14, 40, 20);

  // Верхняя панель иконок (История, Инфо) векторными SVG-иконками
  auto *topRow = new QHBoxLayout();
  topRow->addStretch();

  auto *btnHistory = new QPushButton(page);
  btnHistory->setIcon(QIcon(":/resources/icons/history.svg"));
  btnHistory->setIconSize(QSize(18, 18));
  btnHistory->setProperty("class", "iconActionBtn");
  btnHistory->setToolTip("История передач");
  btnHistory->setCursor(Qt::PointingHandCursor);
  topRow->addWidget(btnHistory);

  auto *btnInfo = new QPushButton(page);
  btnInfo->setIcon(QIcon(":/resources/icons/info.svg"));
  btnInfo->setIconSize(QSize(18, 18));
  btnInfo->setProperty("class", "iconActionBtn");
  btnInfo->setToolTip("О программе WinDrop");
  btnInfo->setCursor(Qt::PointingHandCursor);
  topRow->addWidget(btnInfo);

  layout->addLayout(topRow);
  layout->addStretch(2);

  // Центральный круговой осенний логотип WinDrop
  m_logoWidget = new WindropAutumnLogo(page);
  layout->addWidget(m_logoWidget, 0, Qt::AlignCenter);

  layout->addSpacing(20);

  // Имя устройства
  m_aliasLabel = new QLabel("WinDrop Master", page);
  m_aliasLabel->setStyleSheet("font-size: 32px; font-weight: 700; color: "
                              "#FFFFFF; letter-spacing: -0.3px;");
  layout->addWidget(m_aliasLabel, 0, Qt::AlignCenter);

  // LAN статус
  QString ip = WinDrop::Net::Server::getLocalIpAddress();
  int port = m_server ? m_server->getPort() : 8000;
  m_hashLabel = new QLabel(QString("LAN %1:%2 • Готов к получению").arg(ip).arg(port), page);
  m_hashLabel->setStyleSheet(
      "font-size: 14px; color: #F5A644; font-weight: 500;");
  layout->addWidget(m_hashLabel, 0, Qt::AlignCenter);

  layout->addStretch(3);

  // Переключатель "Быстрое сохранение" с плавной анимацией
  auto *saveTitle = new QLabel("Быстрое сохранение", page);
  saveTitle->setStyleSheet("font-size: 13px; color: #DEE3E0;");
  layout->addWidget(saveTitle, 0, Qt::AlignCenter);

  auto *segmented = new AnimatedSegmentedControl(
      {"Отключено", "Избранное", "Включено"}, 0, page);
  connect(segmented, &AnimatedSegmentedControl::indexChanged, this, [this](int idx) {
      m_quickSave = (idx == 2);
      if (m_server) m_server->setQuickSave(m_quickSave);
  });
  layout->addWidget(segmented, 0, Qt::AlignCenter);

  return page;
}

// ----------------- ЭКРАН: ОТПРАВИТЬ -----------------
QWidget *MainWindow::createSendView() {
  auto *page = new QWidget(this);
  auto *layout = new QVBoxLayout(page);
  layout->setContentsMargins(40, 24, 40, 24);
  layout->setSpacing(14);

  // 1. БЛОК ВЫБОРКИ (Виджет 4 плиток: [Файл] [Папка] [Текст] [Вставить])
  m_pickerSection = new QWidget(page);
  auto *pickerLayout = new QVBoxLayout(m_pickerSection);
  pickerLayout->setContentsMargins(0, 0, 0, 0);
  pickerLayout->setSpacing(12);

  auto *pickerTitle = new QLabel("Выборка данных", m_pickerSection);
  pickerTitle->setProperty("class", "sectionHeader");
  pickerLayout->addWidget(pickerTitle);

  auto *tilesRow = new QHBoxLayout();
  tilesRow->setSpacing(12);

  auto *tileFile = new AnimatedTileButton("Файл", ":/resources/icons/file.svg",
                                          m_pickerSection);
  connect(tileFile, &QPushButton::clicked, this, &MainWindow::onSelectFile);

  auto *tileFolder = new AnimatedTileButton(
      "Папка", ":/resources/icons/folder.svg", m_pickerSection);
  connect(tileFolder, &QPushButton::clicked, this, &MainWindow::onSelectFolder);

  auto *tileText = new AnimatedTileButton("Текст", ":/resources/icons/text.svg",
                                          m_pickerSection);
  connect(tileText, &QPushButton::clicked, this, &MainWindow::onSelectText);

  auto *tilePaste = new AnimatedTileButton(
      "Вставить", ":/resources/icons/paste.svg", m_pickerSection);
  connect(tilePaste, &QPushButton::clicked, this, &MainWindow::onSelectPaste);

  tilesRow->addWidget(tileFile);
  tilesRow->addWidget(tileFolder);
  tilesRow->addWidget(tileText);
  tilesRow->addWidget(tilePaste);
  tilesRow->addStretch();
  pickerLayout->addLayout(tilesRow);

  layout->addWidget(m_pickerSection);

  // 2. КАРТОЧКА ВЫБОРКИ (когда файлы выбраны или перетащены)
  m_selectionCard = new QFrame(page);
  m_selectionCard->setProperty("class", "selectionCard");
  auto *selCardLayout = new QVBoxLayout(m_selectionCard);
  selCardLayout->setContentsMargins(20, 18, 20, 18);
  selCardLayout->setSpacing(8);

  auto *selTopRow = new QHBoxLayout();
  auto *selTitle = new QLabel("Выбранные элементы", m_selectionCard);
  selTitle->setProperty("class", "sectionHeader");
  selTopRow->addWidget(selTitle);
  selTopRow->addStretch();

  // Крестик закрытия/очистки выборки в правом верхнем углу
  auto *btnCloseSel = new QPushButton(m_selectionCard);
  btnCloseSel->setIcon(QIcon(":/resources/icons/close.svg"));
  btnCloseSel->setIconSize(QSize(12, 12));
  btnCloseSel->setFixedSize(28, 28);
  btnCloseSel->setCursor(Qt::PointingHandCursor);
  btnCloseSel->setStyleSheet("QPushButton {"
                             "  background: rgba(255, 255, 255, 0.05);"
                             "  border: 1px solid rgba(255, 255, 255, 0.10);"
                             "  border-radius: 14px;"
                             "}"
                             "QPushButton:hover {"
                             "  background: rgba(255, 255, 255, 0.15);"
                             "  border-color: rgba(255, 255, 255, 0.25);"
                             "}");
  connect(btnCloseSel, &QPushButton::clicked, this,
          &MainWindow::onClearSelection);
  selTopRow->addWidget(btnCloseSel);
  selCardLayout->addLayout(selTopRow);

  m_selectionCountLabel = new QLabel("Файлов: 1", m_selectionCard);
  m_selectionCountLabel->setStyleSheet("color: #DEE3E0; font-size: 13.5px;");
  selCardLayout->addWidget(m_selectionCountLabel);

  m_selectionSizeLabel = new QLabel("Размер: 32.1 KB", m_selectionCard);
  m_selectionSizeLabel->setStyleSheet("color: #DEE3E0; font-size: 13.5px;");
  selCardLayout->addWidget(m_selectionSizeLabel);

  // Превью миниатюры со скруглением
  m_thumbnailPreview = new QLabel(m_selectionCard);
  m_thumbnailPreview->setFixedSize(48, 42);
  m_thumbnailPreview->setAlignment(Qt::AlignCenter);
  m_thumbnailPreview->setPixmap(
      QIcon(":/resources/icons/image.svg").pixmap(24, 24));
  m_thumbnailPreview->setStyleSheet(
      "background-color: rgba(255, 255, 255, 0.06); border-radius: 10px; "
      "border: 1px solid rgba(255, 255, 255, 0.12);");
  selCardLayout->addWidget(m_thumbnailPreview);

  // Кнопки [Редактировать] и [+ Добавить] со скруглёнными пилюлями
  // (border-radius: 18px)
  auto *selBottomRow = new QHBoxLayout();
  selBottomRow->setSpacing(12);
  selBottomRow->addStretch();

  auto *btnEdit = new QPushButton("Редактировать", m_selectionCard);
  btnEdit->setObjectName("btnEditSelection");
  btnEdit->setProperty("class", "textActionBtn");
  btnEdit->setCursor(Qt::PointingHandCursor);
  btnEdit->setFixedHeight(36);
  btnEdit->setStyleSheet("QPushButton#btnEditSelection {"
                         "  background: transparent;"
                         "  border: 1px solid rgba(245, 166, 68, 0.45);"
                         "  border-radius: 18px;"
                         "  color: #F8B368;"
                         "  font-size: 13.5px;"
                         "  font-weight: 600;"
                         "  padding: 0 20px;"
                         "}"
                         "QPushButton#btnEditSelection:hover {"
                         "  background: rgba(245, 166, 68, 0.12);"
                         "  border-color: rgba(245, 166, 68, 0.70);"
                         "  color: #FFC98A;"
                         "}");
  connect(btnEdit, &QPushButton::clicked, this, &MainWindow::onSelectFile);
  selBottomRow->addWidget(btnEdit);

  auto *btnAdd = new QPushButton("＋ Добавить", m_selectionCard);
  btnAdd->setObjectName("btnAddSelection");
  btnAdd->setProperty("class", "amberPillBtn");
  btnAdd->setCursor(Qt::PointingHandCursor);
  btnAdd->setFixedHeight(36);
  btnAdd->setStyleSheet("QPushButton#btnAddSelection {"
                        "  background: qlineargradient(x1:0, y1:0, x2:1, y2:1, "
                        "stop:0 #F5A644, stop:1 #E06C2B);"
                        "  color: #241407;"
                        "  border: 1px solid rgba(255, 255, 255, 0.25);"
                        "  border-radius: 18px;"
                        "  font-size: 13.5px;"
                        "  font-weight: 700;"
                        "  padding: 0 22px;"
                        "}"
                        "QPushButton#btnAddSelection:hover {"
                        "  background: qlineargradient(x1:0, y1:0, x2:1, y2:1, "
                        "stop:0 #FFB75E, stop:1 #ED7B38);"
                        "  border-color: rgba(255, 255, 255, 0.45);"
                        "}"
                        "QPushButton#btnAddSelection:pressed {"
                        "  background-color: #CC581A;"
                        "}");
  connect(btnAdd, &QPushButton::clicked, this, &MainWindow::onSelectFile);
  selBottomRow->addWidget(btnAdd);

  selCardLayout->addLayout(selBottomRow);
  layout->addWidget(m_selectionCard);

  // 3. ПЛАШКА АКТИВНОЙ ПЕРЕДАЧИ (Transfer Progress Card)
  m_transferCard = new TransferCardWidget(page);
  layout->addWidget(m_transferCard);

  layout->addSpacing(8);

  // 4. СЕКЦИЯ: Устройства поблизости
  auto *devHeaderRow = new QHBoxLayout();
  auto *devTitle = new QLabel("Устройства поблизости", page);
  devTitle->setProperty("class", "sectionHeader");
  devHeaderRow->addWidget(devTitle);
  devHeaderRow->addSpacing(16);

  // Векторные иконки в строке заголовка
  auto *btnReload = new QPushButton(page);
  btnReload->setIcon(QIcon(":/resources/icons/refresh.svg"));
  btnReload->setIconSize(QSize(18, 18));
  btnReload->setProperty("class", "iconActionBtn");
  btnReload->setToolTip("Поиск устройств в сети");
  connect(btnReload, &QPushButton::clicked, this,
          &MainWindow::onRefreshDevices);

  auto *btnManual = new QPushButton(page);
  btnManual->setIcon(QIcon(":/resources/icons/target.svg"));
  btnManual->setIconSize(QSize(18, 18));
  btnManual->setProperty("class", "iconActionBtn");
  btnManual->setToolTip("Ручной ввод адреса");
  connect(btnManual, &QPushButton::clicked, this, &MainWindow::onManualIpInput);

  auto *btnFav = new QPushButton(page);
  btnFav->setIcon(QIcon(":/resources/icons/heart.svg"));
  btnFav->setIconSize(QSize(18, 18));
  btnFav->setProperty("class", "iconActionBtn");
  btnFav->setToolTip("Избранные устройства");

  auto *btnDevSet = new QPushButton(page);
  btnDevSet->setIcon(QIcon(":/resources/icons/settings.svg"));
  btnDevSet->setIconSize(QSize(18, 18));
  btnDevSet->setProperty("class", "iconActionBtn");
  btnDevSet->setToolTip("Настройки обнаружения");

  devHeaderRow->addWidget(btnReload);
  devHeaderRow->addWidget(btnManual);
  devHeaderRow->addWidget(btnFav);
  devHeaderRow->addWidget(btnDevSet);
  devHeaderRow->addStretch();

  layout->addLayout(devHeaderRow);

  // 5. Список карточек устройств
  auto *devicesContainer = new QWidget(page);
  m_devicesListLayout = new QVBoxLayout(devicesContainer);
  m_devicesListLayout->setContentsMargins(0, 0, 0, 0);
  m_devicesListLayout->setSpacing(8);

  populateDeviceCards();
  layout->addWidget(devicesContainer);

  layout->addStretch();

  updateSelectionVisibility(false);

  return page;
}

void MainWindow::populateDeviceCards() {
  // Очищаем предыдущие виджеты
  QLayoutItem *item;
  while ((item = m_devicesListLayout->takeAt(0)) != nullptr) {
    if (item->widget()) {
      item->widget()->deleteLater();
    }
    delete item;
  }

  if (m_devices.empty()) {
    auto *emptyWidget = new QWidget();
    auto *emptyLayout = new QVBoxLayout(emptyWidget);
    emptyLayout->setContentsMargins(20, 28, 20, 28);
    emptyLayout->setSpacing(8);

    auto *icon = new QLabel("📡", emptyWidget);
    icon->setStyleSheet("font-size: 30px; background: transparent;");
    icon->setAlignment(Qt::AlignCenter);

    auto *title = new QLabel("Поиск устройств поблизости...", emptyWidget);
    title->setStyleSheet("color: #FFFFFF; font-size: 15px; font-weight: 600; background: transparent;");
    title->setAlignment(Qt::AlignCenter);

    auto *desc = new QLabel("Откройте WinDrop на другом ПК на вкладке «Получить»,\nили нажмите значок мишени выше для прямого ввода IP.", emptyWidget);
    desc->setStyleSheet("color: #DEE3E0; font-size: 12.5px; background: transparent;");
    desc->setAlignment(Qt::AlignCenter);

    emptyLayout->addWidget(icon);
    emptyLayout->addWidget(title);
    emptyLayout->addWidget(desc);
    m_devicesListLayout->addWidget(emptyWidget);
  } else {
    for (const auto &dev : m_devices) {
      auto *card = new DeviceCardWidget(dev, this);
      connect(card, &DeviceCardWidget::sendRequested, this,
              &MainWindow::onDeviceClicked);
      m_devicesListLayout->addWidget(card);
    }
  }
}

void MainWindow::updateSelectionVisibility(bool animated) {
  bool hasItems = !m_selectedPayload.empty();

  if (hasItems) {
    m_selectionCountLabel->setText(
        QString("Файлов: %1").arg(m_selectedPayload.size()));
    m_selectionSizeLabel->setText(
        QString("Размер: %1").arg(m_selectedPayload[0].sizeStr));

    // Выбираем векторную иконку по типу
    QString iconRes = ":/resources/icons/file.svg";
    if (m_selectedPayload[0].type == PayloadType::Folder)
      iconRes = ":/resources/icons/folder.svg";
    else if (m_selectedPayload[0].type == PayloadType::Text ||
             m_selectedPayload[0].type == PayloadType::Clipboard)
      iconRes = ":/resources/icons/text.svg";
    else if (m_selectedPayload[0].type == PayloadType::Media ||
             m_selectedPayload[0].name.endsWith(".png", Qt::CaseInsensitive) ||
             m_selectedPayload[0].name.endsWith(".jpg", Qt::CaseInsensitive))
      iconRes = ":/resources/icons/image.svg";

    m_thumbnailPreview->setPixmap(QIcon(iconRes).pixmap(24, 24));
  }

  if (!animated) {
    m_pickerSection->setVisible(!hasItems);
    m_selectionCard->setVisible(hasItems);
    return;
  }

  // Плавная анимация переключения (Fade-in/Fade-out)
  QWidget *toHide = hasItems ? m_pickerSection : m_selectionCard;
  QWidget *toShow = hasItems ? m_selectionCard : m_pickerSection;

  auto *opacityHide = new QGraphicsOpacityEffect(toHide);
  toHide->setGraphicsEffect(opacityHide);

  auto *animHide = new QPropertyAnimation(opacityHide, "opacity", this);
  animHide->setDuration(120);
  animHide->setStartValue(1.0);
  animHide->setEndValue(0.0);

  connect(animHide, &QPropertyAnimation::finished, this,
          [this, toHide, toShow, animHide]() {
            toHide->setVisible(false);
            toHide->setGraphicsEffect(nullptr);

            toShow->setVisible(true);
            auto *opacityShow = new QGraphicsOpacityEffect(toShow);
            toShow->setGraphicsEffect(opacityShow);

            auto *animShow =
                new QPropertyAnimation(opacityShow, "opacity", this);
            animShow->setDuration(160);
            animShow->setStartValue(0.0);
            animShow->setEndValue(1.0);
            animShow->setEasingCurve(QEasingCurve::OutCubic);

            connect(animShow, &QPropertyAnimation::finished, this,
                    [toShow, animShow]() {
                      toShow->setGraphicsEffect(nullptr);
                      animShow->deleteLater();
                    });
            animShow->start();
            animHide->deleteLater();
          });

  animHide->start();
}

void MainWindow::onSelectFile() {
  QString file =
      QFileDialog::getOpenFileName(this, "Выбрать файл для передачи");
  if (!file.isEmpty()) {
    m_selectedFilePath = file;
    QFileInfo info(file);
    m_selectedPayload.clear();
    m_selectedPayload.push_back(
        {"id_1", info.fileName(),
         QString::number(info.size() / 1024.0, 'f', 1) + " KB",
         PayloadType::File, ""});
    updateSelectionVisibility();
  }
}

void MainWindow::onSelectFolder() {
  QString dir = QFileDialog::getExistingDirectory(this, "Выбрать папку");
  if (!dir.isEmpty()) {
    QFileInfo info(dir);
    m_selectedPayload.clear();
    m_selectedPayload.push_back(
        {"id_dir", info.fileName(), "Папка", PayloadType::Folder, ""});
    updateSelectionVisibility();
  }
}

void MainWindow::onSelectText() {
  MessageInputDialog dlg(this);
  if (dlg.exec() == QDialog::Accepted) {
    QString text = dlg.getMessageText();
    if (!text.isEmpty()) {
      m_selectedPayload.clear();
      m_selectedPayload.push_back(
          {"id_text", "Текстовое сообщение",
           QString::number(text.toUtf8().size()) + " байт", PayloadType::Text,
           text});
      updateSelectionVisibility();
    }
  }
}

void MainWindow::onSelectPaste() {
  const QClipboard *clipboard = QGuiApplication::clipboard();
  QString text = clipboard->text();
  if (!text.isEmpty()) {
    m_selectedPayload.clear();
    m_selectedPayload.push_back(
        {"id_clip", "Буфер обмена",
         QString::number(text.toUtf8().size()) + " байт",
         PayloadType::Clipboard, text});
    updateSelectionVisibility();
  } else {
    QMessageBox::information(this, "Буфер обмена", "Буфер обмена пуст.");
  }
}

void MainWindow::onClearSelection() {
  m_selectedPayload.clear();
  updateSelectionVisibility();
}

void MainWindow::onDeviceClicked(const QString &deviceId) {
  auto it = std::find_if(m_devices.begin(), m_devices.end(),
                         [&](const DeviceItem &d) { return d.id == deviceId; });

  if (it == m_devices.end())
    return;

  if (m_selectedPayload.empty() || m_selectedFilePath.isEmpty()) {
    QMessageBox::information(
        this, "WinDrop",
        QString("Сначала выберите файл через кнопку «Файл», затем нажмите "
                "«Отправить» на карточке %1.")
            .arg(it->alias));
    return;
  }

  int targetPort = 8000;
  if (it->id.contains(':')) {
    bool ok = false;
    int p = it->id.section(':', -1).toInt(&ok);
    if (ok && p > 0) targetPort = p;
  }

  // 1. Показываем плашку прогресса передачи
  if (m_transferCard) {
    m_transferCard->startTransferReal(it->alias, m_selectedPayload[0].name,
                                      m_selectedPayload[0].sizeStr);
  }

  // 2. Связываем реальные сигналы прогресса клиента с карточкой
  disconnect(m_client, nullptr, nullptr, nullptr);

  connect(m_client, &WinDrop::Net::Client::transferProgress, this,
          [this](uint64_t sent, uint64_t total) {
            if (m_transferCard) {
              m_transferCard->updateRealProgress(sent, total);
            }
          });

  connect(m_client, &WinDrop::Net::Client::transferCompleted, this,
          [this](const QString &fileName, uint64_t totalBytes) {
            if (m_transferCard) {
              m_transferCard->finishRealTransfer();
            }
          });

  connect(m_client, &WinDrop::Net::Client::transferFailed, this,
          [this](const QString &err) {
            if (m_transferCard) {
              m_transferCard->cancelTransfer();
            }
            QMessageBox::warning(this, "Передача отклонена", err);
          });

  // 3. Запуск реальной передачи через WinAPI и Winsock2!
  m_client->sendFileAsync(it->ip, targetPort, m_selectedFilePath, m_deviceAlias,
                          it->alias);
}

void MainWindow::onManualIpInput() {
  bool ok = false;
  QString ip = QInputDialog::getText(
      this, "Ручной ввод адреса",
      "Введите IP-адрес получателя (например, 192.168.1.115):",
      QLineEdit::Normal, "192.168.1.", &ok);

  if (ok && !ip.trimmed().isEmpty()) {
    QString cleanIp = ip.trimmed();
    int port = 8000;
    if (cleanIp.contains(':')) {
      port = cleanIp.section(':', -1).toInt();
      cleanIp = cleanIp.section(':', 0, 0);
    }

    DeviceItem item;
    item.id = QString("%1:%2").arg(cleanIp).arg(port);
    item.alias = QString("Компьютер %1").arg(cleanIp);
    item.ip = cleanIp;
    item.deviceType = QString("Прямой ввод • порт %1").arg(port);
    item.icon = "🌐";
    item.isOnline = true;
    item.isSelected = false;

    // Проверяем, нет ли уже такого устройства
    auto it = std::find_if(m_devices.begin(), m_devices.end(), [&](const DeviceItem &d) {
        return d.id == item.id;
    });
    if (it == m_devices.end()) {
        m_devices.push_back(item);
    }
    populateDeviceCards();
  }
}

void MainWindow::onRefreshDevices() {
  if (m_discovery) {
    m_discovery->sendBeaconNow();
  }
  populateDeviceCards();
}


// ----------------- ЭКРАН: НАСТРОЙКИ -----------------
QWidget* MainWindow::createSettingsView()
{
    auto *page = new QWidget(this);
    auto *pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(0, 0, 0, 0);

    // Скролл-контейнер для настроек
    auto *scrollArea = new QScrollArea(page);
    scrollArea->setWidgetResizable(true);
    scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea->setStyleSheet("background: transparent; border: none;");

    auto *contentWidget = new QWidget();
    auto *layout = new QVBoxLayout(contentWidget);
    layout->setContentsMargins(40, 20, 40, 40);
    layout->setSpacing(6);

    // Заголовок "Настройки" по центру
    auto *title = new QLabel("Настройки", contentWidget);
    title->setObjectName("settingsPageTitle");
    layout->addWidget(title, 0, Qt::AlignCenter);

    layout->addSpacing(12);

    auto createRow = [](const QString &text, QWidget *control, QWidget *parent) -> QWidget* {
        auto *row = new QWidget(parent);
        auto *hLayout = new QHBoxLayout(row);
        hLayout->setContentsMargins(0, 4, 0, 4);

        auto *lbl = new QLabel(text, row);
        lbl->setProperty("class", "settingItemLabel");
        hLayout->addWidget(lbl);
        hLayout->addStretch();
        hLayout->addWidget(control);
        return row;
    };

    // 1. СЕКЦИЯ: ОБЩИЕ
    auto *cardGeneral = new QFrame(contentWidget);
    cardGeneral->setProperty("class", "selectionCard");
    auto *cgLayout = new QVBoxLayout(cardGeneral);
    cgLayout->setContentsMargins(20, 16, 20, 16);
    cgLayout->setSpacing(10);

    auto *hdrGeneral = new QLabel("Общие", cardGeneral);
    hdrGeneral->setProperty("class", "settingsCategoryHeader");
    cgLayout->addWidget(hdrGeneral);

    auto *btnTheme = new QPushButton("Системная  ▾", cardGeneral);
    btnTheme->setProperty("class", "settingButton");
    cgLayout->addWidget(createRow("Тема", btnTheme, cardGeneral));

    auto *btnColor = new QPushButton("WinDrop (Осень)  ▾", cardGeneral);
    btnColor->setProperty("class", "settingButton");
    cgLayout->addWidget(createRow("Цвет", btnColor, cardGeneral));

    auto *btnLang = new QPushButton("Системный", cardGeneral);
    btnLang->setProperty("class", "settingButton");
    cgLayout->addWidget(createRow("Язык", btnLang, cardGeneral));

    auto *swTray = new ToggleSwitch(false, cardGeneral);
    cgLayout->addWidget(createRow("Сворачивать в системный трей при закрытии", swTray, cardGeneral));

    auto *swAutostart = new ToggleSwitch(false, cardGeneral);
    cgLayout->addWidget(createRow("Автозагрузка", swAutostart, cardGeneral));

    auto *swAnimations = new ToggleSwitch(true, cardGeneral);
    cgLayout->addWidget(createRow("Анимации", swAnimations, cardGeneral));

    layout->addWidget(cardGeneral);
    layout->addSpacing(14);

    // 2. СЕКЦИЯ: ПОЛУЧЕНИЕ
    auto *cardReceive = new QFrame(contentWidget);
    cardReceive->setProperty("class", "selectionCard");
    auto *crLayout = new QVBoxLayout(cardReceive);
    crLayout->setContentsMargins(20, 16, 20, 16);
    crLayout->setSpacing(10);

    auto *hdrReceive = new QLabel("Получение", cardReceive);
    hdrReceive->setProperty("class", "settingsCategoryHeader");
    crLayout->addWidget(hdrReceive);

    auto *swQuickSave = new ToggleSwitch(m_quickSave, cardReceive);
    connect(swQuickSave, &ToggleSwitch::toggled, this, [this](bool on) {
        m_quickSave = on;
        if (m_server) m_server->setQuickSave(on);
    });
    crLayout->addWidget(createRow("Быстрое сохранение", swQuickSave, cardReceive));

    auto *swQuickFav = new ToggleSwitch(false, cardReceive);
    crLayout->addWidget(createRow("Быстрое сохранение для \"Избранных\"", swQuickFav, cardReceive));

    auto *swPin = new ToggleSwitch(false, cardReceive);
    crLayout->addWidget(createRow("Требовать PIN-код", swPin, cardReceive));

    m_btnSavePath = new QPushButton(QDir::toNativeSeparators(m_downloadFolder), cardReceive);
    m_btnSavePath->setProperty("class", "settingButton");
    connect(m_btnSavePath, &QPushButton::clicked, this, [this]() {
        QString dir = QFileDialog::getExistingDirectory(this, "Выберите папку для сохранения файлов", m_downloadFolder);
        if (!dir.isEmpty()) {
            m_downloadFolder = dir;
            m_btnSavePath->setText(QDir::toNativeSeparators(dir));
            if (m_server) {
                m_server->setDownloadFolder(dir);
            }
        }
    });
    crLayout->addWidget(createRow("Сохранять в папку", m_btnSavePath, cardReceive));

    auto *swAutoFinish = new ToggleSwitch(false, cardReceive);
    crLayout->addWidget(createRow("Автозавершение", swAutoFinish, cardReceive));

    auto *swSaveHistory = new ToggleSwitch(true, cardReceive);
    crLayout->addWidget(createRow("Сохранять историю", swSaveHistory, cardReceive));

    layout->addWidget(cardReceive);
    layout->addSpacing(14);

    // 3. СЕКЦИЯ: СЕТЬ
    auto *cardNetwork = new QFrame(contentWidget);
    cardNetwork->setProperty("class", "selectionCard");
    auto *cnLayout = new QVBoxLayout(cardNetwork);
    cnLayout->setContentsMargins(20, 16, 20, 16);
    cnLayout->setSpacing(10);

    auto *hdrNetwork = new QLabel("Сеть", cardNetwork);
    hdrNetwork->setProperty("class", "settingsCategoryHeader");
    cnLayout->addWidget(hdrNetwork);

    auto *serverControls = new QWidget(cardNetwork);
    auto *scLayout = new QHBoxLayout(serverControls);
    scLayout->setContentsMargins(0, 0, 0, 0);
    scLayout->setSpacing(8);

    auto *btnRefreshServer = new QPushButton(serverControls);
    btnRefreshServer->setIcon(QIcon(":/resources/icons/refresh.svg"));
    btnRefreshServer->setIconSize(QSize(16, 16));
    btnRefreshServer->setProperty("class", "iconActionBtn");
    btnRefreshServer->setFixedSize(36, 36);
    btnRefreshServer->setToolTip("Перезапустить сервер");

    auto *btnStopServer = new QPushButton(serverControls);
    btnStopServer->setIcon(QIcon(":/resources/icons/stop.svg"));
    btnStopServer->setIconSize(QSize(16, 16));
    btnStopServer->setProperty("class", "iconActionBtn");
    btnStopServer->setFixedSize(36, 36);
    btnStopServer->setToolTip("Остановить сервер");

    scLayout->addWidget(btnRefreshServer);
    scLayout->addWidget(btnStopServer);
    cnLayout->addWidget(createRow("Сервер", serverControls, cardNetwork));

    auto *btnDeviceAlias = new QPushButton("WinDrop Master", cardNetwork);
    btnDeviceAlias->setProperty("class", "settingButton");
    cnLayout->addWidget(createRow("Имя устройства", btnDeviceAlias, cardNetwork));

    layout->addWidget(cardNetwork);
    layout->addSpacing(14);

    // 4. СЕКЦИЯ: ДРУГОЕ
    auto *cardOther = new QFrame(contentWidget);
    cardOther->setProperty("class", "selectionCard");
    auto *coLayout = new QVBoxLayout(cardOther);
    coLayout->setContentsMargins(20, 16, 20, 16);
    coLayout->setSpacing(10);

    auto *hdrOther = new QLabel("Другое", cardOther);
    hdrOther->setProperty("class", "settingsCategoryHeader");
    coLayout->addWidget(hdrOther);

    auto *btnAbout = new QPushButton("Открыть", cardOther);
    btnAbout->setProperty("class", "settingButton");
    coLayout->addWidget(createRow("О WinDrop", btnAbout, cardOther));

    auto *btnDonate = new QPushButton("Пожертвовать", cardOther);
    btnDonate->setProperty("class", "settingButton");
    coLayout->addWidget(createRow("Поддержать WinDrop", btnDonate, cardOther));

    auto *btnPrivacy = new QPushButton("Открыть", cardOther);
    btnPrivacy->setProperty("class", "settingButton");
    coLayout->addWidget(createRow("Политика конфиденциальности", btnPrivacy, cardOther));

    layout->addWidget(cardOther);

    scrollArea->setWidget(contentWidget);
    pageLayout->addWidget(scrollArea);

    return page;
}
