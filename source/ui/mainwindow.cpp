#include "mainwindow.h"
#include "localsendtheme.h"
#include "windropautumnlogo.h"
#include "messageinputdialog.h"
#include "toggleswitch.h"
#include "animatedstackedwidget.h"
#include "animatedtilebutton.h"
#include "animatedsegmentedcontrol.h"

#include <QFileDialog>
#include <QClipboard>
#include <QGuiApplication>
#include <QMessageBox>
#include <QDateTime>
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QEasingCurve>
#include <QScrollArea>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle("WinDrop");
    resize(1020, 680);
    setMinimumSize(850, 550);

    // Загрузка осенней фоновой картины
    m_bgPixmap.load(":/resources/images/autumn_bg.jpg");

    setStyleSheet(LocalSendTheme::getQSS());

    // Тестовые устройства в сети
    m_devices = {
        {"d1", "Бодрый Апельсин", "192.168.1.42", "Windows", "💻", true, false},
        {"d2", "Быстрый Сокол", "192.168.1.18", "Android", "📱", true, false}
    };

    setupUI();

    // Показываем вкладку "Получить" (Receive) по умолчанию при старте
    switchNavTab(0);
}

MainWindow::~MainWindow()
{
}

void MainWindow::paintEvent(QPaintEvent *event)
{
    QMainWindow::paintEvent(event);

    QPainter p(this);
    if (!m_bgPixmap.isNull()) {
        // Отрисовка масштабируемого фона с сохранением пропорций и заполнением
        p.drawPixmap(rect(), m_bgPixmap.scaled(size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));

        // Затемняющий оверлей для идеальной читаемости интерфейса
        p.fillRect(rect(), QColor(10, 14, 12, 110));
    }
}

void MainWindow::setupUI()
{
    auto *central = new QWidget(this);
    central->setObjectName("centralWidget");
    setCentralWidget(central);

    auto *root = new QHBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    setupSidebar(root);

    m_pagesStack = new AnimatedStackedWidget(this);
    m_pagesStack->addWidget(createReceiveView());   // 0: Получить
    m_pagesStack->addWidget(createSendView());      // 1: Отправить
    m_pagesStack->addWidget(createSettingsView());  // 2: Настройки

    root->addWidget(m_pagesStack, 1);
}

void MainWindow::setupSidebar(QHBoxLayout *root)
{
    auto *sidebar = new QWidget(this);
    sidebar->setObjectName("sidebarRail");
    sidebar->setFixedWidth(230);

    auto *layout = new QVBoxLayout(sidebar);
    layout->setContentsMargins(24, 28, 20, 24);
    layout->setSpacing(12);

    // Заголовок WinDrop
    auto *logoTitle = new QLabel("WinDrop", sidebar);
    logoTitle->setObjectName("appBrandTitle");
    layout->addWidget(logoTitle);

    layout->addSpacing(32);

    // Кнопка 1: Получить (с Wi-Fi значком)
    m_tabReceiveBtn = new QPushButton("  Получить", sidebar);
    m_tabReceiveBtn->setIcon(QIcon(":/resources/icons/wifi.svg"));
    m_tabReceiveBtn->setIconSize(QSize(20, 20));
    m_tabReceiveBtn->setProperty("class", "navTabBtn");
    m_tabReceiveBtn->setCheckable(true);
    m_tabReceiveBtn->setCursor(Qt::PointingHandCursor);

    // Кнопка 2: Отправить (с иконкой самолетика/стрелочки)
    m_tabSendBtn = new QPushButton("  Отправить", sidebar);
    m_tabSendBtn->setIcon(QIcon(":/resources/icons/send.svg"));
    m_tabSendBtn->setIconSize(QSize(20, 20));
    m_tabSendBtn->setProperty("class", "navTabBtn");
    m_tabSendBtn->setCheckable(true);
    m_tabSendBtn->setChecked(true);
    m_tabSendBtn->setCursor(Qt::PointingHandCursor);

    // Кнопка 3: Настройки (с иконкой шестеренки)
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

    connect(m_tabReceiveBtn, &QPushButton::clicked, this, [this]() { switchNavTab(0); });
    connect(m_tabSendBtn, &QPushButton::clicked, this, [this]() { switchNavTab(1); });
    connect(m_tabSettingsBtn, &QPushButton::clicked, this, [this]() { switchNavTab(2); });

    root->addWidget(sidebar);
}

