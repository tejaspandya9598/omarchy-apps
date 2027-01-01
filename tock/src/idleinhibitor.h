#pragma once

// Keeps the desktop from going idle (screensaver, lock) while held.
class IdleInhibitor {
public:
    virtual ~IdleInhibitor() = default;
    virtual void setInhibited(bool on) = 0;
};

#include <QObject>
#include <QString>

// Holds an org.freedesktop.ScreenSaver inhibit, which Omarchy's idle service
// honours, so the screensaver and lock wait while it is held. The service
// also drops it if this process disconnects, so a crash can't leave the
// desktop awake.
class ScreenSaverInhibitor : public QObject, public IdleInhibitor {
    Q_OBJECT

public:
    // Tests pass a service name of their own; the desktop's is the default.
    explicit ScreenSaverInhibitor(QObject *parent = nullptr,
                                  const QString &service = QStringLiteral("org.freedesktop.ScreenSaver"));
    ~ScreenSaverInhibitor() override;

    void setInhibited(bool on) override;

private:
    void inhibit();
    void release();
    void serviceOwnerChanged(const QString &newOwner);

    QString m_service;

    bool m_wanted = false;
    bool m_pending = false; // an Inhibit call has no reply yet
    uint m_cookie = 0;
    bool m_held = false;
    bool m_warned = false;
};
