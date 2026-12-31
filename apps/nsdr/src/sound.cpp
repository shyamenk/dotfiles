#include "sound.h"

#include <QAudioDevice>
#include <QAudioSink>
#include <QFile>
#include <QHash>
#include <QtEndian>
#include <QMediaDevices>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

constexpr double tau = 6.283185307179586;

// The drone: an open A chord, each note as two slightly detuned voices that
// drift against each other.
struct Voice {
    double frequency;
    float gain;
    float pan; // -1 left, 1 right
};
constexpr std::array<Voice, 10> voices{{
    {110.00, 0.26f, -0.3f}, {110.18, 0.26f, 0.3f},  // A2
    {164.81, 0.17f, 0.4f},  {164.62, 0.17f, -0.4f}, // E3
    {220.00, 0.12f, -0.2f}, {220.25, 0.12f, 0.2f},  // A3
    {277.18, 0.05f, 0.5f},  {277.40, 0.05f, -0.5f}, // C#4
    {329.63, 0.04f, -0.6f}, {329.40, 0.04f, 0.6f},  // E4
}};

// A singing bowl: inharmonic partials, the higher ones fading first.
constexpr double bellFrequency = 392.0; // G4
struct Partial {
    double ratio;
    float gain;
    double decay; // seconds to fall to 1/e
};
constexpr std::array<Partial, 5> partials{{
    {1.0, 1.0f, 6.0}, {2.0, 0.35f, 3.5}, {2.76, 0.45f, 2.8}, {4.07, 0.2f, 1.6}, {5.43, 0.12f, 1.0},
}};
constexpr double bellLength = 9.0;
constexpr double bellSpacing = 1.4;

// The music sits well under the voice: quiet on its own, and quieter still
// while a line is spoken.
constexpr float musicLevel = 0.55f;
constexpr float duckedLevel = 0.45f;
constexpr float voiceLevel = 0.9f;
// Seconds between a step's bell and its words, so the bell rings out first.
constexpr double voiceDelay = 1.8;

} // namespace

namespace {

// A little-endian number at `at`; zero past the end.
template <typename T> T readLE(const QByteArray &bytes, qsizetype at) {
    T value{};
    if (at >= 0 && at + qsizetype(sizeof(T)) <= bytes.size())
        std::memcpy(&value, bytes.constData() + at, sizeof(T));
    return qFromLittleEndian(value);
}

} // namespace

std::shared_ptr<const VoiceClip> VoiceClip::fromWav(const QByteArray &wav) {
    if (wav.size() < 12 || !wav.startsWith("RIFF") || wav.mid(8, 4) != "WAVE")
        return {};
    auto clip = std::make_shared<VoiceClip>();
    int channels = 0, bits = 0;
    for (qsizetype at = 12; at + 8 <= wav.size();) {
        const QByteArray id = wav.mid(at, 4);
        const qsizetype size = readLE<quint32>(wav, at + 4);
        const qsizetype chunk = at + 8;
        if (chunk + size > wav.size())
            break;
        if (id == "fmt " && size >= 16) {
            channels = readLE<quint16>(wav, chunk + 2);
            clip->rate = int(readLE<quint32>(wav, chunk + 4));
            bits = readLE<quint16>(wav, chunk + 14);
        } else if (id == "data" && bits == 16 && channels > 0) {
            const qsizetype frames = size / (2 * channels);
            clip->samples.resize(size_t(frames));
            for (qsizetype f = 0; f < frames; ++f)
                clip->samples[size_t(f)] = readLE<qint16>(wav, chunk + f * 2 * channels) / 32768.0f;
        }
        at += 8 + size + (size & 1);
    }
    if (clip->samples.empty() || clip->rate <= 0)
        return {};
    return clip;
}

Synth::Synth(const QAudioFormat &format, QObject *parent)
    : QIODevice(parent), m_format(format), m_rate(format.sampleRate()) {
    // Each voice starts somewhere else in its cycle, or they all thump at once.
    for (size_t i = 0; i < m_phases.size(); ++i)
        m_phases[i] = i * 0.7;
}

void Synth::speak(std::shared_ptr<const VoiceClip> clip, double delay) {
    std::lock_guard lock(m_voiceMutex);
    m_nextClip = std::move(clip);
    m_nextDelay = delay;
    m_hasNext = true;
}

