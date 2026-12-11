#pragma once

#include "core/util/Result.h"

#include <QString>

#include <atomic>
#include <memory>
#include <vector>

namespace cf::audio {

/// Every sound is converted to this format when it is loaded, so mixing
/// never has to resample.
inline constexpr int kSampleRate = 48000;
inline constexpr int kChannels = 2;

/// Interleaved stereo float samples (-1..1) at kSampleRate.
struct AudioBuffer {
    std::vector<float> samples; ///< L R L R …

    qint64 frameCount() const { return qint64(samples.size()) / kChannels; }
    qint64 durationMs() const { return frameCount() * 1000 / kSampleRate; }
    bool isEmpty() const { return samples.empty(); }
};
using AudioBufferPtr = std::shared_ptr<const AudioBuffer>;

/// Smallest and largest sample per block of samplesPerPeak frames (both
/// channels), for drawing waveforms: [min0, max0, min1, max1, …].
std::vector<float> computePeaks(const AudioBuffer& buffer, int samplesPerPeak);

/// Decodes a sound file into the common format.
///
/// WAV, MP3 and FLAC are decoded with miniaudio. Other formats (OGG, the
/// sound of video files, …) need FFmpeg: pass the path of ffmpeg.exe, or
/// leave it empty to refuse them with a clear message. cancel may be null.
Result<AudioBuffer> decodeAudioFile(const QString& path, const QString& ffmpegPath = {},
                                    const std::atomic_bool* cancel = nullptr);

/// Writes 16-bit PCM WAV (stereo, kSampleRate) atomically.
Status writeWavFile(const QString& path, const AudioBuffer& buffer);

/// Writes a 16-bit stereo WAV file piece by piece (export, recording).
/// The header is completed by finish(); an unfinished file is removed.
class WavWriter {
public:
    explicit WavWriter(QString path, int sampleRate = kSampleRate, int channels = kChannels);
    ~WavWriter();
    WavWriter(const WavWriter&) = delete;
    WavWriter& operator=(const WavWriter&) = delete;

    Status open();
    /// frames = sample frames (one value per channel each).
    Status write(const float* interleaved, qint64 frames);
    Status finish();
    qint64 framesWritten() const { return m_frames; }

private:
    struct Impl;
    std::unique_ptr<Impl> d;
    QString m_path;
    int m_rate;
    int m_channels;
    qint64 m_frames = 0;
};

} // namespace cf::audio
