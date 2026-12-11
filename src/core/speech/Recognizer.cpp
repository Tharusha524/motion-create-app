#include "core/speech/Recognizer.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>

#include <algorithm>
#include <cstring>
#include <cmath>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

#include <whisper.h>

namespace cf::speech {

QString Transcript::text() const
{
    QStringList parts;
    for (const TranscriptSegment& s : segments) {
        const QString t = s.text.simplified();
        if (!t.isEmpty())
            parts << t;
    }
    return parts.join(QLatin1Char(' '));
}

std::vector<float> toMono16k(const audio::AudioBuffer& sound, qint64 inMs, qint64 lengthMs)
{
    constexpr int kRatio = audio::kSampleRate / 16000; // 3
    const qint64 frames = sound.frameCount();
    const qint64 from = std::clamp<qint64>(inMs * audio::kSampleRate / 1000, 0, frames);
    const qint64 to = lengthMs > 0 ? std::clamp<qint64>(from + lengthMs * audio::kSampleRate / 1000, from, frames)
                                   : frames;
    std::vector<float> out;
    out.reserve(size_t((to - from) / kRatio + 1));
    for (qint64 f = from; f + kRatio <= to; f += kRatio) {
        // Averaging three frames is enough of a low-pass for speech.
        float sum = 0;
        for (int i = 0; i < kRatio; ++i)
            sum += sound.samples[size_t(f + i) * 2] + sound.samples[size_t(f + i) * 2 + 1];
        out.push_back(sum / float(2 * kRatio));
    }
    return out;
}

// --------------------------------------------------------------------------
// whisper.dll, loaded at run time
// --------------------------------------------------------------------------

struct WhisperRecognizer::Runtime {
#ifdef Q_OS_WIN
    HMODULE library = nullptr;
#endif
    const char* (*version)() = nullptr;
    whisper_context_params* (*contextDefaults)() = nullptr;
    void (*freeContextParams)(whisper_context_params*) = nullptr;
    whisper_context* (*initFromFile)(const char*, whisper_context_params) = nullptr;
    whisper_full_params* (*fullDefaults)(whisper_sampling_strategy) = nullptr;
    void (*freeParams)(whisper_full_params*) = nullptr;
    int (*full)(whisper_context*, whisper_full_params, const float*, int) = nullptr;
    int (*segments)(whisper_context*) = nullptr;
    const char* (*segmentText)(whisper_context*, int) = nullptr;
    int64_t (*segmentT0)(whisper_context*, int) = nullptr;
    int64_t (*segmentT1)(whisper_context*, int) = nullptr;
    int (*langId)(whisper_context*) = nullptr;
    const char* (*langStr)(int) = nullptr;
    void (*freeContext)(whisper_context*) = nullptr;
    void (*logSet)(ggml_log_callback, void*) = nullptr;

    whisper_context* context = nullptr;
    QString contextModel;

    ~Runtime() { close(); }

    void close()
    {
        if (context && freeContext)
            freeContext(context);
        context = nullptr;
        contextModel.clear();
    }

    Status load(const QString& dll)
    {
#ifdef Q_OS_WIN
        library = LoadLibraryExW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(dll).utf16()), nullptr,
                                 LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!library)
            return Status::failure(QStringLiteral("whisper.cpp could not be loaded from %1.").arg(dll));
        bool ok = true;
        auto resolve = [&](auto& fn, const char* name) {
            fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(GetProcAddress(library, name));
            ok = ok && fn != nullptr;
        };
        resolve(version, "whisper_version");
        resolve(contextDefaults, "whisper_context_default_params_by_ref");
        resolve(freeContextParams, "whisper_free_context_params");
        resolve(initFromFile, "whisper_init_from_file_with_params");
        resolve(fullDefaults, "whisper_full_default_params_by_ref");
        resolve(freeParams, "whisper_free_params");
        resolve(full, "whisper_full");
        resolve(segments, "whisper_full_n_segments");
        resolve(segmentText, "whisper_full_get_segment_text");
        resolve(segmentT0, "whisper_full_get_segment_t0");
        resolve(segmentT1, "whisper_full_get_segment_t1");
        resolve(langId, "whisper_full_lang_id");
        resolve(langStr, "whisper_lang_str");
        resolve(freeContext, "whisper_free");
        resolve(logSet, "whisper_log_set");
        if (!ok)
            return Status::failure(QStringLiteral("%1 is not a whisper.cpp library this version can use.")
                                       .arg(QFileInfo(dll).fileName()));
        // The parameter structs are passed by value, so their layout must
        // match the vendored header (1.9).
        const QString v = QString::fromLatin1(version());
        if (!v.startsWith(QLatin1String("1.9.")))
            return Status::failure(QStringLiteral("whisper.cpp %1 is not supported; use version 1.9.").arg(v));
        logSet([](ggml_log_level, const char*, void*) {}, nullptr); // keep the console quiet
        return Status::success();
#else
        Q_UNUSED(dll);
        return Status::failure(QStringLiteral("Speech recognition needs Windows for now."));
#endif
    }

    Status open(const QString& modelFile)
    {
        if (context && contextModel == modelFile)
            return Status::success();
        close(); // one model in memory at a time
        whisper_context_params* params = contextDefaults();
        params->use_gpu = false;
        context = initFromFile(QDir::toNativeSeparators(modelFile).toUtf8().constData(), *params);
        freeContextParams(params);
        if (!context)
            return Status::failure(QStringLiteral("The recognition model could not be opened (is it a whisper.cpp "
                                                  "model?)."));
        contextModel = modelFile;
        return Status::success();
    }
};

