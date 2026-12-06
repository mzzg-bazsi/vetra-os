// Vetra shell: the only program on screen. Draws the home screen and settings, and shows
// CarPlay / Android Auto video relayed by the phone engines.
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>
#include <QTouchEvent>

#include "Bluetooth.h"
#include "EngineServer.h"
#include "Media.h"
#include "Settings.h"
#include "SystemControl.h"
#include "vetra_protocol.h"

namespace {
// Wakes a sleeping screen; the touch that woke it is not passed on.
class ActivityFilter : public QObject {
public:
    explicit ActivityFilter(DisplayControl *display) : m_display(display) {}
    bool eventFilter(QObject *obj, QEvent *e) override {
        switch (e->type()) {
        case QEvent::TouchBegin:
        case QEvent::MouseButtonPress:
            if (m_display->userActivity()) {
                m_swallow = true;
                return true;
            }
            m_swallow = false;
            break;
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
        case QEvent::MouseMove:
        case QEvent::MouseButtonRelease:
            if (m_swallow) return true;
            break;
        default:
            break;
        }
        return QObject::eventFilter(obj, e);
    }
private:
    DisplayControl *m_display;
    bool m_swallow = false;
};
}

int main(int argc, char *argv[]) {
    QCoreApplication::setOrganizationName("vetra");
    QCoreApplication::setApplicationName("vetra");
    // The 7" panels are touch-only; never show a mouse cursor.
    qputenv("QT_QPA_EGLFS_HIDECURSOR", "1");
    qputenv("QT_IM_MODULE", "qtvirtualkeyboard");

    QGuiApplication app(argc, argv);
    media::init(&argc, &argv);

    auto *settings = new Settings(&app);
    auto *server = new EngineServer(settings, &app);
    auto *audio = new AudioControl(settings, &app);
    auto *display = new DisplayControl(settings, &app);
    auto *wifi = new WifiControl(&app);
    auto *system = new SystemControl(&app);
    auto *bluetooth = new Bluetooth(&app);

    qmlRegisterSingletonInstance("Vetra.System", 1, 0, "Settings", settings);
    qmlRegisterSingletonInstance("Vetra.System", 1, 0, "Engines", server);
    qmlRegisterSingletonInstance("Vetra.System", 1, 0, "Display", display);
    qmlRegisterSingletonInstance("Vetra.System", 1, 0, "Audio", audio);
    qmlRegisterSingletonInstance("Vetra.System", 1, 0, "Wifi", wifi);
    qmlRegisterSingletonInstance("Vetra.System", 1, 0, "SystemInfo", system);
    qmlRegisterSingletonInstance("Vetra.System", 1, 0, "Bluetooth", bluetooth);
    qmlRegisterUncreatableType<Engine>("Vetra.System", 1, 0, "Engine", "provided by Engines");

    app.installEventFilter(new ActivityFilter(display));

    const QString socketPath = qEnvironmentVariable("VETRA_SOCKET", vetra::proto::kSocketPath);
    server->listen(socketPath);
    server->setScreenSize(app.primaryScreen()->size());
    audio->applyAll();

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Vetra", "Main");

    // Dev aid: VETRA_SCREENSHOT=/path.png[,screen] saves one frame after start-up and exits.
    if (const QString shot = qEnvironmentVariable("VETRA_SCREENSHOT"); !shot.isEmpty()) {
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
        const QString screen = shot.section(',', 1, 1);
        if (win && !screen.isEmpty()) {
            const QStringList parts = screen.split(':');   // e.g. settings:network
            win->setProperty("settingsPage", parts.value(1));
            win->setProperty("screen", parts.value(0));
        }
        QTimer::singleShot(2500, &app, [win, shot] {
            if (win) win->grabWindow().save(shot.section(',', 0, 0));
            QCoreApplication::quit();
        });
    }
    return app.exec();
}
