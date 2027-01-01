#include "backend.h"
#include "idleinhibitor.h"

#include <algorithm>

namespace {

QString format(int seconds) {
    return QString("%1%2%3")
        .arg(seconds / 3600, 2, 10, QChar('0'))
        .arg(seconds / 60 % 60, 2, 10, QChar('0'))
        .arg(seconds % 60, 2, 10, QChar('0'));
}

} // namespace

Backend::Backend(QObject *parent, Clock clock, IdleInhibitor *inhibitor)
    : QObject(parent), m_clock(std::move(clock)), m_inhibitor(inhibitor) {
    m_monotonic.start();
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &Backend::tick);
}

Backend::~Backend() {
    if (m_inhibitor)
        m_inhibitor->setInhibited(false);
}

QString Backend::digits() const {
    if (m_state == Stopped)
        return m_entry.rightJustified(6, '0');
    return format(m_shownSeconds);
}

qint64 Backend::now() const { return m_clock ? m_clock() : m_monotonic.elapsed(); }

qint64 Backend::elapsedMs() const {
    return m_accumulatedMs + (m_state == Running ? now() - m_startedAt : 0);
}

qint64 Backend::valueMs() const {
    return m_countingUp ? elapsedMs() : std::max<qint64>(m_totalMs - elapsedMs(), 0);
}

// What the typed digits mean as a duration. Minutes or seconds over 59 carry
// over (00:00:90 is a minute and a half), capped at the largest display.
int Backend::entrySeconds() const {
    const QString d = m_entry.rightJustified(6, '0');
    const int total = d.left(2).toInt() * 3600 + d.mid(2, 2).toInt() * 60 + d.right(2).toInt();
    return std::min(total, MaxSeconds);
}

void Backend::typeDigit(int digit) {
    if (m_state != Stopped || digit < 0 || digit > 9 || m_entry.size() >= 6)
        return;
    if (m_entry.isEmpty() && digit == 0)
        return;
    m_entry += QChar('0' + digit);
    emit changed();
}

void Backend::backspace() {
    if (m_state != Stopped || m_entry.isEmpty())
        return;
    m_entry.chop(1);
    emit changed();
}

void Backend::adjustMinutes(int delta) {
    if (m_state != Stopped)
        return;
    const int seconds = std::clamp(entrySeconds() + delta * 60, 0, MaxSeconds);
    // Leading zeros dropped, so digits typed next keep filling from the right.
    m_entry = seconds == 0 ? QString() : QString::number(format(seconds).toInt());
    emit changed();
}

void Backend::toggle() {
    switch (m_state) {
    case Stopped: {
        const int total = entrySeconds();
        m_countingUp = total == 0;
        m_totalMs = qint64(total) * 1000;
        m_accumulatedMs = 0;
        m_shownSeconds = total;
        m_entry.clear();
        m_startedAt = now();
        setState(Running);
        scheduleTick();
        break;
    }
    case Running:
        tick(); // settle the display at the moment of pausing; it may end the run
        if (m_state != Running)
            return;
        m_accumulatedMs += now() - m_startedAt;
        setState(Paused);
        break;
    case Paused:
        m_startedAt = now();
        setState(Running);
        scheduleTick();
        break;
    }
    emit changed();
}

void Backend::reset() {
    m_entry.clear();
    m_countingUp = false;
    m_accumulatedMs = 0;
    m_shownSeconds = 0;
    setState(Stopped);
    emit changed();
}

void Backend::tick() {
    if (m_state != Running)
        return;
    const qint64 elapsed = elapsedMs();
    if (m_countingUp) {
        if (elapsed >= qint64(MaxSeconds) * 1000) {
            m_accumulatedMs = qint64(MaxSeconds) * 1000;
            m_shownSeconds = MaxSeconds;
            setState(Paused);
            emit changed();
            return;
        }
        m_shownSeconds = int(elapsed / 1000);
    } else {
        const qint64 remaining = m_totalMs - elapsed;
        if (remaining <= 0) {
            m_entry.clear();
            m_shownSeconds = 0;
            setState(Stopped);
            emit finished();
            emit changed();
            return;
        }
        m_shownSeconds = int((remaining + 999) / 1000);
    }
    emit changed();
    scheduleTick();
}

void Backend::setState(State state) {
    m_state = state;
    if (state != Running)
        m_timer.stop();
    updateInhibitor();
}

void Backend::setKeepsAwake(bool on) {
    if (on == m_keepsAwake)
        return;
    m_keepsAwake = on;
    updateInhibitor();
}

// Keep the screen awake only while time is moving, and can be seen to.
void Backend::updateInhibitor() {
    if (m_inhibitor)
        m_inhibitor->setInhibited(m_state == Running && m_keepsAwake);
}

// Wake exactly when the shown second next changes, rather than on a fixed
// interval, so the display never lags and nothing runs while stopped.
void Backend::scheduleTick() {
    if (m_state != Running)
        return;
    const qint64 elapsed = elapsedMs();
    qint64 wait;
    if (m_countingUp) {
        wait = 1000 - elapsed % 1000;
    } else {
        const qint64 remaining = m_totalMs - elapsed;
        wait = remaining % 1000 == 0 ? 1000 : remaining % 1000;
    }
    m_timer.start(int(std::max<qint64>(wait, 1)));
}
