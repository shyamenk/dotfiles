#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QVariantList>

// The ten-minute NSDR session: which step it is on, how far along it is, and
// whether it is running. The words for each step live in Main.qml, where they
// are translated; this class only knows the steps' lengths.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(int stepCount READ stepCount CONSTANT)
    Q_PROPERTY(QVariantList stepDurations READ stepDurationList CONSTANT)
    Q_PROPERTY(int total READ total CONSTANT)
    Q_PROPERTY(int step READ step NOTIFY stepChanged)
    Q_PROPERTY(bool started READ started NOTIFY stateChanged)
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(bool finished READ finished NOTIFY stateChanged)
    Q_PROPERTY(int elapsed READ elapsed NOTIFY elapsedChanged)
    Q_PROPERTY(int remaining READ remaining NOTIFY elapsedChanged)
    Q_PROPERTY(int stepRemaining READ stepRemaining NOTIFY elapsedChanged)
    Q_PROPERTY(qreal progress READ progress NOTIFY elapsedChanged)
    Q_PROPERTY(qreal stepProgress READ stepProgress NOTIFY elapsedChanged)

public:
    explicit Backend(QObject *parent = nullptr);

    // Seconds per step; they add up to ten minutes.
    static const QList<int> &stepDurations();
    int stepCount() const { return int(stepDurations().size()); }
    QVariantList stepDurationList() const;
    int total() const; // seconds

    int step() const { return m_step; }
    bool started() const { return m_started; }
    bool running() const { return m_running; }
    bool finished() const { return m_finished; }
    int elapsed() const { return int(m_elapsedMs / 1000); }
    int remaining() const;
    int stepRemaining() const;
    qreal progress() const;
    qreal stepProgress() const;

    // Starts, pauses or resumes; after the end, starts over.
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void jumpTo(int step);
    Q_INVOKABLE void restart();

    // Moves the session clock on. The timer calls it while running; tests
    // call it directly instead of waiting.
    void advance(qint64 ms);

signals:
    void stepChanged();
    void stateChanged();
    void elapsedChanged();
    // A bell for each new step (1), and for the end (3).
    void chime(int strikes);

private:
    qint64 stepStartMs(int step) const;
    void seek(qint64 ms);
    void setRunning(bool running);
    void finish();
    void tick();

    int m_step = 0;
    bool m_started = false;
    bool m_running = false;
    bool m_finished = false;
    qint64 m_elapsedMs = 0;
    QTimer m_timer;
    QElapsedTimer m_clock;
};
