#include "core/speech/Speech.h"

#include "core/speech/VitsVoices.h"
#include "core/speech/WindowsVoices.h"

#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace cf::speech {

// --------------------------------------------------------------------------
// Registry
// --------------------------------------------------------------------------

SpeechRegistry::SpeechRegistry() = default;
SpeechRegistry::~SpeechRegistry() = default;

std::unique_ptr<SpeechRegistry> SpeechRegistry::createDefault(const QString& modelsDir, const QString& runtimePath)
{
    auto r = std::make_unique<SpeechRegistry>();
    r->addEngine(std::make_unique<WindowsVoices>());
    r->addEngine(std::make_unique<VitsVoices>(modelsDir, runtimePath));
    return r;
}

void SpeechRegistry::addEngine(std::unique_ptr<SpeechEngine> engine)
{
    std::lock_guard lock(m_mutex);
    m_engines.push_back(std::move(engine));
    m_voicesValid = false;
}

QStringList SpeechRegistry::engineIds() const
{
    std::lock_guard lock(m_mutex);
    QStringList ids;
    for (const auto& e : m_engines)
        ids << e->id();
    return ids;
}

SpeechEngine* SpeechRegistry::engine(const QString& engineId) const
{
    std::lock_guard lock(m_mutex);
    for (const auto& e : m_engines) {
        if (e->id() == engineId)
            return e.get();
    }
    return nullptr;
}

QString SpeechRegistry::engineName(const QString& engineId) const
{
    std::lock_guard lock(m_mutex);
    const SpeechEngine* e = engine(engineId);
    return e ? e->name() : QString();
}

QString SpeechRegistry::unavailableReason(const QString& engineId) const
{
    std::lock_guard lock(m_mutex);
    const SpeechEngine* e = engine(engineId);
    return e ? e->unavailableReason() : QStringLiteral("There is no speech engine \"%1\".").arg(engineId);
}

QList<Voice> SpeechRegistry::voices() const
{
    std::lock_guard lock(m_mutex);
    if (!m_voicesValid) {
        m_voices.clear();
        for (const auto& e : m_engines)
            m_voices << e->voices();
        m_voicesValid = true;
    }
    return m_voices;
}

std::optional<Voice> SpeechRegistry::voice(const QString& voiceId) const
{
    for (const Voice& v : voices()) {
        if (v.id == voiceId)
            return v;
    }
    return std::nullopt;
}

void SpeechRegistry::refresh()
{
    std::lock_guard work(m_work);
    std::lock_guard lock(m_mutex);
    for (const auto& e : m_engines)
        e->refresh();
    m_voicesValid = false;
}

Result<Speech> SpeechRegistry::speak(const QString& voiceId, const QString& text, const SpeechOptions& options,
                                     const std::atomic_bool* cancel)
{
    // Only m_work is held while speaking, so the voice list stays usable.
    const auto v = voice(voiceId);
    if (!v)
        return Result<Speech>::failure(QStringLiteral("The voice \"%1\" is not installed.").arg(voiceId));
    SpeechEngine* e = engine(v->engine);
    if (!e)
        return Result<Speech>::failure(QStringLiteral("The voice \"%1\" has no engine.").arg(v->name));
    if (const QString why = e->unavailableReason(); !why.isEmpty())
        return Result<Speech>::failure(why);
    const QString clean = cleanSpeechText(text);
    if (clean.isEmpty())
        return Result<Speech>::failure(QStringLiteral("There is nothing to say."));
    if (clean.size() > kMaxSpeechText)
        return Result<Speech>::failure(
            QStringLiteral("A line can have at most %1 characters.").arg(kMaxSpeechText));
    std::lock_guard work(m_work);
    SpeechOptions o = options;
    o.speed = std::isfinite(o.speed) ? std::clamp(o.speed, kMinSpeed, kMaxSpeed) : 1.0;
    auto spoken = e->speak(*v, clean, o, cancel);
    if (!spoken.ok())
        return spoken;
    if (cancel && cancel->load())
        return Result<Speech>::failure(QStringLiteral("Cancelled."));
    Speech s = std::move(spoken).value();
    if (s.sampleRate < 4000 || s.sampleRate > 192000)
        return Result<Speech>::failure(QStringLiteral("The voice made sound in an unusual format."));
    for (float& x : s.samples)
        x = std::isfinite(x) ? std::clamp(x, -1.0f, 1.0f) : 0.0f;
    trimSilence(s);
    if (s.isEmpty())
        return Result<Speech>::failure(QStringLiteral("The voice made no sound."));
    return s;
}

void SpeechRegistry::unload()
{
    std::lock_guard work(m_work);
    std::lock_guard lock(m_mutex);
    for (const auto& e : m_engines)
        e->unload();
}

// --------------------------------------------------------------------------
// Text and sound helpers
// --------------------------------------------------------------------------

