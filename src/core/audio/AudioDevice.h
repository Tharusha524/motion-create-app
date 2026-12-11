#pragma once

#include "core/audio/AudioBuffer.h"
#include "core/audio/SceneAudio.h"

#include <QHash>
#include <QObject>

#include <atomic>
#include <memory>

namespace cf::audio {

/// Which sound system to use. Null = a silent device that still runs in
/// real time (for tests and machines without a sound card).
enum class AudioBackend { Default, Null };

/// Default unless the environment variable CF_AUDIO_BACKEND is "null"
/// (headless test machines without a sound card).
AudioBackend defaultBackend();

/// Plays a scene's sound through the sound card (miniaudio).
///
/// The sound card is also the playback clock: elapsedSeconds() tells the
/// Animation Studio which frame to show, so picture and sound stay together
/// even when drawing is slow.
class AudioPlayer : public QObject {
    Q_OBJECT

public:
    explicit AudioPlayer(AudioBackend backend = AudioBackend::Default, QObject* parent = nullptr);
    ~AudioPlayer() override;

    /// Starts playing from startFrame (scene frames at fps). Sounds not in
    /// `sounds` are silent. Fails when no sound device can be opened.
    Status play(const SceneAudio& audio, double fps, double startFrame, QHash<QString, AudioBufferPtr> sounds);
    void stop();
    bool isPlaying() const { return m_playing; }
    /// Time since the sound card started asking for sound (0 before that).
    /// Smooth, unlike the samples handed over, which come in bursts.
    double elapsedSeconds() const;
    QString deviceName() const;

    /// Internal: called on miniaudio's thread.
    static void callback(void* device, void* output, const void* input, unsigned int frames);

private:
    struct State;
    struct Device;
    Status ensureDevice();

    AudioBackend m_backend;
    std::unique_ptr<Device> m_device;
    std::shared_ptr<const State> m_state; ///< Only replaced while the device is stopped
    std::atomic<qint64> m_played{0};
    std::atomic<qint64> m_firstCallbackNs{0}; ///< steady clock; 0 = not yet
    double m_stoppedElapsed = 0; ///< elapsedSeconds() frozen by stop()
    bool m_playing = false;
};

/// Records from the default microphone into a 16-bit stereo WAV file.
///
/// Sound arrives on miniaudio's thread and is written on the thread that
/// owns the recorder (every 100 ms), so a slow disk never interrupts the
/// microphone.
class AudioRecorder : public QObject {
    Q_OBJECT

public:
    explicit AudioRecorder(AudioBackend backend = AudioBackend::Default, QObject* parent = nullptr);
    ~AudioRecorder() override;

    Status start(const QString& wavPath);
    /// Finishes the file and returns its path.
    Result<QString> stop();
    /// Stops and deletes the file.
    void cancel();
    bool isRecording() const { return m_recording; }
    qint64 recordedMs() const;
    /// Loudest sample since the last call (0..1), for a level meter.
    float takeLevel();

    /// Internal: called on miniaudio's thread.
    static void callback(void* device, void* output, const void* input, unsigned int frames);

signals:
    /// Writing failed (e.g. disk full); recording has stopped.
    void failed(const QString& error);

private:
    struct Impl;
    void flush();

    AudioBackend m_backend;
    std::unique_ptr<Impl> d;
    bool m_recording = false;
};

} // namespace cf::audio
