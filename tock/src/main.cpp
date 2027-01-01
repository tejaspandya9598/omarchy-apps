// tock — a countdown timer and stopwatch. `tock` opens it full screen and
// `tock --drop` shows or hides it as a drop-down (`--open` only shows it). Each
// talks to the Tock that's already running, if there is one.

#include <QGuiApplication>
#include <QIcon>
#include <QProcess>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#include "backend.h"
#include "idleinhibitor.h"
#include "session.h"
#include "tasklist.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    const QByteArray option = argc > 1 ? argv[1] : "";
    const QByteArray command = option == "--drop" ? "drop" : option == "--open" ? "open" : "full";
    // A run that only takes a screenshot stays out of the real one's way.
    const bool alone = qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT");
    if (!alone && Session::send(Session::defaultDirectory(), command))
        return 0;

    QGuiApplication app(argc, argv);
    app.setApplicationName("tock");
    app.setApplicationVersion("0.1.0");

    // Matches the window to tock.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("tock");
    app.setWindowIcon(QIcon::fromTheme("tock", QIcon(":/tock.svg")));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    // Declared before the backend, so it outlives it and sees the last release.
    ScreenSaverInhibitor inhibitor;
    Backend backend(nullptr, {}, &inhibitor);
    TaskList tasks(TaskList::defaultPath());

    Session session(backend, Session::defaultDirectory());
    // Another Tock can have started since the check above.
    if (!alone && !session.listen() && Session::send(Session::defaultDirectory(), command))
        return 0;
    session.handle(command);
    // Hiding the window leaves the timer running; quitting is its own step.
    app.setQuitOnLastWindowClosed(false);
    QObject::connect(&session, &Session::quitRequested, &app, &QCoreApplication::quit);
    QObject::connect(&session, &Session::finishedWhileHidden, &app, [] {
        QProcess::startDetached("omarchy-notification-send",
                                {"--app-name", "Tock", "-i", "tock", Session::tr("Time's up"), "--exec", "tock", "--open"});
    });

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("tasks", &tasks);
    engine.rootContext()->setContextProperty("session", &session);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