void MainWindow::switchNavTab(int index)
{
    m_tabReceiveBtn->setChecked(index == 0);
    m_tabSendBtn->setChecked(index == 1);
    m_tabSettingsBtn->setChecked(index == 2);
    m_pagesStack->slideToPage(index);
}

// ----------------- ЭКРАН: ПОЛУЧИТЬ (Скриншот 1) -----------------
QWidget* MainWindow::createReceiveView()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(40, 24, 40, 36);

    // Верхняя панель иконок (История, Инфо) в правом углу
    auto *topRow = new QHBoxLayout();
    topRow->addStretch();

    auto *btnHistory = new QPushButton("🕒", page);
    btnHistory->setProperty("class", "iconActionBtn");
    btnHistory->setToolTip("История");
    topRow->addWidget(btnHistory);

    auto *btnInfo = new QPushButton("ℹ", page);
    btnInfo->setProperty("class", "iconActionBtn");
    btnInfo->setToolTip("О программе");
    topRow->addWidget(btnInfo);

    layout->addLayout(topRow);
    layout->addStretch(2);

    // Центральный круговой осенний логотип WinDrop ("Капля ветра и осени")
    auto *logoWidget = new WindropAutumnLogo(page);
    layout->addWidget(logoWidget, 0, Qt::AlignCenter);

    layout->addSpacing(20);

    // Название псевдонима: WinDrop Node
    m_aliasLabel = new QLabel("WinDrop Master", page);
    m_aliasLabel->setStyleSheet("font-size: 34px; font-weight: 600; color: #FFFFFF; font-family: 'Segoe UI', sans-serif;");
    layout->addWidget(m_aliasLabel, 0, Qt::AlignCenter);

    // Номер LAN #101
    m_hashLabel = new QLabel("LAN #101 #1", page);
    m_hashLabel->setStyleSheet("font-size: 16px; color: #F5A644; font-weight: 500;");
    layout->addWidget(m_hashLabel, 0, Qt::AlignCenter);

    layout->addStretch(3);

    // Переключатель "Быстрое сохранение" внизу с плавной анимацией скользящей плашки
    auto *saveTitle = new QLabel("Быстрое сохранение", page);
    saveTitle->setStyleSheet("font-size: 13px; color: #DEE3E0;");
    layout->addWidget(saveTitle, 0, Qt::AlignCenter);

    auto *segmented = new AnimatedSegmentedControl({"Отключено", "Избранное", "Включено"}, 0, page);
    layout->addWidget(segmented, 0, Qt::AlignCenter);

    return page;
}