namespace {

/// whisper.cpp model files start with "ggml" (stored as "lmgg"), the model
/// sizes and the mel filters. whisper.dll stops the whole program on a header
/// it does not understand, so files are checked before they are offered.
bool isWhisperModel(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() < 8LL * 1024 * 1024)
        return false;
    const QByteArray head = f.read(4 + 13 * 4);
    if (head.size() < 4 + 13 * 4 || !head.startsWith("lmgg"))
        return false;
    qint32 v[13];
    std::memcpy(v, head.constData() + 4, sizeof v);
    const auto [vocab, audioCtx, audioState, audioHeads, audioLayers, textCtx, textState, textHeads, textLayers, mels,
                ftype, filterMels, fft] = v;
    auto in = [](qint32 x, qint32 lo, qint32 hi) { return x >= lo && x <= hi; };
    // ggml_ftype values whisper.cpp maps to a weight type (not 4, 5, 6).
    const qint32 type = ftype % 1000;
    const bool knownType = in(ftype, 0, 100000) && (in(type, 0, 3) || in(type, 7, 24));
    return in(vocab, 1000, 1000000) && in(audioCtx, 1, 100000) && in(textCtx, 1, 100000) &&
           in(audioState, 32, 16384) && in(textState, 32, 16384) && in(audioHeads, 1, 256) &&
           in(textHeads, 1, 256) && audioState % audioHeads == 0 && textState % textHeads == 0 &&
           in(audioLayers, 1, 256) && in(textLayers, 1, 256) && (mels == 80 || mels == 128) &&
           filterMels == mels && in(fft, 1, 4096) && knownType &&
           f.size() > 4 + 13 * 4 + qint64(filterMels) * fft * 4;
}

} // namespace

WhisperRecognizer::WhisperRecognizer(QString modelsDir, QString runtimeDir)
    : m_dir(std::move(modelsDir)), m_runtimeDir(std::move(runtimeDir))
{
    refresh();
}

WhisperRecognizer::~WhisperRecognizer() = default;

QString WhisperRecognizer::modelsDirectory() const
{
    std::lock_guard lock(m_mutex);
    return m_dir;
}

void WhisperRecognizer::setModelsDirectory(const QString& dir)
{
    {
        std::lock_guard lock(m_mutex);
        m_dir = dir;
    }
    refresh();
}

void WhisperRecognizer::setRuntimeDirectory(const QString& dir)
{
    std::lock_guard lock(m_mutex);
    if (m_runtimeDir == dir)
        return;
    m_runtimeDir = dir;
    m_runtime.reset();
}

QString WhisperRecognizer::findRuntime() const
{
    QStringList dirs;
    if (!m_runtimeDir.isEmpty())
        dirs << m_runtimeDir;
    const QString app = QCoreApplication::applicationDirPath();
    dirs << QDir(app).filePath(QStringLiteral("whisper")) << app;
    for (const QString& d : dirs) {
        const QString dll = QDir(d).filePath(QStringLiteral("whisper.dll"));
        if (QFileInfo(dll).isFile())
            return QFileInfo(dll).absoluteFilePath();
    }
    return {};
}

QString WhisperRecognizer::runtimeFile() const
{
    std::lock_guard lock(m_mutex);
    return findRuntime();
}

QString WhisperRecognizer::unavailableReason() const
{
    std::lock_guard lock(m_mutex);
    if (m_models.isEmpty())
        return QStringLiteral("No speech recognition models are installed. See Settings → Speech recognition.");
    if (findRuntime().isEmpty())
        return QStringLiteral("Speech recognition needs whisper.cpp (whisper.dll). Choose its folder in Settings → "
                              "Speech recognition.");
    return {};
}

