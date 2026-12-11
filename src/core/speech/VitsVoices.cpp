#include "core/speech/VitsVoices.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QThread>

#include <algorithm>
#include <cmath>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

#include <onnxruntime_c_api.h>

namespace cf::speech {

namespace {

constexpr int kOrtApiVersion = 16; // ONNX Runtime 1.16 or newer
constexpr qint64 kMaxVoiceJson = 4 * 1024 * 1024;
constexpr int kMaxTokens = 4000;

double jsonNumber(const QJsonObject& o, const char* key, double fallback, double lo, double hi)
{
    const double d = o.value(QLatin1String(key)).toDouble(fallback);
    return std::isfinite(d) ? std::clamp(d, lo, hi) : fallback;
}

} // namespace

// --------------------------------------------------------------------------
// Tokenizer
// --------------------------------------------------------------------------

Result<VitsTokenizer> VitsTokenizer::fromJson(const QJsonObject& json)
{
    using R = Result<VitsTokenizer>;
    VitsTokenizer t;
    const QJsonObject letters = json.value(QStringLiteral("letters")).toObject();
    for (auto it = letters.begin(); it != letters.end(); ++it) {
        if (it.key().size() != 1 || !it.value().isDouble())
            return R::failure(QStringLiteral("voice.json: \"letters\" must map single characters to numbers."));
        t.m_letters.insert(it.key().at(0), int64_t(it.value().toInteger()));
    }
    if (t.m_letters.isEmpty())
        return R::failure(QStringLiteral("voice.json has no \"letters\"."));
    for (const QJsonValue& d : json.value(QStringLiteral("drop")).toArray())
        t.m_drop << d.toString();
    t.m_drop.removeAll(QString());
    for (const QJsonValue& tableValue : json.value(QStringLiteral("romanize")).toArray()) {
        QList<QPair<QString, QString>> table;
        for (const QJsonValue& pair : tableValue.toArray()) {
            const QJsonArray p = pair.toArray();
            if (p.size() != 2 || p.at(0).toString().isEmpty())
                return R::failure(QStringLiteral("voice.json: \"romanize\" must hold [from, to] pairs."));
            table.append({p.at(0).toString(), p.at(1).toString()});
        }
        std::stable_sort(table.begin(), table.end(),
                         [](const auto& a, const auto& b) { return a.first.size() > b.first.size(); });
        t.m_tables << table;
    }
    t.m_addBlank = json.value(QStringLiteral("add_blank")).toBool();
    t.m_blank = json.value(QStringLiteral("blank")).toInteger();
    return t;
}

QString VitsTokenizer::romanize(const QString& text) const
{
    QString s = text;
    for (const QString& d : m_drop)
        s.remove(d);
    for (const auto& table : m_tables) {
        for (const auto& [from, to] : table)
            s.replace(from, to);
    }
    return s;
}

std::vector<int64_t> VitsTokenizer::tokens(const QString& text) const
{
    const QString s = romanize(text).toLower();
    std::vector<int64_t> ids;
    ids.reserve(size_t(s.size()) * 2 + 1);
    if (m_addBlank)
        ids.push_back(m_blank);
    for (const QChar c : s) {
        const auto it = m_letters.constFind(c);
        if (it == m_letters.constEnd())
            continue;
        ids.push_back(*it);
        if (m_addBlank)
            ids.push_back(m_blank);
    }
    return ids;
}

// --------------------------------------------------------------------------
// ONNX Runtime, loaded at run time
// --------------------------------------------------------------------------

struct VitsVoices::Model {
    Voice voice;
    QString modelFile;
    VitsTokenizer tokenizer;
    int sampleRate = 22050;
    float noise = 0.667f;
    float length = 1.0f;
    float noiseW = 0.8f;
};

struct VitsVoices::Runtime {
#ifdef Q_OS_WIN
    HMODULE library = nullptr;
#endif
    const OrtApi* api = nullptr;
    OrtEnv* env = nullptr;
    OrtMemoryInfo* memory = nullptr;
    OrtSession* session = nullptr;
    QString sessionModel; ///< modelFile of the loaded session

