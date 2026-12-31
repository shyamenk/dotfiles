#pragma once

#include <QAudioFormat>
#include <QIODevice>
#include <QObject>
#include <QTimer>

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

class QAudioSink;

// A recorded line of the voice guide: mono samples at their own rate.
struct VoiceClip {
    std::vector<float> samples;
    int rate = 0;

    // Reads a 16-bit PCM WAV file, as Piper writes them; empty if it isn't one.
    static std::shared_ptr<const VoiceClip> fromWav(const QByteArray &wav);
    double seconds() const { return rate ? double(samples.size()) / rate : 0; }
};

// Synthesizes the session's sound as the audio sink asks for it: a slow,
// warm drone over a soft swell of brown noise, like distant surf, and a
// singing-bowl bell for each chime, with the voice guide over them. The
// music steps back while the voice speaks.
//
// The sink may call readData from its own thread, so everything the GUI
// thread changes crosses over as an atomic.
class Synth : public QIODevice {
    Q_OBJECT

public:
    explicit Synth(const QAudioFormat &format, QObject *parent = nullptr);

    void setAmbient(bool on) { m_ambientTarget = on ? 1.0f : 0.0f; }
    // Plays a line after `delay` seconds, cutting off any line still playing.
    void speak(std::shared_ptr<const VoiceClip> clip, double delay);
    void setVoicePaused(bool paused) { m_voicePaused = paused; }
    bool speaking() const { return m_speaking; }
    void setVolume(float volume) { m_volume = volume; }
    void strike(int count) { m_pendingStrikes += count; }
    // True while the drone or a bell can still be heard.
    bool audible() const { return m_audible; }

    // Fills `frames` interleaved stereo frames of float samples; the tests
    // listen through it.
    void render(float *out, int frames);

    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override { return 1 << 16; }

protected:
    qint64 readData(char *data, qint64 maxSize) override;
    qint64 writeData(const char *, qint64) override { return -1; }

private:
    struct Bell {
        double age = -1; // seconds since it was struck; negative while waiting
        bool active = false;
    };

    QAudioFormat m_format;
    double m_rate;
    std::atomic<float> m_ambientTarget{0};
    std::atomic<float> m_volume{0.7f};
    std::atomic<int> m_pendingStrikes{0};
    std::atomic<bool> m_audible{false};
    std::atomic<bool> m_voicePaused{false};
    std::atomic<bool> m_speaking{false};

    // A new line, handed over from the GUI thread.
    std::mutex m_voiceMutex;
    std::shared_ptr<const VoiceClip> m_nextClip;
    double m_nextDelay = 0;
    bool m_hasNext = false;

    std::shared_ptr<const VoiceClip> m_clip;
    double m_clipPosition = 0; // in the clip's samples; negative while waiting
    float m_duck = 1;

    float m_ambient = 0;
    float m_smoothedVolume = 0.7f;
    double m_time = 0;
    std::array<double, 10> m_phases{};
    float m_brown[2] = {0, 0};
    float m_lowpass[2] = {0, 0};
    quint32 m_seed = 0x2545F491;
    std::array<Bell, 8> m_bells{};
};

// The app's sound, for QML: on or off, its volume, and what went wrong if
// there is no way to play it. The audio device opens on first use, so the
// window comes up without waiting for it.
class Sound : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(qreal volume READ volume WRITE setVolume NOTIFY changed)
    Q_PROPERTY(bool voiceEnabled READ voiceEnabled WRITE setVoiceEnabled NOTIFY changed)
    Q_PROPERTY(bool musicEnabled READ musicEnabled WRITE setMusicEnabled NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    explicit Sound(QObject *parent = nullptr);
    ~Sound() override;

    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    qreal volume() const { return m_volume; }
    void setVolume(qreal volume);
    QString error() const { return m_error; }
    bool voiceEnabled() const { return m_voiceEnabled; }
    void setVoiceEnabled(bool enabled);
    bool musicEnabled() const { return m_musicEnabled; }
    void setMusicEnabled(bool enabled);

    // The music plays while the session runs.
    void setActive(bool active);
    void chime(int strikes);
    // Reads step `step` aloud, or the closing words when `step` is -1.
    void speak(int step);
    void setVoicePaused(bool paused);
    void stopVoice();

    // Never opens the device, while still showing as on; for offscreen looks and tests.
    void setSilent(bool silent) { m_silent = silent; }

    Q_INVOKABLE void toggleEnabled() { setEnabled(!m_enabled); }
    Q_INVOKABLE void toggleVoice() { setVoiceEnabled(!m_voiceEnabled); }
    Q_INVOKABLE void toggleMusic() { setMusicEnabled(!m_musicEnabled); }

signals:
    void changed();

private:
    bool ensureSink();
    void stopWhenQuiet();

    bool m_enabled = true;
    bool m_active = false;
    bool m_silent = false;
    bool m_voiceEnabled = true;
    bool m_musicEnabled = true;
    void applyAmbient();
    qreal m_volume = 0.7;
    QString m_error;
    QAudioSink *m_sink = nullptr;
    Synth *m_synth = nullptr;
    QTimer m_idle;
};
