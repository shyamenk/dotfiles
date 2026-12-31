#include "backend.h"

#include <algorithm>

Backend::Backend(QObject *parent) : QObject(parent) {
    // A clock for the session, ticking only while it runs.
    m_timer.setInterval(50);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &Backend::tick);
}

const QList<int> &Backend::stepDurations() {
    // Position, calming breath, feet, lower body, upper body, face,
    // whole body, waking up: 600 seconds.
    static const QList<int> durations{40, 60, 60, 90, 105, 75, 110, 60};
    return durations;
}

QVariantList Backend::stepDurationList() const {
    QVariantList list;
    for (int seconds : stepDurations())
        list << seconds;
    return list;
}

int Backend::total() const {
    int sum = 0;
    for (int seconds : stepDurations())
        sum += seconds;
    return sum;
}

qint64 Backend::stepStartMs(int step) const {
    qint64 ms = 0;
    for (int i = 0; i < step && i < stepCount(); ++i)
        ms += stepDurations()[i] * 1000LL;
    return ms;
}

int Backend::remaining() const {
    // Rounded up, so the display reads 10:00 at the start and 0:00 only at the end.
    return int((total() * 1000LL - m_elapsedMs + 999) / 1000);
}

int Backend::stepRemaining() const {
    const qint64 end = stepStartMs(m_step + 1);
    return int(std::max<qint64>(0, end - m_elapsedMs + 999) / 1000);
}

qreal Backend::progress() const {
    return qreal(m_elapsedMs) / (total() * 1000.0);
}

qreal Backend::stepProgress() const {
    const qint64 start = stepStartMs(m_step);
    return qreal(m_elapsedMs - start) / (stepDurations()[m_step] * 1000.0);
}

void Backend::setRunning(bool running) {
    if (m_running == running)
        return;
    m_running = running;
    if (running) {
        m_clock.start();
        m_timer.start();
    } else {
        m_timer.stop();
    }
    emit stateChanged();
}

void Backend::toggle() {
    if (m_finished)
        restart();
    if (!m_started) {
        m_started = true;
        emit stateChanged();
        setRunning(true);
        emit chime(1);
        return;
    }
    setRunning(!m_running);
}

void Backend::seek(qint64 ms) {
    m_elapsedMs = std::clamp<qint64>(ms, 0, total() * 1000LL);
    int step = 0;
    while (step < stepCount() - 1 && m_elapsedMs >= stepStartMs(step + 1))
        ++step;
    if (step != m_step) {
        m_step = step;
        emit stepChanged();
    }
    emit elapsedChanged();
}

void Backend::advance(qint64 ms) {
    if (!m_started || m_finished)
        return;
    const int before = m_step;
    seek(m_elapsedMs + ms);
    if (m_elapsedMs >= total() * 1000LL)
        finish();
    else if (m_step != before)
        emit chime(1);
}

void Backend::tick() {
    advance(m_clock.restart());
}

void Backend::jumpTo(int step) {
    if (step < 0 || step >= stepCount())
        return;
    // Picking a step before the session or after it starts one there.
    const bool fresh = !m_started || m_finished;
    if (fresh) {
        m_finished = false;
        m_started = true;
        emit stateChanged();
    }
    seek(stepStartMs(step));
    if (fresh)
        setRunning(true);
    else if (m_running)
        m_clock.restart();
    emit chime(1);
}

void Backend::next() {
    if (m_finished)
        return;
    if (!m_started) {
        toggle();
        return;
    }
    if (m_step + 1 >= stepCount())
        finish();
    else
        jumpTo(m_step + 1);
}

void Backend::previous() {
    if (!m_started)
        return;
    if (m_finished) {
        m_finished = false;
        emit stateChanged();
        jumpTo(stepCount() - 1);
        return;
    }
    // A few seconds into a step, back goes to its start; otherwise to the one before.
    const bool intoStep = m_elapsedMs - stepStartMs(m_step) > 3000;
    jumpTo(intoStep ? m_step : std::max(0, m_step - 1));
}

void Backend::restart() {
    setRunning(false);
    m_started = false;
    m_finished = false;
    seek(0);
    emit stateChanged();
}

void Backend::finish() {
    seek(total() * 1000LL);
    setRunning(false);
    m_finished = true;
    emit stateChanged();
    emit chime(3);
}
