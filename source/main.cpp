#include <QEvent>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QKeyEvent>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QStringList>
#include <QWindow>

#ifdef Q_OS_WIN
#include <QAction>
#include <QApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMenu>
#include <QSystemTrayIcon>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "appcontroller.h"
#include "universalimageprovider.h"

class AndroidBackKeyFilter : public QObject {
  public:
    explicit AndroidBackKeyFilter(AppController *controller, QObject *parent = nullptr)
        : QObject(parent), m_controller(controller) {}

  protected:
    bool eventFilter(QObject *watched, QEvent *event) override {
        if (m_controller && (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease)) {
            auto *ke = static_cast<QKeyEvent *>(event);
            if (ke->key() == Qt::Key_Back) {
                if (m_controller->androidCanGoBack()) {
                    if (event->type() == QEvent::KeyRelease) {
                        m_controller->triggerAndroidBack();
                    }
                    ke->accept();
                    return true;
                }
            }
        }
        return QObject::eventFilter(watched, event);
    }

  private:
    AppController *m_controller = nullptr;
};

int main(int argc, char *argv[]) {
#ifdef Q_OS_WIN
    const QString singleInstanceKey = QStringLiteral("WinDrop_SingleInstance_IPC");
    HANDLE instanceMutex = CreateMutexW(nullptr, FALSE, L"Local\\WinDrop_SingleInstance_Mutex");
    if (instanceMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        // Разрешаем уже запущенному окну WinDrop выйти на передний план и отправляем команду активации
        AllowSetForegroundWindow(ASFW_ANY);
        QLocalSocket socket;
        socket.connectToServer(singleInstanceKey, QIODevice::WriteOnly);
        if (socket.waitForConnected(400)) {
            socket.write("ACTIVATE\n");
            socket.flush();
            socket.waitForBytesWritten(300);
            socket.disconnectFromServer();
        }
        CloseHandle(instanceMutex);
        return 0;
    }

    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
#else
    QGuiApplication app(argc, argv);
#endif
    app.setApplicationName(QStringLiteral("WinDrop"));
    app.setOrganizationName(QStringLiteral("WinDrop"));
    const QIcon appIcon(QStringLiteral(":/resources/icons/windrop_logo.svg"));
    app.setWindowIcon(appIcon);

    QQuickStyle::setStyle(QStringLiteral("Basic"));

    int fontId = QFontDatabase::addApplicationFont(QStringLiteral(":/resources/fonts/Inter.ttf"));
    if (fontId != -1) {
        const QStringList fontFamilies = QFontDatabase::applicationFontFamilies(fontId);
        if (!fontFamilies.isEmpty()) {
            QFont defaultFont(fontFamilies.first(), 10);
            defaultFont.setStyleStrategy(QFont::PreferAntialias);
            QGuiApplication::setFont(defaultFont);
        }
    }

    AppController controller;
    AndroidBackKeyFilter backFilter(&controller);
    app.installEventFilter(&backFilter);

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("preview"), new UniversalImageProvider());
    engine.rootContext()->setContextProperty(QStringLiteral("appController"), &controller);

    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app, []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);

#ifdef Q_OS_ANDROID
    const bool useMobileUi = true;
#else
    const bool useMobileUi = app.arguments().contains(QStringLiteral("--mobile"));
#endif

    engine.loadFromModule(QStringLiteral("WinDrop"),
                          useMobileUi ? QStringLiteral("MobileMain") : QStringLiteral("Main"));

#ifdef Q_OS_WIN
    auto restoreWindow = [&engine]() {
        if (engine.rootObjects().isEmpty())
            return;
        if (auto *win = qobject_cast<QWindow *>(engine.rootObjects().first())) {
            win->show();
            win->setWindowStates(win->windowStates() & ~Qt::WindowMinimized);
            win->raise();
            win->requestActivate();
        }
    };

    QLocalServer singleInstanceServer;
    QLocalServer::removeServer(singleInstanceKey);
    if (singleInstanceServer.listen(singleInstanceKey)) {
        QObject::connect(&singleInstanceServer, &QLocalServer::newConnection, &app,
                         [&singleInstanceServer, restoreWindow]() {
                             while (QLocalSocket *client = singleInstanceServer.nextPendingConnection()) {
                                 QObject::connect(client, &QLocalSocket::readyRead, client, [client, restoreWindow]() {
                                     client->readAll();
                                     restoreWindow();
                                     client->disconnectFromServer();
                                 });
                                 QObject::connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
                             }
                         });
    }

    QSystemTrayIcon *trayIcon = nullptr;
    if (!useMobileUi && QSystemTrayIcon::isSystemTrayAvailable()) {
        trayIcon = new QSystemTrayIcon(appIcon, &app);
        trayIcon->setToolTip(QStringLiteral("WinDrop — P2P мессенджер"));

        auto *trayMenu = new QMenu();
        auto *openAction = trayMenu->addAction(QStringLiteral("Открыть WinDrop"));
        trayMenu->addSeparator();
        auto *quitAction = trayMenu->addAction(QStringLiteral("Выход"));

        QObject::connect(openAction, &QAction::triggered, &app, restoreWindow);
        QObject::connect(quitAction, &QAction::triggered, &app, [&app, trayIcon]() {
            trayIcon->hide();
            app.quit();
        });
        QObject::connect(trayIcon, &QSystemTrayIcon::activated, &app,
                         [restoreWindow](QSystemTrayIcon::ActivationReason reason) {
                             if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
                                 restoreWindow();
                             }
                         });
        QObject::connect(trayIcon, &QSystemTrayIcon::messageClicked, &app, restoreWindow);

        QObject::connect(&controller, &AppController::trayNotificationRequested, &app,
                         [&engine, trayIcon](const QString &title, const QString &message) {
                             bool isFocused = false;
                             if (!engine.rootObjects().isEmpty()) {
                                 if (auto *win = qobject_cast<QWindow *>(engine.rootObjects().first())) {
                                     isFocused = win->isVisible() && win->isActive();
                                 }
                             }
                             if (!isFocused) {
                                 trayIcon->showMessage(title, message, QSystemTrayIcon::Information, 4000);
                             }
                         });

        QObject::connect(&controller, &AppController::quitRequested, &app, [&app, trayIcon]() {
            trayIcon->hide();
            app.quit();
        });

        trayIcon->setContextMenu(trayMenu);
        trayIcon->show();
    } else {
        app.setQuitOnLastWindowClosed(true);
        QObject::connect(&controller, &AppController::quitRequested, &app, &QCoreApplication::quit);
    }
#else
    QObject::connect(&controller, &AppController::quitRequested, &app, &QCoreApplication::quit);
#endif

    const int exitCode = app.exec();
#ifdef Q_OS_WIN
    singleInstanceServer.close();
    if (instanceMutex) {
        CloseHandle(instanceMutex);
    }
#endif
    return exitCode;
}
