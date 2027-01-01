#include <QDBusConnection>
#include <QDir>
#include <QFile>
#include <QJSEngine>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "idleinhibitor.h"
#include "session.h"
#include "tasklist.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QByteArray read(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// QTest::keyClicks takes only a widget.
void typeText(QWindow *window, const char *text) {
    for (; *text; ++text)
        QTest::keyClick(window, *text);
}

// Each task's text, with a tick in front of the done ones.
QStringList texts(const TaskList &tasks) {
    QStringList found;
    for (int row = 0; row < tasks.rowCount(); ++row) {
        const QModelIndex index = tasks.index(row);
        found << (index.data(TaskList::DoneRole).toBool() ? "x " : "") + index.data(TaskList::TextRole).toString();
    }
    return found;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

// A backend on a clock the test moves by hand, so time is exact.
struct Timed {
    qint64 now = 0;
    Backend backend{nullptr, [this] { return now; }};
    void type(const QList<int> &digits) {
        for (int d : digits)
            backend.typeDigit(d);
    }
    void at(qint64 ms) {
        now = ms;
        backend.tick();
    }
};

// Records what the backend asked for, in order.
struct FakeInhibitor : IdleInhibitor {
    QList<bool> calls;
    void setInhibited(bool on) override { calls << on; }
    // "none" before any call, so a missing call fails cleanly.
    QString last() const { return calls.isEmpty() ? "none" : calls.last() ? "on" : "off"; }
};

// A stand-in for Omarchy's idle service, on its own bus connection so it can
// vanish and come back like a restarted service, under a name of its own.
class FakeScreenSaver : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.ScreenSaver")

public:
    int inhibits = 0;
    int uninhibits = 0;

public slots:
    uint Inhibit(const QString &, const QString &) { return uint(++inhibits); }
    void UnInhibit(uint) { ++uninhibits; }
};

// One name per test, so a test that fails early cannot hold the next one's.
QString fakeServiceName(const QString &test) {
    return QString("org.omarchy.TockTest.p%1.%2").arg(QCoreApplication::applicationPid()).arg(test);
}

// Puts a FakeScreenSaver on the bus under the given name, on a fresh
// connection; returns the connection's name so the test can drop it.
QString startFakeService(FakeScreenSaver *fake, const QString &connectionName, const QString &service) {
    // A test that failed early may have left its connection behind.
    QDBusConnection::disconnectFromBus(connectionName);
    auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, connectionName);
    if (!bus.isConnected())
        return {};
    bus.registerObject("/org/freedesktop/ScreenSaver", fake, QDBusConnection::ExportAllSlots);
    if (!bus.registerService(service))
        return {};
    return connectionName;
}

// A backend and its session on clocks the test moves by hand, in a directory
// of its own.
struct Hosted {
    QTemporaryDir dir;
    FakeInhibitor inhibitor;
    qint64 now = 0;
    qint64 wall = 1'000'000;
    Backend backend{nullptr, [this] { return now; }, &inhibitor};
    Session session{backend, dir.path(), [this] { return wall; }};

    void pass(qint64 ms) {
        now += ms;
        wall += ms;
        backend.tick();
    }
    void start(int minutes) {
        if (minutes)
            backend.adjustMinutes(minutes);
        backend.toggle();
    }
    QJsonObject status() const { return QJsonDocument::fromJson(read(dir.filePath("tock.json"))).object(); }
    bool hasStatus() const { return QFile::exists(dir.filePath("tock.json")); }
};

class TockTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void typingFillsFromTheRight() {
        Timed t;
        QCOMPARE(t.backend.digits(), QString("000000"));
        t.type({5, 0, 0, 0});
        QCOMPARE(t.backend.digits(), QString("005000"));
        t.type({1, 2});
        QCOMPARE(t.backend.digits(), QString("500012"));
        t.type({3});
        QCOMPARE(t.backend.digits(), QString("500012"));
        t.backend.backspace();
        QCOMPARE(t.backend.digits(), QString("050001"));
    }

    void leadingZeroIgnored() {
        Timed t;
        t.type({0, 5});
        QCOMPARE(t.backend.digits(), QString("000005"));
    }

    void adjustClampsAtBothEnds() {
        Timed t;
        t.backend.adjustMinutes(-5);
        QCOMPARE(t.backend.digits(), QString("000000"));
        t.backend.adjustMinutes(5);
        QCOMPARE(t.backend.digits(), QString("000500"));
        t.backend.reset();
        t.type({9, 9, 5, 9, 5, 9});
        t.backend.adjustMinutes(5);
        QCOMPARE(t.backend.digits(), QString("995959"));
    }

    void typedOverflowIsNormalisedOnStart() {
        Timed t;
        t.type({9, 0});
        t.backend.toggle();
        QCOMPARE(t.backend.digits(), QString("000130"));
        QCOMPARE(t.backend.state(), Backend::Running);
        QVERIFY(!t.backend.countingUp());
    }

    void countdownTicksAndStopsAtZero() {
        Timed t;
        t.type({1, 0});
        t.backend.toggle();
        t.at(1);
        QCOMPARE(t.backend.digits(), QString("000010"));
        t.at(9001);
        QCOMPARE(t.backend.digits(), QString("000001"));
        t.at(10000);
        QCOMPARE(t.backend.digits(), QString("000000"));
        QCOMPARE(t.backend.state(), Backend::Stopped);
    }

    void countdownDoesNotDriftWithLateTicks() {
        Timed t;
        t.type({5, 0, 0, 0});
        t.backend.toggle();
        t.at(1500000);
        QCOMPARE(t.backend.digits(), QString("002500"));
    }

    void pauseFreezesAndResumes() {
        Timed t;
        t.type({1, 0, 0});
        t.backend.toggle();
        t.at(10000);
        t.backend.toggle();
        QCOMPARE(t.backend.state(), Backend::Paused);
        QVERIFY(t.backend.paused());
        t.at(60000);
        QCOMPARE(t.backend.digits(), QString("000050"));
        t.backend.toggle();
        QCOMPARE(t.backend.state(), Backend::Running);
        t.at(70000);
        QCOMPARE(t.backend.digits(), QString("000040"));
    }

    void stopwatchCountsUpFromZero() {
        Timed t;
        t.backend.toggle();
        QVERIFY(t.backend.countingUp());
        QCOMPARE(t.backend.state(), Backend::Running);
        t.at(3723000);
        QCOMPARE(t.backend.digits(), QString("010203"));
    }

    void stopwatchCapsAtMaximum() {
        Timed t;
        t.backend.toggle();
        t.at(360000000);
        QCOMPARE(t.backend.digits(), QString("995959"));
        QCOMPARE(t.backend.state(), Backend::Paused);
    }

    void entryIgnoredWhileCounting() {
        Timed t;
        t.type({1, 0});
        t.backend.toggle();
        t.type({7});
        t.backend.backspace();
        t.backend.adjustMinutes(5);
        QCOMPARE(t.backend.digits(), QString("000010"));
    }

    void resetReturnsToZero() {
        Timed t;
        t.backend.toggle();
        t.at(5000);
        t.backend.reset();
        QCOMPARE(t.backend.digits(), QString("000000"));
        QCOMPARE(t.backend.state(), Backend::Stopped);
        QVERIFY(!t.backend.countingUp());
    }

    void inhibitOnlyWhileRunning() {
        qint64 now = 0;
        FakeInhibitor inhibitor;
        Backend backend(nullptr, [&] { return now; }, &inhibitor);
        backend.typeDigit(5);
        backend.toggle();
        QCOMPARE(inhibitor.last(), QString("on"));
        backend.toggle();
        QCOMPARE(inhibitor.last(), QString("off"));
        backend.toggle();
        QCOMPARE(inhibitor.last(), QString("on"));
        backend.reset();
        QCOMPARE(inhibitor.last(), QString("off"));
    }

    void inhibitReleasedAtZero() {
        qint64 now = 0;
        FakeInhibitor inhibitor;
        Backend backend(nullptr, [&] { return now; }, &inhibitor);
        backend.typeDigit(5);
        backend.toggle();
        now = 5000;
        backend.tick();
        QCOMPARE(backend.state(), Backend::Stopped);
        QCOMPARE(inhibitor.last(), QString("off"));
    }

    void inhibitReleasedOnDestruction() {
        FakeInhibitor inhibitor;
        auto *backend = new Backend(nullptr, {}, &inhibitor);
        backend->toggle();
        QCOMPARE(inhibitor.last(), QString("on"));
        delete backend;
        QCOMPARE(inhibitor.last(), QString("off"));
    }

    void inhibitTakenAgainAfterServiceRestart() {
        FakeScreenSaver first;
        QVERIFY(!startFakeService(&first, "fake-first", fakeServiceName("restart")).isEmpty());
        ScreenSaverInhibitor inhibitor(nullptr, fakeServiceName("restart"));
        inhibitor.setInhibited(true);
        QTRY_COMPARE(first.inhibits, 1);

        // The idle service restarts and forgets every inhibit it held.
        QDBusConnection::disconnectFromBus("fake-first");
        FakeScreenSaver second;
        QVERIFY(!startFakeService(&second, "fake-second", fakeServiceName("restart")).isEmpty());
        QTRY_COMPARE(second.inhibits, 1);
        QDBusConnection::disconnectFromBus("fake-second");
    }

    void inhibitTakenOnceServiceAppears() {
        ScreenSaverInhibitor inhibitor(nullptr, fakeServiceName("late"));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression("can't keep the screen awake"));
        inhibitor.setInhibited(true);
        // No service yet: the call fails. Let that reply arrive first.
        QTest::qWait(300);

        FakeScreenSaver fake;
        QVERIFY(!startFakeService(&fake, "fake-late", fakeServiceName("late")).isEmpty());
        QTRY_COMPARE(fake.inhibits, 1);
        QDBusConnection::disconnectFromBus("fake-late");
    }

    void tasksStartEmptyWithoutAFile() {
        QTemporaryDir dir;
        TaskList tasks(dir.filePath("tock/tasks.json"));
        QCOMPARE(tasks.count(), 0);
        QVERIFY(!tasks.readError());
        QVERIFY(!QFile::exists(dir.filePath("tock/tasks.json")));
    }

    void tasksAddedTrimmedAndBlankIgnored() {
        QTemporaryDir dir;
        TaskList tasks(dir.filePath("tasks.json"));
        tasks.add("  Read chapter 5 ");
        tasks.add("   ");
        tasks.add("Email supervisor");
        QCOMPARE(texts(tasks), QStringList({"Read chapter 5", "Email supervisor"}));
        QCOMPARE(tasks.count(), 2);
    }

    void tasksTickRenameAndRemove() {
        QTemporaryDir dir;
        TaskList tasks(dir.filePath("tasks.json"));
        tasks.add("Read");
        tasks.add("Write");
        tasks.add("Print");
        tasks.toggle(1);
        QCOMPARE(texts(tasks), QStringList({"Read", "x Write", "Print"}));
        tasks.toggle(1);
        QCOMPARE(texts(tasks), QStringList({"Read", "Write", "Print"}));

        tasks.rename(0, " Read chapter 5 ");
        tasks.rename(2, "  ");  // a blank name keeps the old one
        tasks.remove(1);
        tasks.remove(7);
        tasks.toggle(-1);
        QCOMPARE(texts(tasks), QStringList({"Read chapter 5", "Print"}));
    }

    void tasksSurviveARestart() {
        QTemporaryDir dir;
        const QString path = dir.filePath("tock/tasks.json");
        {
            TaskList tasks(path);
            tasks.add("Read");
            tasks.add("Write");
            tasks.rename(1, "Write up");
        }
        TaskList again(path);
        QCOMPARE(texts(again), QStringList({"Read", "Write up"}));
    }

    void tickedTasksAreGoneNextLaunch() {
        QTemporaryDir dir;
        const QString path = dir.filePath("tasks.json");
        {
            TaskList tasks(path);
            tasks.add("Read");
            tasks.add("Pay rent");
            tasks.add("Write");
            tasks.toggle(1);
            QCOMPARE(texts(tasks), QStringList({"Read", "x Pay rent", "Write"}));
        }
        TaskList again(path);
        QCOMPARE(texts(again), QStringList({"Read", "Write"}));
    }

    void unreadableTaskFileIsLeftAlone() {
        QTemporaryDir dir;
        const QString path = dir.filePath("tasks.json");
        QVERIFY(write(path, "not json {"));
        TaskList tasks(path);
        QVERIFY(tasks.readError());
        tasks.add("Read");
        QCOMPARE(texts(tasks), QStringList({"Read"}));
        QCOMPARE(read(path), QByteArray("not json {"));
    }

    void taskSaveFailureIsReported() {
        QTemporaryDir dir;
        // A file where the folder should be, so nothing can be saved there.
        QVERIFY(write(dir.filePath("tock"), ""));
        TaskList tasks(dir.filePath("tock/tasks.json"));
        QVERIFY(!tasks.saveError());
        tasks.add("Read");
        QVERIFY(tasks.saveError());
    }

    void taskPathFollowsTheEnvironment() {
        qputenv("TOCK_TASKS", "/somewhere/tasks.json");
        QCOMPARE(TaskList::defaultPath(), QString("/somewhere/tasks.json"));
        qunsetenv("TOCK_TASKS");
        QVERIFY(TaskList::defaultPath().endsWith("/tock/tasks.json"));
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend;
        TaskList tasks(dir.filePath("tasks.json"));
        Session session(backend, dir.path());
        session.handle("full");

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("tasks", &tasks);
        engine.rootContext()->setContextProperty("session", &session);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // Digits fill from the right, and Space starts the countdown.
        for (auto key : {Qt::Key_5, Qt::Key_0, Qt::Key_0, Qt::Key_0})
            QTest::keyClick(window, key);
        QCOMPARE(backend.digits(), QString("005000"));
        QTest::keyClick(window, Qt::Key_Space);
        QCOMPARE(backend.state(), Backend::Running);
        QVERIFY(!backend.countingUp());

        auto *help = window->findChild<QObject *>("help");
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());
        QVERIFY(window->isVisible());

        // ? closes it too, not only Escape.
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        QTest::keyClick(window, '?');
        QTRY_VERIFY(!help->property("visible").toBool());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }

    void windowAddsAndTicksTasks() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend;
        TaskList tasks(dir.filePath("tasks.json"));
        Session session(backend, dir.path());
        session.handle("full");

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("tasks", &tasks);
        engine.rootContext()->setContextProperty("session", &session);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        QQuickItem *grid = item(window->contentItem(), "taskGrid");
        QVERIFY(grid);

        // While typing a task, the timer's keys are text.
        QTest::keyClick(window, Qt::Key_T);
        QTRY_VERIFY(grid->property("editing").toBool());
        typeText(window, "Read 5 q");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(texts(tasks), QStringList({"Read 5 q"}));
        QCOMPARE(backend.digits(), QString("000000"));
        QCOMPARE(backend.state(), Backend::Stopped);
        QVERIFY(window->isVisible());
        QVERIFY(!grid->property("editing").toBool());
        QCOMPARE(grid->property("current").toInt(), -1);

        // Escape cancels a task being typed, without quitting.
        QTest::keyClick(window, Qt::Key_T);
        typeText(window, "Gone");
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(!grid->property("editing").toBool());
        QCOMPARE(tasks.count(), 1);
        QVERIFY(window->isVisible());

        QTest::keyClick(window, Qt::Key_T);
        typeText(window, "Write");
        QTest::keyClick(window, Qt::Key_Return);

        // Tab moves into the list, where Space ticks rather than starting the timer.
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(grid->property("current").toInt(), 0);
        QTest::keyClick(window, Qt::Key_Space);
        QCOMPARE(texts(tasks), QStringList({"x Read 5 q", "Write"}));
        QCOMPARE(backend.state(), Backend::Stopped);
        QTest::keyClick(window, Qt::Key_Right);
        QCOMPARE(grid->property("current").toInt(), 1);
        QTest::keyClick(window, Qt::Key_Right);
        QCOMPARE(grid->property("current").toInt(), 1);
        QTest::keyClick(window, Qt::Key_Down);
        QCOMPARE(grid->property("current").toInt(), 1);
        QCOMPARE(backend.digits(), QString("000000"));

        // E renames the highlighted task, starting from its text.
        QTest::keyClick(window, Qt::Key_E);
        QTRY_VERIFY(grid->property("editing").toBool());
        typeText(window, " up");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(texts(tasks), QStringList({"x Read 5 q", "Write up"}));
        QCOMPARE(grid->property("current").toInt(), 1);

        QTest::keyClick(window, Qt::Key_Left);
        QTest::keyClick(window, Qt::Key_Delete);
        QCOMPARE(texts(tasks), QStringList({"Write up"}));
        QCOMPARE(grid->property("current").toInt(), 0);

        // Escape leaves the list rather than quitting, and the timer keys work again.
        QTest::keyClick(window, Qt::Key_Escape);
        QCOMPARE(grid->property("current").toInt(), -1);
        QVERIFY(window->isVisible());
        QTest::keyClick(window, Qt::Key_5);
        QCOMPARE(backend.digits(), QString("000005"));

        // A click ticks a task.
        QQuickItem *task = item(window->contentItem(), "task0");
        QVERIFY(task);
        // The grid lays itself out on the next frame.
        QTRY_VERIFY(grid->height() > 0);
        QTest::mouseClick(window, Qt::LeftButton, {}, task->mapToScene(QPointF(task->width() / 2, task->height() / 2)).toPoint());
        QCOMPARE(texts(tasks), QStringList({"x Write up"}));

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }

    void dropCommandShowsAndHides() {
        Hosted tock;
        tock.start(5);
        tock.session.handle("drop");
        QVERIFY(tock.session.shown() && tock.session.dropDown());
        tock.session.handle("drop");
        QVERIFY(!tock.session.shown());
        QCOMPARE(tock.backend.state(), Backend::Running);
        // The launcher goes full screen from either, and the hotkey hides that too.
        tock.session.handle("full");
        QVERIFY(tock.session.shown() && !tock.session.dropDown());
        tock.session.handle("drop");
        QVERIFY(!tock.session.shown());
        tock.session.handle("nonsense");
        QVERIFY(!tock.session.shown());
    }

    void openCommandNeverHides() {
        // What the notification runs: Tock may have been opened since.
        Hosted tock;
        tock.session.handle("open");
        QVERIFY(tock.session.dropDown());
        tock.session.handle("open");
        QVERIFY(tock.session.dropDown());
        tock.session.handle("full");
        tock.session.handle("open");
        QVERIFY(tock.session.shown() && !tock.session.dropDown());
    }

    void launcherBringsAFullScreenTockHere() {
        // It can be on another workspace; showing it again brings it to this one.
        Hosted tock;
        tock.session.handle("full");
        QSignalSpy shown(&tock.session, &Session::viewChanged);
        tock.session.handle("full");
        QCOMPARE(shown.count(), 1);
    }

    void hidingWithNothingGoingOnQuits() {
        Hosted tock;
        QSignalSpy quits(&tock.session, &Session::quitRequested);
        tock.session.handle("drop");
        tock.session.hide();
        QCOMPARE(quits.count(), 1);
    }

    void hidingKeepsWhatWouldBeLost() {
        Hosted tock;
        QSignalSpy quits(&tock.session, &Session::quitRequested);
        tock.session.handle("drop");
        tock.session.setProperty("typing", true);
        tock.session.hide();
        QVERIFY(!tock.session.shown());
        tock.session.handle("drop");
        tock.session.setProperty("typing", false);
        tock.backend.typeDigit(5); // typed, not started
        tock.session.hide();
        QVERIFY(!tock.session.shown());
        QVERIFY(!tock.hasStatus());
        QCOMPARE(quits.count(), 0);
    }

    void barIsToldTheTimeOnlyWhileHidden() {
        Hosted tock;
        tock.session.handle("drop");
        tock.start(5);
        tock.pass(1500);
        QVERIFY(!tock.hasStatus());
        tock.session.hide();
        QCOMPARE(tock.status(), QJsonObject({{"pid", QCoreApplication::applicationPid()}, {"state", "running"},
                                             {"countingUp", false}, {"zeroAt", 1'000'000 + 300'000}}));
        tock.session.handle("drop");
        QVERIFY(!tock.hasStatus());
    }

    void barIsToldAboutPausingAndCountingUp() {
        Hosted tock;
        tock.start(0);
        tock.session.handle("drop");
        tock.session.hide();
        tock.pass(61'250);
        QCOMPARE(tock.status().value("countingUp").toBool(), true);
        QCOMPARE(tock.status().value("zeroAt").toInteger(), 1'000'000);
        tock.backend.toggle();
        QCOMPARE(tock.status(), QJsonObject({{"pid", QCoreApplication::applicationPid()}, {"state", "paused"},
                                             {"countingUp", true}, {"ms", 61'250}}));
        tock.backend.reset();
        QVERIFY(!tock.hasStatus());
    }

    void barFollowsAfterSuspend() {
        // The timer's clock stands still in suspend and the wall clock doesn't.
        Hosted tock;
        tock.start(5);
        tock.session.handle("drop");
        tock.session.hide();
        tock.wall += 3'600'000;
        tock.pass(1000);
        QCOMPARE(tock.status().value("zeroAt").toInteger(), 1'000'000 + 3'600'000 + 300'000);
    }

    void barFileIsNotRewrittenEverySecond() {
        Hosted tock;
        tock.start(5);
        tock.session.handle("drop");
        tock.session.hide();
        QVERIFY(QFile::remove(tock.dir.filePath("tock.json")));
        for (int i = 0; i < 5; ++i)
            tock.pass(1003);
        QVERIFY(!tock.hasStatus());
    }

    void countdownEndingWhileHiddenIsAnnounced() {
        Hosted tock;
        QSignalSpy announced(&tock.session, &Session::finishedWhileHidden);
        tock.start(5);
        tock.session.handle("drop");
        tock.session.hide();
        tock.pass(300'000);
        QCOMPARE(announced.count(), 1);
        QCOMPARE(tock.status().value("state").toString(), QString("finished"));
        // Opening it is seeing it.
        tock.session.handle("drop");
        QVERIFY(!tock.hasStatus());
    }

    void countdownEndingOnScreenIsSilent() {
        Hosted tock;
        QSignalSpy announced(&tock.session, &Session::finishedWhileHidden);
        tock.session.handle("drop");
        tock.start(5);
        tock.pass(300'000);
        QCOMPARE(announced.count(), 0);
    }

    void screenStaysAwakeOnlyWhileShown() {
        Hosted tock;
        tock.session.handle("drop");
        tock.start(5);
        QCOMPARE(tock.inhibitor.last(), QString("on"));
        tock.session.hide();
        QCOMPARE(tock.inhibitor.last(), QString("off"));
        tock.backend.toggle();
        tock.backend.toggle();
        QCOMPARE(tock.inhibitor.last(), QString("off"));
        tock.session.handle("drop");
        QCOMPARE(tock.inhibitor.last(), QString("on"));
    }

    void barFileGoesWithTock() {
        QTemporaryDir dir;
        {
            Backend backend;
            Session session(backend, dir.path());
            backend.toggle();
            session.handle("drop");
            session.hide();
            QVERIFY(QFile::exists(dir.filePath("tock.json")));
        }
        QVERIFY(!QFile::exists(dir.filePath("tock.json")));
    }

    void secondTockHandsOverItsCommand() {
        Hosted tock;
        QVERIFY(!Session::send(tock.dir.path(), "drop"));
        QVERIFY(tock.session.listen());
        QVERIFY(Session::send(tock.dir.path(), "drop"));
        QTRY_VERIFY(tock.session.dropDown());
        // A second one can't take the first one's place.
        Backend backend;
        Session second(backend, tock.dir.path());
        QVERIFY(!second.listen());
        QVERIFY(Session::send(tock.dir.path(), "full"));
        QTRY_VERIFY(tock.session.shown() && !tock.session.dropDown());
    }

    void socketLeftByACrashIsTakenOver() {
        Hosted tock;
        QVERIFY(write(tock.dir.filePath("tock.sock"), ""));
        QVERIFY(tock.session.listen());
        QVERIFY(Session::send(tock.dir.path(), "drop"));
        QTRY_VERIFY(tock.session.dropDown());
    }

    void barFileLeftByACrashIsCleared() {
        Hosted tock;
        QVERIFY(write(tock.dir.filePath("tock.json"), R"({"pid":1,"state":"finished"})"));
        QVERIFY(tock.session.listen());
        QVERIFY(!tock.hasStatus());
    }

    void barReadsTheTimeAsTockShowsIt() {
        const QString path = QFINDTESTDATA("../bar/Status.js");
        QVERIFY(!path.isEmpty());
        QJSEngine js;
        js.evaluate(QString::fromUtf8(read(path)).remove(".pragma library"));
        const auto eval = [&](const QString &code) {
            const QJSValue value = js.evaluate(code);
            return value.isError() ? "error: " + value.toString() : value.toString();
        };
        const QString down = R"(parse('{"pid":7,"state":"running","countingUp":false,"zeroAt":100000}'))";
        // Part of a second left still counts as one, as on the cards.
        QCOMPARE(eval("label(" + down + ", 500)"), QString("1:40"));
        QCOMPARE(eval("label(" + down + ", 1000)"), QString("1:39"));
        QCOMPARE(eval("label(" + down + ", 999999)"), QString("0:00"));
        QCOMPARE(eval("untilNext(" + down + ", 500)"), QString("500"));
        const QString up = R"(parse('{"pid":7,"state":"running","countingUp":true,"zeroAt":1000}'))";
        QCOMPARE(eval("label(" + up + ", 3601999)"), QString("1:00:00"));
        QCOMPARE(eval("label(" + up + ", 62000)"), QString("1:01"));
        QCOMPARE(eval("untilNext(" + up + ", 1999)"), QString("1"));
        const QString paused = R"(parse('{"pid":7,"state":"paused","countingUp":false,"ms":59001}'))";
        QCOMPARE(eval("label(" + paused + ", 5)"), QString("1:00"));
        QCOMPARE(eval(R"(label(parse('{"pid":7,"state":"finished"}'), 5))"), QString("0:00"));
        for (const char *bad : {"", "{", "null", "[]", "{}", R"({"pid":7,"state":"running"})", R"({"pid":"x","state":"finished"})"})
            QCOMPARE(eval(QString("String(parse('%1'))").arg(bad)), QString("null"));
        QCOMPARE(eval("label(null, 0)"), QString(""));
    }

    void escapeHidesTheWindowAndTheTimerCarriesOn() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        Theme theme(dir.path());
        Backend backend;
        TaskList tasks(dir.filePath("tasks.json"));
        Session session(backend, dir.path());
        session.handle("drop");

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("tasks", &tasks);
        engine.rootContext()->setContextProperty("session", &session);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        const auto focus = [&] {
            window->requestActivate();
            return QTest::qWaitForWindowActive(window);
        };
        QTRY_COMPARE(window->visibility(), QWindow::Windowed);
        // The title is what the window rule goes by.
        QCOMPARE(window->title(), QString("Tock drop-down"));

        QVERIFY(focus());
        QTest::keyClick(window, Qt::Key_Space);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!window->isVisible());
        QCOMPARE(backend.state(), Backend::Running);

        session.handle("full");
        QTRY_COMPARE(window->visibility(), QWindow::FullScreen);
        QCOMPARE(window->title(), QString("Tock"));
        session.handle("drop");
        QTRY_VERIFY(!window->isVisible());

        // A task half-typed is still there the next time.
        session.handle("drop");
        QTRY_VERIFY(window->isVisible());
        QVERIFY(focus());
        QTest::keyClick(window, Qt::Key_T);
        typeText(window, "Half");
        session.handle("drop");
        QTRY_VERIFY(!window->isVisible());
        session.handle("drop");
        QTRY_VERIFY(window->isVisible());
        QVERIFY(focus());
        typeText(window, " done");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(texts(tasks), QStringList({"Half done"}));
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
    }

    void windowLoadsWithoutBuiltInScreen() {
        // Offscreen has no eDP screen, like a closed lid: still full screen.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        Theme theme(dir.path());
        Backend backend;
        TaskList tasks(dir.filePath("tasks.json"));
        Session session(backend, dir.path());
        session.handle("full");

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("tasks", &tasks);
        engine.rootContext()->setContextProperty("session", &session);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QTRY_COMPARE(window->visibility(), QWindow::FullScreen);
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
    }
};

QTEST_MAIN(TockTests)
#include "tock_tests.moc"
