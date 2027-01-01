#include "idleinhibitor.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDebug>

namespace {

const char *Path = "/org/freedesktop/ScreenSaver";
const char *Interface = "org.freedesktop.ScreenSaver";

} // namespace

ScreenSaverInhibitor::ScreenSaverInhibitor(QObject *parent, const QString &service)
    : QObject(parent), m_service(service) {
    // A restarted idle service forgets every inhibit it held, and one that
    // was missing can't have taken ours: ask again whenever its owner changes.
    auto *watcher = new QDBusServiceWatcher(service, QDBusConnection::sessionBus(),
                                            QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &, const QString &, const QString &newOwner) { serviceOwnerChanged(newOwner); });
}

ScreenSaverInhibitor::~ScreenSaverInhibitor() { release(); }

void ScreenSaverInhibitor::setInhibited(bool on) {
    if (on == m_wanted)
        return;
    m_wanted = on;
    if (!on) {
        release();
        return;
    }
    inhibit();
}

void ScreenSaverInhibitor::inhibit() {
    if (m_held || m_pending)
        return;

    auto message = QDBusMessage::createMethodCall(m_service, Path, Interface, "Inhibit");
    message << QStringLiteral("tock") << QStringLiteral("Timer running");
    m_pending = true;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        m_pending = false;
        QDBusPendingReply<uint> reply = *call;
        if (reply.isError()) {
            if (!m_warned)
                qWarning() << "tock: can't keep the screen awake:" << reply.error().message();
            m_warned = true;
            return;
        }
        m_cookie = reply.value();
        m_held = true;
        // Paused or stopped while the call was on its way.
        if (!m_wanted)
            release();
    });
}

void ScreenSaverInhibitor::serviceOwnerChanged(const QString &newOwner) {
    // Whatever cookie we held belonged to the old owner.
    m_held = false;
    if (!newOwner.isEmpty() && m_wanted)
        inhibit();
}

void ScreenSaverInhibitor::release() {
    if (!m_held)
        return;
    auto message = QDBusMessage::createMethodCall(m_service, Path, Interface, "UnInhibit");
    message << m_cookie;
    QDBusConnection::sessionBus().call(message, QDBus::NoBlock);
    m_held = false;
}
