#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QLocalServer>
#include <QObject>
#include <QString>

#include <functional>

class Backend;

// How the one running Tock is being shown: dropped down over the desktop, full
// screen, or hidden with its timer carrying on. A second `tock` hands its
// command to the first one here, and the bar reads what the timer is doing
// from a small file while the window is hidden.
class Session : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool shown READ shown NOTIFY viewChanged)
    Q_PROPERTY(bool dropDown READ dropDown NOTIFY viewChanged)
    // The window says when a task is half-typed, so hiding doesn't lose it.
    Q_PROPERTY(bool typing MEMBER m_typing NOTIFY typingChanged)

public:
    enum View { Hidden, DropDown, FullScreen };

    // Milliseconds since 1970; tests pass a clock they move by hand.
    using Clock = std::function<qint64()>;

    // `directory` holds the socket and the bar's file.
    Session(Backend &backend, const QString &directory, Clock wallClock = {}, QObject *parent = nullptr);
    ~Session() override;

    static QString defaultDirectory();
    // Passes a command to the Tock already running; false if there isn't one.
    static bool send(const QString &directory, const QByteArray &command);
    bool listen();

    bool shown() const { return m_view != Hidden; }
    bool dropDown() const { return m_view == DropDown; }

    // "drop" shows the drop-down, or hides whatever is showing. "open" shows
    // the drop-down unless Tock is showing already. "full" shows it full screen.
    void handle(const QByteArray &command);
    Q_INVOKABLE void hide();

signals:
    void viewChanged();
    void typingChanged();
    void quitRequested();
    void finishedWhileHidden();

private:
    void setView(View view);
    QJsonObject status() const;
    void updateStatus();

    Backend &m_backend;
    QString m_directory;
    Clock m_wallClock;
    QLocalServer m_server;
    View m_view = Hidden;
    bool m_typing = false;
    bool m_finished = false; // a countdown ended and Tock hasn't been opened since
    QJsonObject m_written;
};