// ----------------- ЭКРАН: ОТПРАВИТЬ (Скриншоты 2, 3, 4) -----------------
QWidget* MainWindow::createSendView()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(40, 36, 40, 24);
    layout->setSpacing(16);

    // 1. БЛОК ВЫБОРКИ (Виджет 4 плиток: [Файл] [Папка] [Текст] [Вставить]) - скриншот 2
    m_pickerSection = new QWidget(page);
    auto *pickerLayout = new QVBoxLayout(m_pickerSection);
    pickerLayout->setContentsMargins(0, 0, 0, 0);
    pickerLayout->setSpacing(12);

    auto *pickerTitle = new QLabel("Выборка", m_pickerSection);
    pickerTitle->setProperty("class", "sectionHeader");
    pickerLayout->addWidget(pickerTitle);

    auto *tilesRow = new QHBoxLayout();
    tilesRow->setSpacing(12);

    auto *tileFile = new AnimatedTileButton("Файл", ":/resources/icons/file.svg", m_pickerSection);
    connect(tileFile, &QPushButton::clicked, this, &MainWindow::onSelectFile);

    auto *tileFolder = new AnimatedTileButton("Папка", ":/resources/icons/folder.svg", m_pickerSection);
    connect(tileFolder, &QPushButton::clicked, this, &MainWindow::onSelectFolder);

    auto *tileText = new AnimatedTileButton("Текст", ":/resources/icons/text.svg", m_pickerSection);
    connect(tileText, &QPushButton::clicked, this, &MainWindow::onSelectText);

    auto *tilePaste = new AnimatedTileButton("Вставить", ":/resources/icons/paste.svg", m_pickerSection);
    connect(tilePaste, &QPushButton::clicked, this, &MainWindow::onSelectPaste);

    tilesRow->addWidget(tileFile);
    tilesRow->addWidget(tileFolder);
    tilesRow->addWidget(tileText);
    tilesRow->addWidget(tilePaste);
    tilesRow->addStretch();
    pickerLayout->addLayout(tilesRow);

    layout->addWidget(m_pickerSection);

    // 2. КАРТОЧКА ВЫБОРКИ (когда файлы выбраны) - скриншот 4
    m_selectionCard = new QFrame(page);
    m_selectionCard->setProperty("class", "selectionCard");
    auto *selCardLayout = new QVBoxLayout(m_selectionCard);
    selCardLayout->setContentsMargins(20, 18, 20, 18);
    selCardLayout->setSpacing(8);

    auto *selTopRow = new QHBoxLayout();
    auto *selTitle = new QLabel("Выборка", m_selectionCard);
    selTitle->setProperty("class", "sectionHeader");
    selTopRow->addWidget(selTitle);
    selTopRow->addStretch();

    // Крестик закрытия/очистки выборки в правом верхнем углу (скриншот 4)
    auto *btnCloseSel = new QPushButton("✕", m_selectionCard);
    btnCloseSel->setStyleSheet("background: transparent; border: none; font-size: 16px; color: #DEE3E0; font-weight: bold;");
    btnCloseSel->setCursor(Qt::PointingHandCursor);
    connect(btnCloseSel, &QPushButton::clicked, this, &MainWindow::onClearSelection);
    selTopRow->addWidget(btnCloseSel);
    selCardLayout->addLayout(selTopRow);

    m_selectionCountLabel = new QLabel("Файлов: 1", m_selectionCard);
    m_selectionCountLabel->setStyleSheet("color: #DEE3E0; font-size: 13.5px;");
    selCardLayout->addWidget(m_selectionCountLabel);

    m_selectionSizeLabel = new QLabel("Размер: 32.1 KB", m_selectionCard);
    m_selectionSizeLabel->setStyleSheet("color: #DEE3E0; font-size: 13.5px;");
    selCardLayout->addWidget(m_selectionSizeLabel);

    // Превью миниатюры с аккуратной векторной иконкой (скриншот)
    m_thumbnailPreview = new QLabel(m_selectionCard);
    m_thumbnailPreview->setFixedSize(50, 42);
    m_thumbnailPreview->setAlignment(Qt::AlignCenter);
    m_thumbnailPreview->setPixmap(QIcon(":/resources/icons/image.svg").pixmap(24, 24));
    m_thumbnailPreview->setStyleSheet("background-color: #243530; border-radius: 8px; border: 1px solid #334943;");
    selCardLayout->addWidget(m_thumbnailPreview);

    // Кнопки [Редактировать] и [+ Добавить] внизу карточки
    auto *selBottomRow = new QHBoxLayout();
    selBottomRow->setSpacing(12);
    selBottomRow->addStretch();

    auto *btnEdit = new QPushButton("Редактировать", m_selectionCard);
    btnEdit->setCursor(Qt::PointingHandCursor);
    btnEdit->setStyleSheet(
        "QPushButton {"
        "  background: transparent;"
        "  border: 1px solid rgba(255, 255, 255, 0.15);"
        "  color: #F8B368;"
        "  font-size: 13.5px;"
        "  font-weight: 600;"
        "  padding: 8px 18px;"
        "  border-radius: 18px;"
        "}"
        "QPushButton:hover {"
        "  background-color: rgba(255, 255, 255, 0.08);"
        "  color: #FFC98A;"
        "  border-color: rgba(245, 166, 68, 0.45);"
        "}"
    );
    connect(btnEdit, &QPushButton::clicked, this, &MainWindow::onSelectFile);
    selBottomRow->addWidget(btnEdit);

    auto *btnAdd = new QPushButton("＋ Добавить", m_selectionCard);
    btnAdd->setCursor(Qt::PointingHandCursor);
    btnAdd->setStyleSheet(
        "QPushButton {"
        "  background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #F5A644, stop:1 #E06C2B);"
        "  color: #241407;"
        "  border: 1px solid rgba(255, 255, 255, 0.2);"
        "  border-radius: 18px;"
        "  padding: 8px 22px;"
        "  font-size: 13.5px;"
        "  font-weight: 700;"
        "}"
        "QPushButton:hover {"
        "  background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #FFB75E, stop:1 #ED7B38);"
        "  border-color: rgba(255, 255, 255, 0.35);"
        "}"
        "QPushButton:pressed {"
        "  background-color: #CC581A;"
        "}"
    );
    connect(btnAdd, &QPushButton::clicked, this, &MainWindow::onSelectFile);
    selBottomRow->addWidget(btnAdd);

    selCardLayout->addLayout(selBottomRow);
    layout->addWidget(m_selectionCard);

    layout->addSpacing(12);

    // 3. СЕКЦИЯ: Устройства поблизости (скриншот 2, 3)
    auto *devHeaderRow = new QHBoxLayout();
    auto *devTitle = new QLabel("Устройства поблизости", page);
    devTitle->setProperty("class", "sectionHeader");
    devHeaderRow->addWidget(devTitle);
    devHeaderRow->addSpacing(16);

    // Иконки в строке заголовка: [Обновить] [Ручной ввод/Радар] [Избранное] [Настройки] (скриншот 2, 3)
    auto *btnReload = new QPushButton(page);
    btnReload->setIcon(QIcon(":/resources/icons/refresh.svg"));
    btnReload->setIconSize(QSize(18, 18));
    btnReload->setProperty("class", "iconActionBtn");
    btnReload->setToolTip("Поиск устройств");
    connect(btnReload, &QPushButton::clicked, this, &MainWindow::onRefreshDevices);

    auto *btnManual = new QPushButton(page);
    btnManual->setIcon(QIcon(":/resources/icons/target.svg"));
    btnManual->setIconSize(QSize(18, 18));
    btnManual->setProperty("class", "iconActionBtn");
    btnManual->setToolTip("Ручной ввод адреса");

    auto *btnFav = new QPushButton(page);
    btnFav->setIcon(QIcon(":/resources/icons/heart.svg"));
    btnFav->setIconSize(QSize(18, 18));
    btnFav->setProperty("class", "iconActionBtn");
    btnFav->setToolTip("Избранное");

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

    // 4. Карточка устройства (как плашка на скриншоте 2 и 4)
    auto *devicesContainer = new QWidget(page);
    m_devicesListLayout = new QVBoxLayout(devicesContainer);
    m_devicesListLayout->setContentsMargins(0, 0, 0, 0);
    m_devicesListLayout->setSpacing(8);

    populateDeviceCards();
    layout->addWidget(devicesContainer);

    layout->addStretch();

    // 5. Блок "Устранение неисправностей" внизу (скриншот 2, 4)
    auto *hintLayout = new QVBoxLayout();
    hintLayout->setAlignment(Qt::AlignCenter);
    hintLayout->setSpacing(6);

    auto *troubleLink = new QLabel("Устранение неисправностей", page);
    troubleLink->setObjectName("troubleshootLink");
    troubleLink->setCursor(Qt::PointingHandCursor);
    hintLayout->addWidget(troubleLink, 0, Qt::AlignCenter);

    auto *troubleHint = new QLabel("Пожалуйста, убедитесь, что получатель находится в той же Wi-Fi сети, что и отправитель.", page);
    troubleHint->setObjectName("troubleshootHint");
    hintLayout->addWidget(troubleHint, 0, Qt::AlignCenter);

    layout->addLayout(hintLayout);

    updateSelectionVisibility(false);

    return page;
}