    ~Runtime()
    {
        closeSession();
        if (api && memory)
            api->ReleaseMemoryInfo(memory);
        if (api && env)
            api->ReleaseEnv(env);
        // The library stays loaded: unloading ONNX Runtime while its thread
        // pools wind down is not safe.
    }

    void closeSession()
    {
        if (api && session)
            api->ReleaseSession(session);
        session = nullptr;
        sessionModel.clear();
    }

    /// Takes the message of a failed call (and frees it).
    QString message(OrtStatus* status) const
    {
        const QString text = QString::fromUtf8(api->GetErrorMessage(status));
        api->ReleaseStatus(status);
        return text;
    }

    Status load(const QString& dll)
    {
#ifdef Q_OS_WIN
        library = LoadLibraryExW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(dll).utf16()), nullptr,
                                 LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!library)
            return Status::failure(QStringLiteral("ONNX Runtime could not be loaded from %1.").arg(dll));
        using GetApiBase = const OrtApiBase*(ORT_API_CALL*)();
        auto getBase = reinterpret_cast<GetApiBase>(GetProcAddress(library, "OrtGetApiBase"));
        const OrtApiBase* base = getBase ? getBase() : nullptr;
        api = base ? base->GetApi(kOrtApiVersion) : nullptr;
        if (!api)
            return Status::failure(
                QStringLiteral("%1 is not ONNX Runtime 1.16 or newer.").arg(QFileInfo(dll).fileName()));
        if (OrtStatus* st = api->CreateEnv(ORT_LOGGING_LEVEL_ERROR, "CartoonForge", &env))
            return Status::failure(message(st));
        if (OrtStatus* st = api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &memory))
            return Status::failure(message(st));
        return Status::success();
#else
        Q_UNUSED(dll);
        return Status::failure(QStringLiteral("Voice models need Windows for now."));
#endif
    }

    Status open(const QString& modelFile)
    {
        if (session && sessionModel == modelFile)
            return Status::success();
        closeSession(); // one model in memory at a time
        OrtSessionOptions* options = nullptr;
        if (OrtStatus* st = api->CreateSessionOptions(&options))
            return Status::failure(message(st));
        api->SetIntraOpNumThreads(options, std::max(1, QThread::idealThreadCount() / 2));
#ifdef _WIN32
        const std::wstring path = QDir::toNativeSeparators(modelFile).toStdWString();
#else
        const std::string path = modelFile.toStdString();
#endif
        OrtStatus* st = api->CreateSession(env, path.c_str(), options, &session);
        api->ReleaseSessionOptions(options);
        if (st) {
            session = nullptr;
            return Status::failure(QStringLiteral("The voice model could not be opened: %1").arg(message(st)));
        }
        size_t inputs = 0;
        api->SessionGetInputCount(session, &inputs);
        if (inputs != 3) {
            closeSession();
            return Status::failure(QStringLiteral("This voice model needs %1 inputs; only single-speaker VITS "
                                                  "models (input, input_lengths, scales) are supported.")
                                       .arg(inputs));
        }
        sessionModel = modelFile;
        return Status::success();
    }

    Result<std::vector<float>> run(std::vector<int64_t> ids, float noise, float length, float noiseW)
    {
        using R = Result<std::vector<float>>;
        int64_t count = int64_t(ids.size());
        float scales[3] = {noise, length, noiseW};
        const int64_t idShape[2] = {1, count};
        const int64_t lengthShape[1] = {1};
        const int64_t scaleShape[1] = {3};
        OrtValue* in[3] = {};
        OrtValue* out = nullptr;
        const auto release = [&] {
            for (OrtValue* v : in) {
                if (v)
                    api->ReleaseValue(v);
            }
            if (out)
                api->ReleaseValue(out);
        };
        OrtStatus* st = api->CreateTensorWithDataAsOrtValue(memory, ids.data(), ids.size() * sizeof(int64_t),
                                                            idShape, 2, ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64, &in[0]);
        if (!st)
            st = api->CreateTensorWithDataAsOrtValue(memory, &count, sizeof(count), lengthShape, 1,
                                                     ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64, &in[1]);
        if (!st)
            st = api->CreateTensorWithDataAsOrtValue(memory, scales, sizeof(scales), scaleShape, 1,
                                                     ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &in[2]);
        const char* inNames[3] = {"input", "input_lengths", "scales"};
        const char* outNames[1] = {"output"};
        if (!st)
            st = api->Run(session, nullptr, inNames, in, 3, outNames, 1, &out);
        if (st) {
            release();
            return R::failure(QStringLiteral("The voice model failed: %1").arg(message(st)));
        }
        OrtTensorTypeAndShapeInfo* info = nullptr;
        size_t n = 0;
        float* data = nullptr;
        st = api->GetTensorTypeAndShape(out, &info);
        if (!st) {
            ONNXTensorElementDataType type = ONNX_TENSOR_ELEMENT_DATA_TYPE_UNDEFINED;
            api->GetTensorElementType(info, &type);
            api->GetTensorShapeElementCount(info, &n);
            api->ReleaseTensorTypeAndShapeInfo(info);
            if (type != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT) {
                release();
                return R::failure(QStringLiteral("The voice model does not make sound samples."));
            }
            st = api->GetTensorMutableData(out, reinterpret_cast<void**>(&data));
        }
        if (st) {
            release();
            return R::failure(message(st));
        }
        std::vector<float> samples(data, data + n);
        release();
        return samples;
    }
};

