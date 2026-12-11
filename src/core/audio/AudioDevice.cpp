#include "core/audio/AudioDevice.h"

#include "core/audio/AudioMixer.h"

#include <QFile>
#include <QTimer>

#include <miniaudio.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <vector>

namespace cf::audio {

namespace {

/// A miniaudio context + device pair. The context is needed to pick the
/// null backend in tests.
struct ContextAndDevice {
    ma_context context{};
    ma_device device{};
    bool contextReady = false;
    bool deviceReady = false;

    ~ContextAndDevice()
    {
        if (deviceReady)
            ma_device_uninit(&device);
        if (contextReady)
            ma_context_uninit(&context);
    }

    Status open(AudioBackend backend, ma_device_type type, ma_device_data_proc proc, void* user)
    {
        ma_backend null[] = {ma_backend_null};
        const ma_result rc = backend == AudioBackend::Null ? ma_context_init(null, 1, nullptr, &context)
                                                           : ma_context_init(nullptr, 0, nullptr, &context);
        if (rc != MA_SUCCESS)
            return Status::failure(QStringLiteral("The sound system could not be started (%1).")
                                       .arg(QString::fromLatin1(ma_result_description(rc))));
        contextReady = true;
        ma_device_config config = ma_device_config_init(type);
        if (type == ma_device_type_playback) {
            config.playback.format = ma_format_f32;
            config.playback.channels = kChannels;
        } else {
            config.capture.format = ma_format_f32;
            config.capture.channels = kChannels;
        }
        config.sampleRate = kSampleRate;
        config.periodSizeInMilliseconds = 20;
        config.dataCallback = proc;
        config.pUserData = user;
        const ma_result rd = ma_device_init(&context, &config, &device);
        if (rd != MA_SUCCESS)
            return Status::failure(type == ma_device_type_playback
                                       ? QStringLiteral("No sound output device is available (%1).")
                                             .arg(QString::fromLatin1(ma_result_description(rd)))
                                       : QStringLiteral("No microphone is available (%1).")
                                             .arg(QString::fromLatin1(ma_result_description(rd))));
        deviceReady = true;
        return Status::success();
    }
};

void playerProc(ma_device* device, void* output, const void* input, ma_uint32 frames)
{
    AudioPlayer::callback(device, output, input, frames);
}

void recorderProc(ma_device* device, void* output, const void* input, ma_uint32 frames)
{
    AudioRecorder::callback(device, output, input, frames);
}

} // namespace

namespace {
qint64 steadyNowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
} // namespace

AudioBackend defaultBackend()
{
    return qEnvironmentVariable("CF_AUDIO_BACKEND").compare(QLatin1String("null"), Qt::CaseInsensitive) == 0
               ? AudioBackend::Null
               : AudioBackend::Default;
}

// --------------------------------------------------------------------------
// Player
// --------------------------------------------------------------------------

struct AudioPlayer::State {
    SceneAudio audio;
    double fps = 24;
    qint64 startSample = 0;
    QHash<QString, AudioBufferPtr> sounds;
    BufferLookup lookup;
};

struct AudioPlayer::Device : ContextAndDevice {};

AudioPlayer::AudioPlayer(AudioBackend backend, QObject* parent)
    : QObject(parent)
    , m_backend(backend)
{
}

AudioPlayer::~AudioPlayer()
{
    stop();
    m_device.reset();
}

Status AudioPlayer::ensureDevice()
{
    if (m_device)
        return Status::success();
    auto device = std::make_unique<Device>();
    if (auto st = device->open(m_backend, ma_device_type_playback,
                               &playerProc, this);
        !st.ok())
        return st;
    m_device = std::move(device);
    return Status::success();
}

void AudioPlayer::callback(void* device, void* output, const void*, unsigned int frames)
{
    auto* self = static_cast<AudioPlayer*>(static_cast<ma_device*>(device)->pUserData);
    auto* out = static_cast<float*>(output);
    std::fill(out, out + qint64(frames) * kChannels, 0.0f);
    const State* state = self->m_state.get();
    const qint64 played = self->m_played.load(std::memory_order_relaxed);
    if (played == 0)
        self->m_firstCallbackNs.store(steadyNowNs());
    if (state) {
        mixScene(state->audio, state->fps, state->lookup, state->startSample + played, out, frames);
        limit(out, qint64(frames) * kChannels);
    }
    self->m_played.store(played + frames, std::memory_order_relaxed);
}

Status AudioPlayer::play(const SceneAudio& audio, double fps, double startFrame, QHash<QString, AudioBufferPtr> sounds)
{
    stop();
    if (auto st = ensureDevice(); !st.ok())
        return st;
    auto state = std::make_shared<State>();
    state->audio = audio;
    state->fps = std::max(1.0, fps);
    state->startSample = sampleForFrame(std::max(0.0, startFrame), state->fps);
    state->sounds = std::move(sounds);
    const State* raw = state.get();
    state->lookup = [raw](const QString& id) { return raw->sounds.value(id); };
    m_state = std::move(state); // the device is stopped: no callback is running
    m_played = 0;
    m_firstCallbackNs = 0;
    m_stoppedElapsed = 0;
    if (ma_device_start(&m_device->device) != MA_SUCCESS) {
        m_state.reset();
        return Status::failure(QStringLiteral("The sound device could not be started."));
    }
    m_playing = true;
    return Status::success();
}

void AudioPlayer::stop()
{
    if (m_device && m_playing) {
        ma_device_stop(&m_device->device); // waits for the callback to return
        m_stoppedElapsed = elapsedSeconds();
    }
    m_playing = false;
}

double AudioPlayer::elapsedSeconds() const
{
    if (!m_playing)
        return m_stoppedElapsed;
    const qint64 start = m_firstCallbackNs.load();
    return start == 0 ? 0.0 : std::max<qint64>(0, steadyNowNs() - start) / 1e9;
}

QString AudioPlayer::deviceName() const
{
    if (!m_device)
        return {};
    char name[256] = {};
    size_t length = 0;
    if (ma_device_get_name(&m_device->device, ma_device_type_playback, name, sizeof(name), &length) != MA_SUCCESS)
        return {};
    return QString::fromUtf8(name, qsizetype(length));
}

// --------------------------------------------------------------------------
// Recorder
// --------------------------------------------------------------------------

struct AudioRecorder::Impl : ContextAndDevice {
    std::mutex mutex;
    std::vector<float> pending; ///< Filled by the callback, emptied by flush()
    std::atomic<float> level{0.0f};
    std::unique_ptr<WavWriter> writer;
    QString path;
    QTimer* timer = nullptr;
};

AudioRecorder::AudioRecorder(AudioBackend backend, QObject* parent)
    : QObject(parent)
    , m_backend(backend)
{
}

AudioRecorder::~AudioRecorder() { cancel(); }

void AudioRecorder::callback(void* device, void*, const void* input, unsigned int frames)
{
    auto* self = static_cast<AudioRecorder*>(static_cast<ma_device*>(device)->pUserData);
    Impl* d = self->d.get();
    const auto* in = static_cast<const float*>(input);
    const qint64 count = qint64(frames) * kChannels;
    float peak = 0.0f;
    for (qint64 i = 0; i < count; ++i)
        peak = std::max(peak, std::abs(in[i]));
    float old = d->level.load();
    while (peak > old && !d->level.compare_exchange_weak(old, peak)) {
    }
    std::lock_guard lock(d->mutex);
    d->pending.insert(d->pending.end(), in, in + count);
}

Status AudioRecorder::start(const QString& wavPath)
{
    cancel();
    d = std::make_unique<Impl>();
    d->path = wavPath;
    d->writer = std::make_unique<WavWriter>(wavPath);
    if (auto st = d->writer->open(); !st.ok()) {
        d.reset();
        return st;
    }
    if (auto st = d->open(m_backend, ma_device_type_capture,
                          &recorderProc, this);
        !st.ok()) {
        d.reset();
        return st;
    }
    if (ma_device_start(&d->device) != MA_SUCCESS) {
        d.reset();
        return Status::failure(QStringLiteral("The microphone could not be started."));
    }
    d->timer = new QTimer(this);
    connect(d->timer, &QTimer::timeout, this, &AudioRecorder::flush);
    d->timer->start(100);
    m_recording = true;
    return Status::success();
}

void AudioRecorder::flush()
{
    if (!d || !d->writer)
        return;
    std::vector<float> chunk;
    {
        std::lock_guard lock(d->mutex);
        chunk.swap(d->pending);
    }
    if (chunk.empty())
        return;
    if (auto st = d->writer->write(chunk.data(), qint64(chunk.size()) / kChannels); !st.ok()) {
        cancel();
        emit failed(st.error());
    }
}

Result<QString> AudioRecorder::stop()
{
    if (!d)
        return Status::failure(QStringLiteral("Nothing is being recorded."));
    ma_device_stop(&d->device);
    flush();
    if (!d)
        return Status::failure(QStringLiteral("The recording could not be written."));
    Status st = d->writer->finish();
    const QString path = d->path;
    delete d->timer;
    d.reset();
    m_recording = false;
    if (!st.ok())
        return st;
    return path;
}

void AudioRecorder::cancel()
{
    if (!d)
        return;
    if (d->deviceReady)
        ma_device_stop(&d->device);
    delete d->timer;
    d.reset(); // the unfinished WAV (.part) is removed by WavWriter
    m_recording = false;
}

qint64 AudioRecorder::recordedMs() const
{
    if (!d || !d->writer)
        return 0;
    qint64 frames = d->writer->framesWritten();
    {
        std::lock_guard lock(const_cast<Impl*>(d.get())->mutex);
        frames += qint64(d->pending.size()) / kChannels;
    }
    return frames * 1000 / kSampleRate;
}

float AudioRecorder::takeLevel() { return d ? d->level.exchange(0.0f) : 0.0f; }

} // namespace cf::audio
