#include "core/audio/AudioCache.h"

#include <QFileInfo>

namespace cf::audio {

namespace {
qint64 sizeOf(const AudioBufferPtr& b) { return b ? qint64(b->samples.size() * sizeof(float)) : 0; }
} // namespace

AudioCache::AudioCache(PathResolver resolver, qint64 maxBytes, QObject* parent)
    : QObject(parent)
    , m_resolver(std::move(resolver))
    , m_maxBytes(maxBytes)
{
    m_pool.setMaxThreadCount(2);
}

AudioCache::~AudioCache()
{
    *m_cancel = true;
    m_pool.clear();
    m_pool.waitForDone();
}

void AudioCache::setFfmpegPath(const QString& path)
{
    if (path == m_ffmpeg)
        return;
    m_ffmpeg = path;
    // Sounds that failed only because FFmpeg was missing get another chance.
    for (auto it = m_entries.begin(); it != m_entries.end();) {
        if (!it->buffer && !it->loading)
            it = m_entries.erase(it);
        else
            ++it;
    }
}

AudioBufferPtr AudioCache::buffer(const QString& assetId)
{
    if (assetId.isEmpty())
        return {}; // placeholder clip: nothing to play
    auto it = m_entries.find(assetId);
    if (it != m_entries.end()) {
        it->lastUse = ++m_clock;
        return it->buffer;
    }
    const QString path = m_resolver ? m_resolver(assetId) : QString();
    Entry& e = m_entries[assetId];
    e.lastUse = ++m_clock;
    if (path.isEmpty()) {
        e.error = tr("The sound file is missing.");
        emit failed(assetId, e.error);
        return nullptr;
    }
    e.loading = true;
    const QString ffmpeg = m_ffmpeg;
    const auto cancel = m_cancel;
    const quint64 generation = m_generation;
    m_pool.start([this, assetId, path, ffmpeg, cancel, generation] {
        auto result = decodeAudioFile(path, ffmpeg, cancel.get());
        if (*cancel)
            return;
        // Posted to the cache's thread; the destructor waits for this task,
        // so `this` is still alive here.
        QMetaObject::invokeMethod(
            this, [this, assetId, result = std::move(result), generation]() mutable {
                store(assetId, std::move(result), generation);
            },
            Qt::QueuedConnection);
    });
    return nullptr;
}

Result<AudioBufferPtr> AudioCache::load(const QString& assetId)
{
    if (assetId.isEmpty())
        return Status::failure(QStringLiteral("The clip has no sound yet."));
    auto it = m_entries.find(assetId);
    if (it != m_entries.end() && it->buffer) {
        it->lastUse = ++m_clock;
        return it->buffer;
    }
    const QString path = m_resolver ? m_resolver(assetId) : QString();
    if (path.isEmpty())
        return Status::failure(tr("The sound file is missing."));
    auto result = decodeAudioFile(path, m_ffmpeg);
    if (!result.ok())
        return result.status();
    // A background decode of the same file may still be running: its result
    // replaces this one harmlessly (same content).
    store(assetId, std::move(result), m_generation);
    return m_entries.value(assetId).buffer;
}

void AudioCache::store(const QString& assetId, Result<AudioBuffer> result, quint64 generation)
{
    if (generation != m_generation)
        return;
    Entry& e = m_entries[assetId];
    e.loading = false;
    e.lastUse = ++m_clock;
    if (!result.ok()) {
        e.error = result.error();
        emit failed(assetId, e.error);
        return;
    }
    m_bytes -= sizeOf(e.buffer);
    auto buffer = std::make_shared<AudioBuffer>(std::move(result.value()));
    e.peaks = computePeaks(*buffer, kSamplesPerPeak);
    e.buffer = std::move(buffer);
    e.error.clear();
    m_bytes += sizeOf(e.buffer);
    evict();
    emit loaded(assetId);
}

void AudioCache::evict()
{
    while (m_bytes > m_maxBytes) {
        QString oldest;
        quint64 oldestUse = std::numeric_limits<quint64>::max();
        for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
            if (it->buffer && it->lastUse < oldestUse) {
                oldest = it.key();
                oldestUse = it->lastUse;
            }
        }
        if (oldest.isEmpty() || m_entries.value(oldest).lastUse == m_clock)
            return; // never drop the sound that was just used
        m_bytes -= sizeOf(m_entries.value(oldest).buffer);
        m_entries.remove(oldest);
    }
}

const std::vector<float>* AudioCache::peaks(const QString& assetId) const
{
    auto it = m_entries.constFind(assetId);
    return (it != m_entries.cend() && it->buffer) ? &it->peaks : nullptr;
}

bool AudioCache::isLoading(const QString& assetId) const { return m_entries.value(assetId).loading; }

QString AudioCache::error(const QString& assetId) const { return m_entries.value(assetId).error; }

void AudioCache::forget(const QString& assetId)
{
    auto it = m_entries.find(assetId);
    if (it == m_entries.end())
        return;
    m_bytes -= sizeOf(it->buffer);
    m_entries.erase(it);
}

void AudioCache::clear()
{
    ++m_generation;
    m_entries.clear();
    m_bytes = 0;
}

} // namespace cf::audio