void Synth::render(float *out, int frames) {
    {
        std::lock_guard lock(m_voiceMutex);
        if (m_hasNext) {
            m_clip = std::move(m_nextClip);
            m_clipPosition = m_clip ? -m_nextDelay * m_clip->rate : 0;
            m_hasNext = false;
        }
    }
    const bool voicePaused = m_voicePaused;
    const double voiceStep = m_clip ? m_clip->rate / m_rate : 0;
    // Bells asked for since the last call ring one after another.
    for (int strikes = m_pendingStrikes.exchange(0), i = 0; strikes > 0; --strikes, ++i) {
        for (Bell &bell : m_bells) {
            if (!bell.active) {
                bell = {-i * bellSpacing, true};
                break;
            }
        }
    }

    const float target = m_ambientTarget;
    const float volume = m_volume;
    // About two seconds to fade the drone in or out, and a quick glide for volume.
    const float fade = float(1.0 / (2.0 * m_rate));
    const float glide = float(1.0 / (0.08 * m_rate));
    const float duckGlide = float(1.0 / (0.6 * m_rate));
    const double dt = 1.0 / m_rate;
    bool anyBell = false;

    for (int f = 0; f < frames; ++f) {
        m_ambient += std::clamp(target - m_ambient, -fade, fade);
        m_smoothedVolume += (volume - m_smoothedVolume) * glide;
        float left = 0, right = 0;

        // The voice, read from its clip at its own rate.
        float voice = 0;
        bool talking = false;
        if (m_clip && !voicePaused) {
            const auto &samples = m_clip->samples;
            if (m_clipPosition >= 0) {
                const size_t i = size_t(m_clipPosition);
                if (i + 1 < samples.size()) {
                    const float t = float(m_clipPosition - double(i));
                    voice = (samples[i] * (1 - t) + samples[i + 1] * t) * voiceLevel;
                    talking = true;
                } else {
                    m_clip.reset();
                }
            } else {
                talking = true; // waiting to start: the music already steps back
            }
            m_clipPosition += voiceStep;
        } else if (m_clip) {
            talking = true;
        }
        m_duck += ((talking ? duckedLevel : 1.0f) - m_duck) * duckGlide;

        if (m_ambient > 0.0001f) {
            for (size_t v = 0; v < voices.size(); ++v) {
                const Voice &voice = voices[v];
                m_phases[v] += tau * voice.frequency * dt;
                if (m_phases[v] > tau)
                    m_phases[v] -= tau;
                // A slow breath in each voice's loudness, out of step with the others.
                const float swell = 0.65f + 0.35f * float(std::sin(tau * 0.031 * (v + 1) * m_time + v));
                const float s = (float(std::sin(m_phases[v])) + 0.12f * float(std::sin(2 * m_phases[v]))) * voice.gain
                                * swell;
                left += s * (1 - voice.pan) * 0.5f;
                right += s * (1 + voice.pan) * 0.5f;
            }
            // Surf: brown noise, low-passed, rising and falling about every eleven seconds.
            const double wave = 0.5 + 0.5 * std::sin(tau * m_time / 11.0 - tau / 4);
            const float surf = float(0.15 + 0.85 * wave * wave);
            for (int c = 0; c < 2; ++c) {
                m_seed = m_seed * 1664525u + 1013904223u;
                const float white = float(m_seed >> 8) / float(1 << 24) * 2 - 1;
                m_brown[c] = (m_brown[c] + 0.02f * white) / 1.02f;
                m_lowpass[c] += (m_brown[c] - m_lowpass[c]) * 0.08f;
            }
            left += m_lowpass[0] * 2.4f * surf;
            right += m_lowpass[1] * 2.4f * surf;
            left *= 0.32f * musicLevel * m_duck * m_ambient;
            right *= 0.32f * musicLevel * m_duck * m_ambient;
        }

        for (Bell &bell : m_bells) {
            if (!bell.active)
                continue;
            anyBell = true;
            if (bell.age >= 0) {
                float s = 0;
                for (const Partial &p : partials)
                    s += p.gain * float(std::exp(-bell.age / p.decay) * std::sin(tau * bellFrequency * p.ratio * bell.age));
                // A soft mallet: a few milliseconds of attack, so it doesn't click.
                s *= float(std::min(1.0, bell.age / 0.006)) * 0.16f;
                left += s;
                right += s;
            }
            bell.age += dt;
            if (bell.age > bellLength)
                bell.active = false;
        }

        left += voice;
        right += voice;

        // A gentle limiter keeps a bell over the voice and music from clipping.
        out[2 * f] = std::tanh(left * m_smoothedVolume);
        out[2 * f + 1] = std::tanh(right * m_smoothedVolume);
        m_time += dt;
    }
    m_speaking = m_clip != nullptr;
    m_audible = anyBell || m_ambient > 0.0001f || target > 0 || (m_clip && !voicePaused);
}

qint64 Synth::readData(char *data, qint64 maxSize) {
    const int channels = m_format.channelCount();
    const int bytesPerSample = m_format.bytesPerSample();
    const int frames = int(std::min<qint64>(maxSize / (channels * bytesPerSample), 4096));
    if (frames <= 0)
        return 0;
    std::vector<float> stereo(size_t(frames) * 2);
    render(stereo.data(), frames);

    // The device may want other than stereo floats; take what it gives.
    for (int f = 0; f < frames; ++f) {
        for (int c = 0; c < channels; ++c) {
            const float s = channels == 1 ? (stereo[2 * f] + stereo[2 * f + 1]) * 0.5f : stereo[2 * f + std::min(c, 1)];
            char *at = data + (qint64(f) * channels + c) * bytesPerSample;
            switch (m_format.sampleFormat()) {
            case QAudioFormat::Float:
                std::memcpy(at, &s, sizeof s);
                break;
            case QAudioFormat::Int32: {
                const qint32 v = qint32(s * 2147483000.0f);
                std::memcpy(at, &v, sizeof v);
                break;
            }
            case QAudioFormat::Int16: {
                const qint16 v = qint16(s * 32767.0f);
                std::memcpy(at, &v, sizeof v);
                break;
            }
            default: {
                const quint8 v = quint8(128 + s * 127.0f);
                std::memcpy(at, &v, sizeof v);
                break;
            }
            }
        }
    }
    return qint64(frames) * channels * bytesPerSample;
}