void MainWindow::populateDeviceCards()
{
    // Очищаем
    QLayoutItem *item;
    while ((item = m_devicesListLayout->takeAt(0)) != nullptr) {
        delete item->widget();
        delete item;
    }

    for (const auto &dev : m_devices) {
        auto *card = new QFrame(this);
        card->setProperty("class", "deviceBannerCard");
        card->setCursor(Qt::PointingHandCursor);
        card->setFixedHeight(72);

        auto *hLayout = new QHBoxLayout(card);
        hLayout->setContentsMargins(18, 12, 18, 12);
        hLayout->setSpacing(14);

        // Иконка устройства (смартфон / ПК) как на скриншотах 2, 4
        auto *devIcon = new QLabel(card);
        QString devIconPath = (dev.deviceType == "Android" || dev.deviceType == "iOS") ? ":/resources/icons/phone.svg" : ":/resources/icons/laptop.svg";
        devIcon->setPixmap(QIcon(devIconPath).pixmap(24, 24));
        hLayout->addWidget(devIcon);

        auto *devInfo = new QVBoxLayout();
        devInfo->setSpacing(2);
        auto *name = new QLabel(dev.alias, card);
        name->setStyleSheet("font-weight: 600; font-size: 14px; color: #FFFFFF;");
        auto *ip = new QLabel(dev.ip, card);
        ip->setStyleSheet("font-size: 12px; color: #7B8A85;");
        devInfo->addWidget(name);
        devInfo->addWidget(ip);
        hLayout->addLayout(devInfo, 1);

        auto *sendHint = new QLabel("Отправить", card);
        sendHint->setStyleSheet("color: #74D4C0; font-weight: 600; font-size: 12.5px;");
        hLayout->addWidget(sendHint);

        // Клик по устройству инициирует отправку
        connect(card, &QFrame::customContextMenuRequested, this, [](){});
        // Добавляем клик
        m_devicesListLayout->addWidget(card);
    }
}