QString cleanSpeechText(const QString& text)
{
    static const QRegularExpression brackets(QStringLiteral("\\([^)]*\\)|\\[[^\\]]*\\]|\\{[^}]*\\}"));
    static const QRegularExpression markup(QStringLiteral("[<>*_#~`|\\\\]"));
    static const QRegularExpression spaces(QStringLiteral("\\s+"));
    QString t = text;
    t.remove(brackets);
    t.replace(markup, QStringLiteral(" "));
    t.replace(spaces, QStringLiteral(" "));
    return t.trimmed();
}

QStringList splitSentences(const QString& text, int maxChars)
{
    maxChars = std::max(20, maxChars);
    static const QRegularExpression end(QStringLiteral("(?<=[.!?…।])\\s+"));
    QStringList out;
    for (QString sentence : text.split(end, Qt::SkipEmptyParts)) {
        sentence = sentence.trimmed();
        while (sentence.size() > maxChars) {
            // Cut at the last comma, then the last space, before the limit.
            qsizetype cut = sentence.lastIndexOf(QLatin1Char(','), maxChars - 1);
            if (cut < maxChars / 3)
                cut = sentence.lastIndexOf(QLatin1Char(' '), maxChars - 1);
            if (cut < maxChars / 3)
                cut = maxChars - 1;
            out << sentence.left(cut + 1).trimmed();
            sentence = sentence.mid(cut + 1).trimmed();
        }
        if (!sentence.isEmpty())
            out << sentence;
    }
    return out;
}

void trimSilence(Speech& speech, double threshold, int padMs)
{
    auto& s = speech.samples;
    const auto loud = [threshold](float x) { return std::abs(x) > threshold; };
    const auto first = std::find_if(s.begin(), s.end(), loud);
    if (first == s.end()) {
        s.clear();
        return;
    }
    const auto last = std::find_if(s.rbegin(), s.rend(), loud).base();
    const qsizetype pad = qsizetype(qint64(speech.sampleRate) * padMs / 1000);
    const qsizetype from = std::max<qsizetype>(0, (first - s.begin()) - pad);
    const qsizetype to = std::min<qsizetype>(qsizetype(s.size()), (last - s.begin()) + pad);
    s = std::vector<float>(s.begin() + from, s.begin() + to);
}

audio::AudioBuffer toAudioBuffer(const Speech& speech)
{
    audio::AudioBuffer out;
    if (speech.isEmpty() || speech.sampleRate <= 0)
        return out;
    const auto& in = speech.samples;
    const double step = double(speech.sampleRate) / audio::kSampleRate;
    const qint64 frames = qint64(std::floor(double(in.size() - 1) / step)) + 1;
    out.samples.resize(size_t(frames) * audio::kChannels);
    for (qint64 i = 0; i < frames; ++i) {
        // Linear interpolation is enough here: voices are made at a lower
        // rate than ours, so this only ever adds samples.
        const double pos = double(i) * step;
        const size_t a = size_t(pos);
        const size_t b = std::min(a + 1, in.size() - 1);
        const float f = float(pos - double(a));
        const float v = in[a] + (in[b] - in[a]) * f;
        out.samples[size_t(i) * 2] = v;
        out.samples[size_t(i) * 2 + 1] = v;
    }
    return out;
}

QMap<QString, QString> autoVoices(const QStringList& names, const QMap<QString, QString>& chosen,
                                  const QList<Voice>& voices, const QString& defaultVoice)
{
    QMap<QString, QString> out;
    if (voices.isEmpty())
        return out;
    const auto exists = [&voices](const QString& id) {
        return std::any_of(voices.begin(), voices.end(), [&id](const Voice& v) { return v.id == id; });
    };
    const QString narrator = exists(defaultVoice) ? defaultVoice : voices.first().id;
    QString language;
    for (const Voice& v : voices) {
        if (v.id == narrator)
            language = v.language.section(QLatin1Char('-'), 0, 0);
    }
    QStringList pool;
    for (const Voice& v : voices) {
        if (v.id != narrator && v.language.section(QLatin1Char('-'), 0, 0) == language)
            pool << v.id;
    }
    if (pool.isEmpty())
        pool << narrator;
    out.insert(QString(), exists(chosen.value(QString())) ? chosen.value(QString()) : narrator);
    int next = 0;
    for (const QString& name : names) {
        if (name.isEmpty() || out.contains(name))
            continue;
        if (exists(chosen.value(name)))
            out.insert(name, chosen.value(name));
        else
            out.insert(name, pool.at(next++ % pool.size()));
    }
    return out;
}

QString sizeText(qint64 bytes)
{
    if (bytes <= 0)
        return QStringLiteral("Part of Windows");
    if (bytes >= 1024LL * 1024 * 1024)
        return QStringLiteral("%1 GB").arg(double(bytes) / (1024.0 * 1024 * 1024), 0, 'f', 1);
    if (bytes >= 1024LL * 1024)
        return QStringLiteral("%1 MB").arg(std::llround(double(bytes) / (1024.0 * 1024)));
    return QStringLiteral("%1 KB").arg(std::max<qint64>(1, bytes / 1024));
}

} // namespace cf::speech