Sound::Sound(QObject *parent) : QObject(parent) {
    // Once paused or finished and silent, the device is released again.
    m_idle.setInterval(1000);
    connect(&m_idle, &QTimer::timeout, this, &Sound::stopWhenQuiet);
}

Sound::~Sound() {
    if (m_sink)
        m_sink->stop();
}

void Sound::applyAmbient() {
    if (m_synth) {
        m_synth->setAmbient(m_enabled && m_active && m_musicEnabled);
        // Mute silences everything, the voice included, without losing its place.
        m_synth->setVolume(m_enabled ? float(m_volume) : 0.0f);
    }
}

void Sound::setEnabled(bool enabled) {
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    applyAmbient();
    if (m_enabled && m_active)
        ensureSink();
    emit changed();
}

void Sound::setVoiceEnabled(bool enabled) {
    if (m_voiceEnabled == enabled)
        return;
    m_voiceEnabled = enabled;
    if (!enabled)
        stopVoice();
    emit changed();
}

void Sound::setMusicEnabled(bool enabled) {
    if (m_musicEnabled == enabled)
        return;
    m_musicEnabled = enabled;
    applyAmbient();
    emit changed();
}

void Sound::speak(int step) {
    if (!m_voiceEnabled || !ensureSink())
        return;
    static QHash<int, std::shared_ptr<const VoiceClip>> clips;
    auto &clip = clips[step];
    if (!clip) {
        QFile file(step < 0 ? QStringLiteral(":/voice/complete.wav") : QStringLiteral(":/voice/step%1.wav").arg(step + 1));
        if (file.open(QIODevice::ReadOnly))
            clip = VoiceClip::fromWav(file.readAll());
    }
    if (clip)
        m_synth->speak(clip, voiceDelay);
}

void Sound::setVoicePaused(bool paused) {
    if (m_synth)
        m_synth->setVoicePaused(paused);
}

void Sound::stopVoice() {
    if (m_synth)
        m_synth->speak(nullptr, 0);
}

void Sound::setVolume(qreal volume) {
    volume = std::clamp(volume, 0.0, 1.0);
    if (qFuzzyCompare(m_volume, volume))
        return;
    m_volume = volume;
    applyAmbient();
    emit changed();
}

void Sound::setActive(bool active) {
    m_active = active;
    if (active && m_enabled && !ensureSink())
        return;
    applyAmbient();
    if (!active && m_sink)
        m_idle.start();
}

void Sound::chime(int strikes) {
    if (!m_enabled || !ensureSink())
        return;
    m_synth->strike(strikes);
    if (!m_active)
        m_idle.start();
}

bool Sound::ensureSink() {
    if (m_silent)
        return false;
    if (m_sink && m_sink->state() != QAudio::StoppedState)
        return true;
    const QAudioDevice device = QMediaDevices::defaultAudioOutput();
    if (device.isNull()) {
        m_error = tr("No audio output found");
        emit changed();
        return false;
    }
    if (!m_sink) {
        QAudioFormat format;
        format.setSampleRate(48000);
        format.setChannelCount(2);
        format.setSampleFormat(QAudioFormat::Float);
        if (!device.isFormatSupported(format))
            format = device.preferredFormat();
        m_synth = new Synth(format, this);
        applyAmbient();
        m_sink = new QAudioSink(device, format, this);
        // A generous buffer: the sound is slow, so latency doesn't matter,
        // and a busy machine never starves it.
        m_sink->setBufferSize(format.bytesForDuration(250000));
        connect(m_sink, &QAudioSink::stateChanged, this, [this] {
            const QString error = m_sink->error() == QAudio::NoError ? QString() : tr("The audio device stopped working");
            if (error != m_error) {
                m_error = error;
                emit changed();
            }
        });
    }
    m_synth->open(QIODevice::ReadOnly);
    m_sink->start(m_synth);
    if (m_sink->error() != QAudio::NoError) {
        m_error = tr("Could not open the audio device");
        emit changed();
        return false;
    }
    if (!m_error.isEmpty()) {
        m_error.clear();
        emit changed();
    }
    return true;
}

void Sound::stopWhenQuiet() {
    if (m_active) {
        m_idle.stop();
        return;
    }
    if (m_synth && m_synth->audible())
        return;
    m_idle.stop();
    if (m_sink) {
        m_sink->stop();
        m_synth->close();
    }
}