void MainWindow::updateSelectionVisibility(bool animated)
{
    bool hasItems = !m_selectedPayload.empty();

    if (hasItems) {
        m_selectionCountLabel->setText(QString("Файлов: %1").arg(m_selectedPayload.size()));
        m_selectionSizeLabel->setText(QString("Размер: %1").arg(m_selectedPayload[0].sizeStr));

        // Выбираем правильную векторную иконку в зависимости от типа полезной нагрузки
        QString iconRes = ":/resources/icons/file.svg";
        if (m_selectedPayload[0].type == PayloadType::Folder) iconRes = ":/resources/icons/folder.svg";
        else if (m_selectedPayload[0].type == PayloadType::Text || m_selectedPayload[0].type == PayloadType::Clipboard) iconRes = ":/resources/icons/text.svg";
        else if (m_selectedPayload[0].type == PayloadType::Media || m_selectedPayload[0].name.endsWith(".png", Qt::CaseInsensitive) || m_selectedPayload[0].name.endsWith(".jpg", Qt::CaseInsensitive)) iconRes = ":/resources/icons/image.svg";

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

    connect(animHide, &QPropertyAnimation::finished, this, [this, toHide, toShow, animHide]() {
        toHide->setVisible(false);
        toHide->setGraphicsEffect(nullptr);

        toShow->setVisible(true);
        auto *opacityShow = new QGraphicsOpacityEffect(toShow);
        toShow->setGraphicsEffect(opacityShow);

        auto *animShow = new QPropertyAnimation(opacityShow, "opacity", this);
        animShow->setDuration(160);
        animShow->setStartValue(0.0);
        animShow->setEndValue(1.0);
        animShow->setEasingCurve(QEasingCurve::OutCubic);

        connect(animShow, &QPropertyAnimation::finished, this, [toShow, animShow]() {
            toShow->setGraphicsEffect(nullptr);
            animShow->deleteLater();
        });
        animShow->start();
        animHide->deleteLater();
    });

    animHide->start();
}

void MainWindow::onSelectFile()
{
    QString file = QFileDialog::getOpenFileName(this, "Выбрать файл для передачи");
    if (!file.isEmpty()) {
        QFileInfo info(file);
        m_selectedPayload.clear();
        m_selectedPayload.push_back({
            "id_1",
            info.fileName(),
            QString::number(info.size() / 1024.0, 'f', 1) + " KB",
            PayloadType::File,
            ""
        });
        updateSelectionVisibility();
    }
}

void MainWindow::onSelectFolder()
{
    QString dir = QFileDialog::getExistingDirectory(this, "Выбрать папку");
    if (!dir.isEmpty()) {
        QFileInfo info(dir);
        m_selectedPayload.clear();
        m_selectedPayload.push_back({
            "id_dir",
            info.fileName(),
            "Папка",
            PayloadType::Folder,
            ""
        });
        updateSelectionVisibility();
    }
}

void MainWindow::onSelectText()
{
    // Открываем модальное окно точь-в-точь как на Скриншоте 5
    MessageInputDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted) {
        QString text = dlg.getMessageText();
        if (!text.isEmpty()) {
            m_selectedPayload.clear();
            m_selectedPayload.push_back({
                "id_text",
                "Текстовое сообщение",
                QString::number(text.toUtf8().size()) + " байт",
                PayloadType::Text,
                text
            });
            updateSelectionVisibility();
        }
    }
}