void WhisperRecognizer::refresh()
{
    std::lock_guard lock(m_mutex);
    m_models.clear();
    if (m_runtime)
        m_runtime->close();
    if (m_dir.isEmpty())
        return;
    const QDir root(m_dir);
    auto add = [this](const QString& id, const QString& name, const QString& file, const QJsonObject& info) {
        if (!isWhisperModel(file))
            return;
        RecognitionModel m;
        m.id = QStringLiteral("whisper:") + id;
        m.name = info.value(QStringLiteral("name")).toString(name).left(80);
        m.file = QFileInfo(file).absoluteFilePath();
        m.language = info.value(QStringLiteral("language")).toString().left(20);
        if (m.language.isEmpty() && name.contains(QLatin1String(".en")))
            m.language = QStringLiteral("en");
        m.licence = info.value(QStringLiteral("licence")).toString(info.value(QStringLiteral("license")).toString());
        if (m.licence.isEmpty())
            m.licence = QStringLiteral("Not stated — check before sharing");
        m.sizeBytes = QFileInfo(file).size();
        m.memoryBytes = m.sizeBytes + m.sizeBytes / 3 + 200LL * 1024 * 1024; // weights + working memory
        m_models << m;
    };
    for (const QFileInfo& f : root.entryInfoList({QStringLiteral("*.bin")}, QDir::Files, QDir::Name))
        add(f.fileName(), f.completeBaseName(), f.absoluteFilePath(), {});
    for (const QString& sub : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const QDir dir(root.filePath(sub));
        const QString file = dir.filePath(QStringLiteral("model.bin"));
        if (!QFileInfo(file).isFile())
            continue;
        QJsonObject info;
        QFile json(dir.filePath(QStringLiteral("model.json")));
        if (json.size() < 1024 * 1024 && json.open(QIODevice::ReadOnly))
            info = QJsonDocument::fromJson(json.readAll()).object();
        add(sub, sub, file, info);
    }
}

QList<RecognitionModel> WhisperRecognizer::models() const
{
    std::lock_guard lock(m_mutex);
    return m_models;
}

void WhisperRecognizer::unload()
{
    std::lock_guard lock(m_mutex);
    if (m_runtime)
        m_runtime->close();
}

Result<Transcript> WhisperRecognizer::transcribe(const QString& modelId, const std::vector<float>& mono16k,
                                                 const QString& language, const std::atomic_bool* cancel)
{
    using R = Result<Transcript>;
    std::lock_guard lock(m_mutex);
    auto model = std::find_if(m_models.begin(), m_models.end(), [&](const RecognitionModel& m) { return m.id == modelId; });
    if (model == m_models.end())
        return R::failure(QStringLiteral("The recognition model \"%1\" is not installed.").arg(modelId));
    if (mono16k.size() < 1600)
        return R::failure(QStringLiteral("The sound is too short to recognise."));
    if (!m_runtime) {
        const QString dll = findRuntime();
        if (dll.isEmpty())
            return R::failure(QStringLiteral("Speech recognition needs whisper.cpp (whisper.dll). Choose its folder "
                                             "in Settings → Speech recognition."));
        auto runtime = std::make_unique<Runtime>();
        if (auto st = runtime->load(dll); !st.ok())
            return R::failure(st.error());
        m_runtime = std::move(runtime);
    }
    if (auto st = m_runtime->open(model->file); !st.ok())
        return R::failure(st.error());

    const QByteArray lang = (language.isEmpty() ? QStringLiteral("auto") : language).toLatin1();
    whisper_full_params* params = m_runtime->fullDefaults(WHISPER_SAMPLING_GREEDY);
    params->n_threads = std::clamp(QThread::idealThreadCount() - 1, 1, 8);
    params->language = lang.constData();
    params->translate = false;
    params->no_context = true;
    params->print_progress = false;
    params->print_realtime = false;
    params->print_special = false;
    params->print_timestamps = false;
    params->abort_callback = [](void* data) { return data && static_cast<const std::atomic_bool*>(data)->load(); };
    params->abort_callback_user_data = const_cast<std::atomic_bool*>(cancel);
    const int rc = m_runtime->full(m_runtime->context, *params, mono16k.data(), int(mono16k.size()));
    m_runtime->freeParams(params);
    if (cancel && cancel->load())
        return R::failure(QStringLiteral("Cancelled."));
    if (rc != 0)
        return R::failure(QStringLiteral("Speech recognition failed (%1).").arg(rc));

    Transcript t;
    const int n = m_runtime->segments(m_runtime->context);
    for (int i = 0; i < n; ++i) {
        TranscriptSegment s;
        s.startMs = m_runtime->segmentT0(m_runtime->context, i) * 10; // whisper counts in 10 ms
        s.endMs = m_runtime->segmentT1(m_runtime->context, i) * 10;
        s.text = QString::fromUtf8(m_runtime->segmentText(m_runtime->context, i)).trimmed();
        // Sounds without speech come back as "[BLANK_AUDIO]", "(music)" …
        if (s.text.startsWith(QLatin1Char('[')) || (s.text.startsWith(QLatin1Char('(')) && s.text.endsWith(QLatin1Char(')'))))
            continue;
        if (!s.text.isEmpty())
            t.segments << s;
    }
    if (const char* l = m_runtime->langStr(m_runtime->langId(m_runtime->context)))
        t.language = QString::fromLatin1(l);
    return t;
}

} // namespace cf::speech
