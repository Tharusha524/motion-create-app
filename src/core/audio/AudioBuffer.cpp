#include "core/audio/AudioBuffer.h"

#include "core/render/Ffmpeg.h"
#include <miniaudio.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QtEndian>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cf::audio {

std::vector<float> computePeaks(const AudioBuffer& buffer, int samplesPerPeak)
{
    std::vector<float> peaks;
    const qint64 frames = buffer.frameCount();
    if (frames == 0 || samplesPerPeak <= 0)
        return peaks;
    peaks.reserve(size_t((frames / samplesPerPeak + 1) * 2));
    const float* s = buffer.samples.data();
    for (qint64 start = 0; start < frames; start += samplesPerPeak) {
        const qint64 end = std::min(frames, start + samplesPerPeak);
        float lo = 0.0f;
        float hi = 0.0f;
        for (qint64 i = start * kChannels; i < end * kChannels; ++i) {
            lo = std::min(lo, s[i]);
            hi = std::max(hi, s[i]);
        }
        peaks.push_back(lo);
        peaks.push_back(hi);
    }
    return peaks;
}

namespace {

bool miniaudioCanDecode(const QString& path)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    return ext == QLatin1String("wav") || ext == QLatin1String("mp3") || ext == QLatin1String("flac");
}

Result<AudioBuffer> decodeWithMiniaudio(const QString& path, const std::atomic_bool* cancel)
{
    ma_decoder_config config = ma_decoder_config_init(ma_format_f32, kChannels, kSampleRate);
    ma_decoder decoder;
    const std::wstring wide = QDir::toNativeSeparators(path).toStdWString();
    if (ma_decoder_init_file_w(wide.c_str(), &config, &decoder) != MA_SUCCESS)
        return Status::failure(QStringLiteral("\"%1\" could not be read as sound.").arg(QFileInfo(path).fileName()));

    AudioBuffer buffer;
    ma_uint64 expected = 0;
    if (ma_decoder_get_length_in_pcm_frames(&decoder, &expected) == MA_SUCCESS && expected > 0 &&
        expected < ma_uint64(kSampleRate) * 60 * 60 * 6)
        buffer.samples.reserve(size_t(expected) * kChannels);

    constexpr ma_uint64 kChunk = 16384;
    std::vector<float> chunk(kChunk * kChannels);
    for (;;) {
        if (cancel && *cancel) {
            ma_decoder_uninit(&decoder);
            return Status::failure(QStringLiteral("Cancelled."));
        }
        ma_uint64 read = 0;
        const ma_result r = ma_decoder_read_pcm_frames(&decoder, chunk.data(), kChunk, &read);
        buffer.samples.insert(buffer.samples.end(), chunk.begin(), chunk.begin() + qsizetype(read * kChannels));
        if (r != MA_SUCCESS || read < kChunk)
            break;
    }
    ma_decoder_uninit(&decoder);
    if (buffer.isEmpty())
        return Status::failure(QStringLiteral("\"%1\" contains no sound.").arg(QFileInfo(path).fileName()));
    return buffer;
}

Result<AudioBuffer> decodeWithFfmpeg(const QString& path, const QString& ffmpegPath, const std::atomic_bool* cancel)
{
    auto out = ffmpeg::run(ffmpegPath,
                           {QStringLiteral("-hide_banner"), QStringLiteral("-nostdin"), QStringLiteral("-v"),
                            QStringLiteral("error"), QStringLiteral("-i"), QDir::toNativeSeparators(path),
                            QStringLiteral("-vn"), QStringLiteral("-f"), QStringLiteral("f32le"), QStringLiteral("-ac"),
                            QString::number(kChannels), QStringLiteral("-ar"), QString::number(kSampleRate),
                            QStringLiteral("-")},
                           cancel);
    if (!out.ok())
        return out.status();
    const QByteArray& bytes = out.value();
    AudioBuffer buffer;
    const qsizetype frames = bytes.size() / qsizetype(sizeof(float) * kChannels);
    buffer.samples.resize(size_t(frames) * kChannels);
    std::memcpy(buffer.samples.data(), bytes.constData(), buffer.samples.size() * sizeof(float));
    if (buffer.isEmpty())
        return Status::failure(QStringLiteral("\"%1\" contains no sound.").arg(QFileInfo(path).fileName()));
    return buffer;
}

void putLe16(char* p, quint16 v) { qToLittleEndian(v, p); }
void putLe32(char* p, quint32 v) { qToLittleEndian(v, p); }

