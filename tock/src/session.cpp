#include "session.h"
#include "backend.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QSaveFile>
#include <QStandardPaths>

#include <cstdlib>

namespace {

QString socketPath(const QString &directory) { return directory + "/tock.sock"; }
QString statusPath(const QString &directory) { return directory + "/tock.json"; }

} // namespace

Session::Session(Backend &backend, const QString &directory, Clock wallClock, QObject *parent)
    : QObject(parent), m_backend(backend), m_directory(directory), m_wallClock(std::move(wallClock)) {
    m_backend.setKeepsAwake(false);
    connect(&m_backend, &Backend::changed, this, &Session::updateStatus);
    connect(&m_backend, &Backend::finished, this, [this] {
        if (shown())
            return;
        m_finished = true;
        emit finishedWhileHidden();
    });
    connect(&m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *client = m_server.nextPendingConnection()) {
            connect(client, &QLocalSocket::disconnected, client, &QObject::deleteLater);
            const auto take = [this, client] {
                while (client->canReadLine())
                    handle(client->readLine().trimmed());
            };
            connect(client, &QLocalSocket::readyRead, this, take);
            take();
        }
    });
}

Session::~Session() {
    if (!m_written.isEmpty())
        QFile::remove(statusPath(m_directory));
}

QString Session::defaultDirectory() {
    if (const QString directory = qEnvironmentVariable("TOCK_RUNTIME"); !directory.isEmpty())
        return directory;
    return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
}

bool Session::send(const QString &directory, const QByteArray &command) {
    QLocalSocket socket;
    socket.connectToServer(socketPath(directory));
    if (!socket.waitForConnected(500))
        return false;
    socket.write(command + '\n');
    return socket.waitForBytesWritten(500);
}

bool Session::listen() {
    const QString path = socketPath(m_directory);
    // No socket options: with them Qt renames its socket over the one that's
    // there, running or not. The runtime directory is the user's alone anyway.
    bool listening = m_server.listen(path);
    // Taken: by a Tock that's running, or by what one left when it crashed.
    if (!listening) {
        QLocalSocket other;
        other.connectToServer(path);
        if (other.waitForConnected(500))
            return false;
        QLocalServer::removeServer(path);
        listening = m_server.listen(path);
    }
    // The bar's file would be from that crash too.
    if (listening && m_written.isEmpty())
        QFile::remove(statusPath(m_directory));
    return listening;
}

void Session::handle(const QByteArray &command) {
    if (command == "full" && m_view == FullScreen)
        emit viewChanged(); // shown afresh, on the workspace in use
    else if (command == "full")
        setView(FullScreen);
    else if (command == "drop" && shown())
        hide();
    else if (command == "drop" || (command == "open" && !shown()))
        setView(DropDown);
}

void Session::hide() {
    const bool idle = m_backend.state() == Backend::Stopped && m_backend.digits() == QLatin1String("000000") && !m_typing;
    if (idle)
        emit quitRequested();
    else
        setView(Hidden);
}

void Session::setView(View view) {
    if (view == m_view)
        return;
    m_view = view;
    m_finished = false;
    m_backend.setKeepsAwake(shown());
    updateStatus();
    emit viewChanged();
}

// What the bar should show, or nothing. Running, it's the moment the timer
// reads zero, so the bar can count by itself.
QJsonObject Session::status() const {
    if (shown())
        return {};
    QJsonObject status{{"pid", QCoreApplication::applicationPid()}};
    switch (m_backend.state()) {
    case Backend::Running: {
        const qint64 now = m_wallClock ? m_wallClock() : QDateTime::currentMSecsSinceEpoch();
        status["state"] = "running";
        status["countingUp"] = m_backend.countingUp();
        status["zeroAt"] = m_backend.countingUp() ? now - m_backend.valueMs() : now + m_backend.valueMs();
        return status;
    }
    case Backend::Paused:
        status["state"] = "paused";
        status["countingUp"] = m_backend.countingUp();
        status["ms"] = m_backend.valueMs();
        return status;
    case Backend::Stopped:
        break;
    }
    if (!m_finished)
        return {};
    status["state"] = "finished";
    return status;
}

void Session::updateStatus() {
    const QJsonObject next = status();
    // This runs every second while counting. Only a jump in the clock, such as
    // the time spent in suspend, moves the zero by more than a hair.
    QJsonObject same = next;
    if (next.contains("zeroAt") && m_written.contains("zeroAt")
        && std::abs(next["zeroAt"].toInteger() - m_written["zeroAt"].toInteger()) <= 250)
        same["zeroAt"] = m_written["zeroAt"];
    if (same == m_written)
        return;
    m_written = next;
    if (next.isEmpty()) {
        QFile::remove(statusPath(m_directory));
        return;
    }
    QSaveFile file(statusPath(m_directory));
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(next).toJson(QJsonDocument::Compact));
        file.commit();
    }
}