void MainWindow::onSelectPaste()
{
    const QClipboard *clipboard = QGuiApplication::clipboard();
    QString text = clipboard->text();
    if (!text.isEmpty()) {
        m_selectedPayload.clear();
        m_selectedPayload.push_back({
            "id_clip",
            "Буфер обмена",
            QString::number(text.toUtf8().size()) + " байт",
            PayloadType::Clipboard,
            text
        });
        updateSelectionVisibility();
    } else {
        QMessageBox::information(this, "Буфер обмена", "Буфер обмена пуст.");
    }
}

void MainWindow::onClearSelection()
{
    m_selectedPayload.clear();
    updateSelectionVisibility();
}

void MainWindow::onDeviceClicked(const QString &)
{
}

void MainWindow::onRefreshDevices()
{
    populateDeviceCards();
}

// ----------------- ЭКРАН: НАСТРОЙКИ (Скриншоты 6, 7) -----------------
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

    // Функция-хелпер для строки настройки: левый текст, правый контрол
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
    cgLayout->addWidget(createRow("Сворачивать в системный трей/строку меню при закрытии", swTray, cardGeneral));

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

    auto *swQuickSave = new ToggleSwitch(false, cardReceive);
    crLayout->addWidget(createRow("Быстрое сохранение", swQuickSave, cardReceive));

    auto *swQuickFav = new ToggleSwitch(false, cardReceive);
    crLayout->addWidget(createRow("Быстрое сохранение для \"Избранных\"", swQuickFav, cardReceive));

    auto *swPin = new ToggleSwitch(false, cardReceive);
    crLayout->addWidget(createRow("Требовать PIN-код", swPin, cardReceive));

    auto *btnSavePath = new QPushButton("(Загрузки)", cardReceive);
    btnSavePath->setProperty("class", "settingButton");
    crLayout->addWidget(createRow("Сохранять в папку", btnSavePath, cardReceive));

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

    auto *btnStopServer = new QPushButton("■", serverControls);
    btnStopServer->setProperty("class", "iconActionBtn");
    btnStopServer->setStyleSheet("color: #F8B368; font-size: 14px; font-weight: bold;");
    btnStopServer->setFixedSize(36, 36);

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
