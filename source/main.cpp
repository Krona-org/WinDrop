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

#include "appcontroller.h"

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
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("WinDrop"));
    app.setOrganizationName(QStringLiteral("WinDrop"));
    app.setWindowIcon(QIcon(QStringLiteral(":/resources/icons/windrop_logo.svg")));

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
    engine.rootContext()->setContextProperty(QStringLiteral("appController"), &controller);

    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed,
        &app, []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);

#ifdef Q_OS_ANDROID
    const bool useMobileUi = true;
#else
    const bool useMobileUi = app.arguments().contains(QStringLiteral("--mobile"));
#endif

    engine.loadFromModule(
        QStringLiteral("WinDrop"),
        useMobileUi ? QStringLiteral("MobileMain") : QStringLiteral("Main"));

    return app.exec();
}
