#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QTimer>

#include <functional>

class IdleInhibitor;

// The timer: a countdown from a typed duration, or a stopwatch counting up
// from zero. Time is read from a monotonic clock on every update rather than
// counted in ticks, so a long session never drifts.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString digits READ digits NOTIFY changed)
    Q_PROPERTY(State state READ state NOTIFY changed)
    Q_PROPERTY(bool countingUp READ countingUp NOTIFY changed)
    Q_PROPERTY(bool paused READ paused NOTIFY changed)

public:
    enum State { Stopped, Running, Paused };
    Q_ENUM(State)

    // Milliseconds from any fixed start; tests pass a clock they move by hand.
    using Clock = std::function<qint64()>;

    explicit Backend(QObject *parent = nullptr, Clock clock = {}, IdleInhibitor *inhibitor = nullptr);
    ~Backend() override;

    // Always six characters, HHMMSS.
    QString digits() const;
    State state() const { return m_state; }
    bool countingUp() const { return m_countingUp; }
    bool paused() const { return m_state == Paused; }
    // The time left, or counted so far, to the millisecond.
    qint64 valueMs() const;

    // Whether counting keeps the screen awake; off while the window is hidden.
    void setKeepsAwake(bool on);

    Q_INVOKABLE void typeDigit(int digit);
    Q_INVOKABLE void backspace();
    Q_INVOKABLE void adjustMinutes(int delta);
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void reset();

public slots:
    void tick();

signals:
    void changed();
    void finished(); // a countdown reached zero by itself

private:
    static constexpr int MaxSeconds = 99 * 3600 + 59 * 60 + 59;

    qint64 now() const;
    qint64 elapsedMs() const;
    int entrySeconds() const;
    void setState(State state);
    void scheduleTick();
    void updateInhibitor();

    Clock m_clock;
    QElapsedTimer m_monotonic;
    QTimer m_timer;
    IdleInhibitor *m_inhibitor = nullptr;
    bool m_keepsAwake = true;

    QString m_entry;          // typed digits while stopped, at most six
    State m_state = Stopped;
    bool m_countingUp = false;
    qint64 m_totalMs = 0;     // the countdown's length
    qint64 m_accumulatedMs = 0; // counted before the current run began
    qint64 m_startedAt = 0;   // the clock when the current run began
    int m_shownSeconds = 0;   // what the display shows while counting or paused
};