// --------------------------------------------------------------------------
// Engine
// --------------------------------------------------------------------------

VitsVoices::VitsVoices(QString modelsDir, QString runtimePath)
    : m_dir(std::move(modelsDir)), m_runtimePath(std::move(runtimePath))
{
    refresh();
}

VitsVoices::~VitsVoices() = default;

QString VitsVoices::modelsDirectory() const
{
    std::lock_guard lock(m_mutex);
    return m_dir;
}

void VitsVoices::setModelsDirectory(const QString& dir)
{
    {
        std::lock_guard lock(m_mutex);
        m_dir = dir;
    }
    refresh();
}

void VitsVoices::setRuntimePath(const QString& path)
{
    std::lock_guard lock(m_mutex);
    if (m_runtimePath == path)
        return;
    m_runtimePath = path;
    m_runtime.reset(); // the next voice loads the chosen one
}

QString VitsVoices::findRuntime() const
{
    QStringList candidates;
    if (!m_runtimePath.isEmpty())
        candidates << m_runtimePath;
    const QString app = QCoreApplication::applicationDirPath();
    candidates << QDir(app).filePath(QStringLiteral("onnxruntime/onnxruntime.dll"))
               << QDir(app).filePath(QStringLiteral("onnxruntime.dll"));
    if (!m_dir.isEmpty())
        candidates << QDir(m_dir).filePath(QStringLiteral("onnxruntime.dll"));
    for (const QString& c : candidates) {
        if (QFileInfo(c).isFile())
            return QFileInfo(c).absoluteFilePath();
    }
    return {};
}

QString VitsVoices::runtimeFile() const
{
    std::lock_guard lock(m_mutex);
    return findRuntime();
}

QString VitsVoices::unavailableReason() const
{
    std::lock_guard lock(m_mutex);
    if (m_models.isEmpty())
        return QStringLiteral("No voice models are installed.");
    if (findRuntime().isEmpty())
        return QStringLiteral("Voice models need ONNX Runtime (onnxruntime.dll). Choose it in Settings → Voices.");
    return {};
}