QByteArray wavHeader(int rate, int channels, quint32 dataBytes)
{
    QByteArray h(44, '\0');
    char* p = h.data();
    std::memcpy(p, "RIFF", 4);
    putLe32(p + 4, 36 + dataBytes);
    std::memcpy(p + 8, "WAVEfmt ", 8);
    putLe32(p + 16, 16);
    putLe16(p + 20, 1); // PCM
    putLe16(p + 22, quint16(channels));
    putLe32(p + 24, quint32(rate));
    putLe32(p + 28, quint32(rate * channels * 2));
    putLe16(p + 32, quint16(channels * 2));
    putLe16(p + 34, 16);
    std::memcpy(p + 36, "data", 4);
    putLe32(p + 40, dataBytes);
    return h;
}

QByteArray toPcm16(const float* samples, qint64 count)
{
    QByteArray pcm(qsizetype(count * 2), Qt::Uninitialized);
    auto* out = reinterpret_cast<qint16*>(pcm.data());
    for (qint64 i = 0; i < count; ++i) {
        const float v = std::clamp(samples[i], -1.0f, 1.0f);
        out[i] = qToLittleEndian(qint16(std::lround(v * 32767.0f)));
    }
    return pcm;
}

} // namespace

Result<AudioBuffer> decodeAudioFile(const QString& path, const QString& ffmpegPath, const std::atomic_bool* cancel)
{
    if (!QFileInfo::exists(path))
        return Status::failure(QStringLiteral("The sound file \"%1\" is missing.").arg(QFileInfo(path).fileName()));
    if (miniaudioCanDecode(path)) {
        auto r = decodeWithMiniaudio(path, cancel);
        if (r.ok() || ffmpegPath.isEmpty() || (cancel && *cancel))
            return r;
    }
    if (ffmpegPath.isEmpty()) {
        return Status::failure(QStringLiteral("\"%1\" needs FFmpeg to be read (only WAV, MP3 and FLAC work without it).")
                                   .arg(QFileInfo(path).fileName()));
    }
    return decodeWithFfmpeg(path, ffmpegPath, cancel);
}

Status writeWavFile(const QString& path, const AudioBuffer& buffer)
{
    WavWriter w(path);
    if (auto st = w.open(); !st.ok())
        return st;
    if (auto st = w.write(buffer.samples.data(), buffer.frameCount()); !st.ok())
        return st;
    return w.finish();
}

// --------------------------------------------------------------------------

struct WavWriter::Impl {
    QFile file;
    bool finished = false;
};

WavWriter::WavWriter(QString path, int sampleRate, int channels)
    : d(std::make_unique<Impl>())
    , m_path(std::move(path))
    , m_rate(sampleRate)
    , m_channels(channels)
{
}

WavWriter::~WavWriter()
{
    if (d->file.isOpen())
        d->file.close();
    if (!d->finished)
        QFile::remove(m_path + QStringLiteral(".part"));
}

Status WavWriter::open()
{
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    d->file.setFileName(m_path + QStringLiteral(".part"));
    if (!d->file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return Status::failure(QStringLiteral("Cannot write \"%1\": %2").arg(m_path, d->file.errorString()));
    if (d->file.write(wavHeader(m_rate, m_channels, 0)) != 44)
        return Status::failure(QStringLiteral("Cannot write \"%1\": %2").arg(m_path, d->file.errorString()));
    m_frames = 0;
    return Status::success();
}

Status WavWriter::write(const float* interleaved, qint64 frames)
{
    if (!d->file.isOpen())
        return Status::failure(QStringLiteral("The sound file is not open."));
    if (frames <= 0)
        return Status::success();
    // A WAV file is limited to 4 GB.
    if ((m_frames + frames) * m_channels * 2 > 0xFFFFFFF0LL)
        return Status::failure(QStringLiteral("The sound is too long for a WAV file (4 GB)."));
    const QByteArray pcm = toPcm16(interleaved, frames * m_channels);
    if (d->file.write(pcm) != pcm.size())
        return Status::failure(QStringLiteral("Cannot write \"%1\": %2").arg(m_path, d->file.errorString()));
    m_frames += frames;
    return Status::success();
}

Status WavWriter::finish()
{
    if (!d->file.isOpen())
        return Status::failure(QStringLiteral("The sound file is not open."));
    const quint32 dataBytes = quint32(m_frames * m_channels * 2);
    if (!d->file.seek(0) || d->file.write(wavHeader(m_rate, m_channels, dataBytes)) != 44 || !d->file.flush())
        return Status::failure(QStringLiteral("Cannot write \"%1\": %2").arg(m_path, d->file.errorString()));
    d->file.close();
    QFile::remove(m_path);
    if (!QFile::rename(m_path + QStringLiteral(".part"), m_path))
        return Status::failure(QStringLiteral("Cannot create \"%1\".").arg(m_path));
    d->finished = true;
    return Status::success();
}

} // namespace cf::audio
