#pragma once

#include "core/audio/AudioBuffer.h"

#include <QHash>
#include <QObject>
#include <QThreadPool>

#include <functional>
#include <memory>

namespace cf::audio {

/// Decoded sounds of a project's audio assets, shared by the Audio Studio,
/// playback and export.
///
/// buffer() never blocks: a sound that is not loaded yet starts decoding on
/// a worker thread and loaded() follows. Waveform peaks are computed at the
/// same time. Least recently used sounds are dropped above the memory limit
/// (a sound that is still in use elsewhere stays alive through its
/// shared pointer).
class AudioCache : public QObject {
    Q_OBJECT

public:
    /// Absolute file path of an asset, or empty if it does not exist.
    using PathResolver = std::function<QString(const QString& assetId)>;

    static constexpr int kSamplesPerPeak = 480; ///< 100 peaks per second

    explicit AudioCache(PathResolver resolver, qint64 maxBytes = 1024LL * 1024 * 1024, QObject* parent = nullptr);
    ~AudioCache() override;

    void setFfmpegPath(const QString& path);
    QString ffmpegPath() const { return m_ffmpeg; }

    /// The decoded sound, or null (then decoding starts unless it failed).
    AudioBufferPtr buffer(const QString& assetId);
    /// Decodes now if needed (blocks; for export preparation and tests).
    Result<AudioBufferPtr> load(const QString& assetId);
    /// Min/max pairs per kSamplesPerPeak frames, or null if not loaded.
    const std::vector<float>* peaks(const QString& assetId) const;
    bool isLoading(const QString& assetId) const;
    /// Why the sound could not be loaded (empty if it did not fail).
    QString error(const QString& assetId) const;

    /// Forgets a sound (e.g. its file was replaced) so it is read again.
    void forget(const QString& assetId);
    void clear();
    qint64 bytes() const { return m_bytes; }

signals:
    void loaded(const QString& assetId);
    void failed(const QString& assetId, const QString& error);

private:
    struct Entry {
        AudioBufferPtr buffer;
        std::vector<float> peaks;
        QString error;
        bool loading = false;
        quint64 lastUse = 0;
    };
    void store(const QString& assetId, Result<AudioBuffer> result, quint64 generation);
    void evict();

    PathResolver m_resolver;
    qint64 m_maxBytes;
    qint64 m_bytes = 0;
    QString m_ffmpeg;
    QHash<QString, Entry> m_entries;
    quint64 m_clock = 0;
    quint64 m_generation = 0; ///< Bumped by clear(): stale results are dropped
    QThreadPool m_pool;
    std::shared_ptr<std::atomic_bool> m_cancel = std::make_shared<std::atomic_bool>(false);
};

} // namespace cf::audio