void VitsVoices::refresh()
{
    std::lock_guard lock(m_mutex);
    m_models.clear();
    if (m_runtime)
        m_runtime->closeSession();
    if (m_dir.isEmpty())
        return;
    const QDir root(m_dir);
    for (const QString& sub : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const QDir dir(root.filePath(sub));
        QFile json(dir.filePath(QStringLiteral("voice.json")));
        const QFileInfo model(dir.filePath(QStringLiteral("model.onnx")));
        if (!model.isFile() || json.size() > kMaxVoiceJson || !json.open(QIODevice::ReadOnly))
            continue;
        const QJsonObject o = QJsonDocument::fromJson(json.readAll()).object();
        auto tokenizer = VitsTokenizer::fromJson(o);
        if (!tokenizer.ok())
            continue;
        auto m = std::make_shared<Model>();
        m->tokenizer = std::move(tokenizer).value();
        m->modelFile = model.absoluteFilePath();
        m->sampleRate = int(jsonNumber(o, "sample_rate", 22050, 8000, 96000));
        m->noise = float(jsonNumber(o, "noise", 0.667, 0, 2));
        m->length = float(jsonNumber(o, "length", 1.0, 0.25, 4));
        m->noiseW = float(jsonNumber(o, "noise_dp", 0.8, 0, 2));
        Voice& v = m->voice;
        v.id = QStringLiteral("vits:") + sub;
        v.name = o.value(QStringLiteral("name")).toString(sub).left(80);
        v.language = o.value(QStringLiteral("language")).toString().left(20);
        v.gender = o.value(QStringLiteral("gender")).toString().left(20);
        v.engine = id();
        v.engineName = name();
        v.licence = o.value(QStringLiteral("licence")).toString(o.value(QStringLiteral("license")).toString()).left(200);
        if (v.licence.isEmpty())
            v.licence = QStringLiteral("Unknown — check before sharing videos");
        v.version = o.value(QStringLiteral("version")).toString().left(40);
        v.sizeBytes = model.size();
        v.memoryBytes = model.size() * 2 + 80LL * 1024 * 1024; // weights + working memory
        v.location = dir.absolutePath();
        m_models << m;
    }
}

QList<Voice> VitsVoices::voices() const
{
    std::lock_guard lock(m_mutex);
    QList<Voice> out;
    for (const auto& m : m_models)
        out << m->voice;
    return out;
}

void VitsVoices::unload()
{
    std::lock_guard lock(m_mutex);
    if (m_runtime)
        m_runtime->closeSession();
}

Result<Speech> VitsVoices::speak(const Voice& voice, const QString& text, const SpeechOptions& options,
                                 const std::atomic_bool* cancel)
{
    using R = Result<Speech>;
    std::lock_guard lock(m_mutex);
    std::shared_ptr<Model> model;
    for (const auto& m : m_models) {
        if (m->voice.id == voice.id)
            model = m;
    }
    if (!model)
        return R::failure(QStringLiteral("The voice \"%1\" is no longer installed.").arg(voice.name));
    if (!m_runtime) {
        const QString dll = findRuntime();
        if (dll.isEmpty())
            return R::failure(
                QStringLiteral("Voice models need ONNX Runtime (onnxruntime.dll). Choose it in Settings → Voices."));
        auto runtime = std::make_unique<Runtime>();
        if (auto st = runtime->load(dll); !st.ok())
            return R::failure(st.error());
        m_runtime = std::move(runtime);
    }
    if (auto st = m_runtime->open(model->modelFile); !st.ok())
        return R::failure(st.error());

    Speech out;
    out.sampleRate = model->sampleRate;
    const auto pause = size_t(model->sampleRate / 5); // between sentences
    const float length = model->length / float(options.speed);
    for (const QString& sentence : splitSentences(text)) {
        if (cancel && cancel->load())
            return R::failure(QStringLiteral("Cancelled."));
        std::vector<int64_t> ids = model->tokenizer.tokens(sentence);
        if (ids.size() < 3)
            continue; // nothing this voice can say (other alphabet, only signs)
        if (ids.size() > size_t(kMaxTokens))
            ids.resize(size_t(kMaxTokens));
        auto samples = m_runtime->run(std::move(ids), model->noise, length, model->noiseW);
        if (!samples.ok())
            return R::failure(samples.error());
        if (!out.samples.empty())
            out.samples.insert(out.samples.end(), pause, 0.0f);
        out.samples.insert(out.samples.end(), samples.value().begin(), samples.value().end());
    }
    if (out.samples.empty())
        return R::failure(QStringLiteral("The voice \"%1\" cannot read this text (is it in %2?).")
                              .arg(voice.name, voice.language.isEmpty() ? QStringLiteral("its language")
                                                                        : voice.language));
    return out;
}

} // namespace cf::speech
