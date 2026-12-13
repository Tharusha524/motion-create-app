#include "core/settings/AppSettings.h"

#include "core/util/Secret.h"

#include "core/Version.h"

#include <QDir>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>

#include <algorithm>
#include <cmath>

namespace cf {

namespace {
namespace key {
const QString theme = QStringLiteral("ui/theme");
const QString level = QStringLiteral("ui/interfaceLevel");
const QString autosave = QStringLiteral("project/autosaveMinutes");
const QString projectsDir = QStringLiteral("project/defaultDirectory");
const QString width = QStringLiteral("project/defaultWidth");
const QString height = QStringLiteral("project/defaultHeight");
const QString fps = QStringLiteral("project/defaultFps");
const QString recent = QStringLiteral("recent/projects");
const QString ffmpeg = QStringLiteral("export/ffmpegPath");
const QString voiceModels = QStringLiteral("voices/modelsDir");
const QString onnxRuntime = QStringLiteral("voices/onnxRuntime");
const QString defaultVoice = QStringLiteral("voices/default");
const QString voiceSpeed = QStringLiteral("voices/speed");
const QString showBuildTour = QStringLiteral("story/showBuildTour");
const QString recognitionModels = QStringLiteral("recognition/modelsDir");
const QString whisperDir = QStringLiteral("recognition/whisperDir");
const QString recognitionModel = QStringLiteral("recognition/model");
const QString recognitionLanguage = QStringLiteral("recognition/language");
const QString storyModels = QStringLiteral("storyWriter/modelsDir");
const QString storyModel = QStringLiteral("storyWriter/model");
const QString drawingDir = QStringLiteral("drawing/dir");
const QString drawingModel = QStringLiteral("drawing/model");
const QString exportPrefs = QStringLiteral("export/preferences");
const QString geminiEnabled = QStringLiteral("online/geminiEnabled");
const QString geminiKey = QStringLiteral("online/geminiKeyProtected");
const QString geminiImageModel = QStringLiteral("online/geminiImageModel");
const QString geminiTextModel = QStringLiteral("online/geminiTextModel");
const QString geometry = QStringLiteral("window/geometry");
const QString state = QStringLiteral("window/state");
} // namespace key

QString normalizePath(const QString& path) { return QDir::cleanPath(QDir(path).absolutePath()); }
} // namespace

std::unique_ptr<AppSettings> AppSettings::createDefault()
{
    return std::unique_ptr<AppSettings>(new AppSettings(std::make_unique<QSettings>(
        QSettings::IniFormat, QSettings::UserScope, app::organization(), app::name())));
}

std::unique_ptr<AppSettings> AppSettings::createAt(const QString& iniPath)
{
    return std::unique_ptr<AppSettings>(new AppSettings(std::make_unique<QSettings>(iniPath, QSettings::IniFormat)));
}

AppSettings::AppSettings(std::unique_ptr<QSettings> settings)
    : m_settings(std::move(settings))
{
}

AppSettings::~AppSettings() { m_settings->sync(); }

QString AppSettings::filePath() const { return m_settings->fileName(); }

ThemeId AppSettings::theme() const
{
    return m_settings->value(key::theme).toString() == QStringLiteral("light") ? ThemeId::Light : ThemeId::Dark;
}

void AppSettings::setTheme(ThemeId theme)
{
    if (theme == this->theme() && m_settings->contains(key::theme))
        return;
    m_settings->setValue(key::theme, theme == ThemeId::Light ? QStringLiteral("light") : QStringLiteral("dark"));
    emit themeChanged(theme);
}

InterfaceLevel AppSettings::interfaceLevel() const
{
    return m_settings->value(key::level).toString() == QStringLiteral("advanced") ? InterfaceLevel::Advanced
                                                                                  : InterfaceLevel::Beginner;
}

void AppSettings::setInterfaceLevel(InterfaceLevel level)
{
    if (level == interfaceLevel() && m_settings->contains(key::level))
        return;
    m_settings->setValue(key::level,
                         level == InterfaceLevel::Advanced ? QStringLiteral("advanced") : QStringLiteral("beginner"));
    emit interfaceLevelChanged(level);
}

int AppSettings::autosaveIntervalMinutes() const
{
    bool ok = false;
    const int value = m_settings->value(key::autosave, kDefaultAutosaveMinutes).toInt(&ok);
    return ok ? std::clamp(value, 0, kMaxAutosaveMinutes) : kDefaultAutosaveMinutes;
}

void AppSettings::setAutosaveIntervalMinutes(int minutes)
{
    const int clamped = std::clamp(minutes, 0, kMaxAutosaveMinutes);
    if (clamped == autosaveIntervalMinutes() && m_settings->contains(key::autosave))
        return;
    m_settings->setValue(key::autosave, clamped);
    emit autosaveIntervalChanged(clamped);
}

QString AppSettings::builtInProjectsDirectory()
{
    const QStorageInfo d(QStringLiteral("D:/"));
    if (d.isValid() && d.isReady() && !d.isReadOnly())
        return QStringLiteral("D:/CartoonForge/Projects");
    const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return QDir(docs).filePath(QStringLiteral("CartoonForge Projects"));
}

QString AppSettings::builtInVoiceModelsDirectory()
{
    const QStorageInfo d(QStringLiteral("D:/"));
    if (d.isValid() && d.isReady() && !d.isReadOnly())
        return QStringLiteral("D:/CartoonForge/Voices");
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath(QStringLiteral("Voices"));
}

QString AppSettings::voiceModelsDirectory() const
{
    const QString stored = m_settings->value(key::voiceModels).toString();
    return stored.isEmpty() ? builtInVoiceModelsDirectory() : stored;
}

void AppSettings::setVoiceModelsDirectory(const QString& path)
{
    const QString cleaned = path.trimmed().isEmpty() ? QString() : normalizePath(path.trimmed());
    if (cleaned == m_settings->value(key::voiceModels).toString())
        return;
    m_settings->setValue(key::voiceModels, cleaned);
    emit voiceSettingsChanged();
}

QString AppSettings::onnxRuntimePath() const { return m_settings->value(key::onnxRuntime).toString(); }

void AppSettings::setOnnxRuntimePath(const QString& path)
{
    const QString cleaned = path.trimmed().isEmpty() ? QString() : QDir::cleanPath(path.trimmed());
    if (cleaned == onnxRuntimePath())
        return;
    m_settings->setValue(key::onnxRuntime, cleaned);
    emit voiceSettingsChanged();
}

QString AppSettings::defaultVoice() const { return m_settings->value(key::defaultVoice).toString(); }

void AppSettings::setDefaultVoice(const QString& voiceId)
{
    if (voiceId == defaultVoice())
        return;
    m_settings->setValue(key::defaultVoice, voiceId);
    emit voiceSettingsChanged();
}

bool AppSettings::showBuildTour() const { return m_settings->value(key::showBuildTour, true).toBool(); }

void AppSettings::setShowBuildTour(bool show) { m_settings->setValue(key::showBuildTour, show); }

double AppSettings::voiceSpeed() const
{
    const double v = m_settings->value(key::voiceSpeed, 1.0).toDouble();
    return std::isfinite(v) ? std::clamp(v, 0.5, 2.0) : 1.0;
}

void AppSettings::setVoiceSpeed(double speed)
{
    speed = std::isfinite(speed) ? std::clamp(speed, 0.5, 2.0) : 1.0;
    if (qFuzzyCompare(speed, voiceSpeed()))
        return;
    m_settings->setValue(key::voiceSpeed, speed);
    emit voiceSettingsChanged();
}

QString AppSettings::builtInRecognitionModelsDirectory()
{
    const QStorageInfo d(QStringLiteral("D:/"));
    if (d.isValid() && d.isReady() && !d.isReadOnly())
        return QStringLiteral("D:/CartoonForge/Recognition");
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
        .filePath(QStringLiteral("Recognition"));
}

QString AppSettings::recognitionModelsDirectory() const
{
    const QString stored = m_settings->value(key::recognitionModels).toString();
    return stored.isEmpty() ? builtInRecognitionModelsDirectory() : stored;
}

void AppSettings::setRecognitionModelsDirectory(const QString& path)
{
    const QString cleaned = path.trimmed().isEmpty() ? QString() : normalizePath(path.trimmed());
    if (cleaned == m_settings->value(key::recognitionModels).toString())
        return;
    m_settings->setValue(key::recognitionModels, cleaned);
    emit voiceSettingsChanged();
}

QString AppSettings::whisperDirectory() const { return m_settings->value(key::whisperDir).toString(); }

void AppSettings::setWhisperDirectory(const QString& path)
{
    const QString cleaned = path.trimmed().isEmpty() ? QString() : QDir::cleanPath(path.trimmed());
    if (cleaned == whisperDirectory())
        return;
    m_settings->setValue(key::whisperDir, cleaned);
    emit voiceSettingsChanged();
}

QString AppSettings::recognitionModel() const { return m_settings->value(key::recognitionModel).toString(); }

void AppSettings::setRecognitionModel(const QString& modelId)
{
    if (modelId == recognitionModel())
        return;
    m_settings->setValue(key::recognitionModel, modelId);
    emit voiceSettingsChanged();
}

QString AppSettings::recognitionLanguage() const
{
    return m_settings->value(key::recognitionLanguage).toString();
}

void AppSettings::setRecognitionLanguage(const QString& language)
{
    const QString cleaned = language.trimmed().toLower().left(10);
    if (cleaned == recognitionLanguage())
        return;
    m_settings->setValue(key::recognitionLanguage, cleaned);
    emit voiceSettingsChanged();
}

QString AppSettings::builtInStoryModelsDirectory()
{
    const QStorageInfo d(QStringLiteral("D:/"));
    if (d.isValid() && d.isReady() && !d.isReadOnly())
        return QStringLiteral("D:/CartoonForge/StoryModels");
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
        .filePath(QStringLiteral("StoryModels"));
}

QString AppSettings::storyModelsDirectory() const
{
    const QString stored = m_settings->value(key::storyModels).toString();
    return stored.isEmpty() ? builtInStoryModelsDirectory() : stored;
}

void AppSettings::setStoryModelsDirectory(const QString& path)
{
    const QString cleaned = path.trimmed().isEmpty() ? QString() : normalizePath(path.trimmed());
    if (cleaned == m_settings->value(key::storyModels).toString())
        return;
    m_settings->setValue(key::storyModels, cleaned);
    emit storyWriterSettingsChanged();
}

QString AppSettings::storyModel() const { return m_settings->value(key::storyModel).toString(); }

void AppSettings::setStoryModel(const QString& modelId)
{
    if (modelId == storyModel())
        return;
    m_settings->setValue(key::storyModel, modelId);
    emit storyWriterSettingsChanged();
}

QString AppSettings::builtInDrawingDirectory()
{
    const QStorageInfo d(QStringLiteral("D:/"));
    if (d.isValid() && d.isReady() && !d.isReadOnly())
        return QStringLiteral("D:/CartoonForge/Drawing");
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
        .filePath(QStringLiteral("Drawing"));
}

QString AppSettings::drawingDirectory() const
{
    const QString stored = m_settings->value(key::drawingDir).toString();
    return stored.isEmpty() ? builtInDrawingDirectory() : stored;
}

void AppSettings::setDrawingDirectory(const QString& path)
{
    const QString cleaned = path.trimmed().isEmpty() ? QString() : normalizePath(path.trimmed());
    m_settings->setValue(key::drawingDir, cleaned);
}

QString AppSettings::drawingModel() const { return m_settings->value(key::drawingModel).toString(); }

void AppSettings::setDrawingModel(const QString& modelId) { m_settings->setValue(key::drawingModel, modelId); }

bool AppSettings::geminiEnabled() const { return m_settings->value(key::geminiEnabled, false).toBool(); }

void AppSettings::setGeminiEnabled(bool enabled)
{
    if (enabled == geminiEnabled())
        return;
    m_settings->setValue(key::geminiEnabled, enabled);
    emit onlineSettingsChanged();
}

QString AppSettings::geminiKey() const
{
    auto key = secret::unprotect(m_settings->value(key::geminiKey).toString());
    return key.ok() ? key.value() : QString();
}

Status AppSettings::setGeminiKey(const QString& keyText)
{
    const QString trimmed = keyText.trimmed();
    if (trimmed.isEmpty()) {
        m_settings->remove(key::geminiKey);
        emit onlineSettingsChanged();
        return Status::success();
    }
    auto sealed = secret::protect(trimmed);
    if (!sealed.ok())
        return sealed.status();
    m_settings->setValue(key::geminiKey, sealed.value());
    m_settings->sync();
    emit onlineSettingsChanged();
    return Status::success();
}

bool AppSettings::hasGeminiKey() const { return !geminiKey().isEmpty(); }

QString AppSettings::geminiImageModel() const
{
    const QString m = m_settings->value(key::geminiImageModel).toString().trimmed();
    return m.isEmpty() ? online::kDefaultImageModel : m;
}

void AppSettings::setGeminiImageModel(const QString& model)
{
    const QString m = model.trimmed();
    if (m == geminiImageModel())
        return;
    if (m.isEmpty() || m == online::kDefaultImageModel)
        m_settings->remove(key::geminiImageModel);
    else
        m_settings->setValue(key::geminiImageModel, m);
    emit onlineSettingsChanged();
}

QString AppSettings::geminiTextModel() const
{
    const QString m = m_settings->value(key::geminiTextModel).toString().trimmed();
    return m.isEmpty() ? online::kDefaultTextModel : m;
}

void AppSettings::setGeminiTextModel(const QString& model)
{
    const QString m = model.trimmed();
    if (m == geminiTextModel())
        return;
    if (m.isEmpty() || m == online::kDefaultTextModel)
        m_settings->remove(key::geminiTextModel);
    else
        m_settings->setValue(key::geminiTextModel, m);
    emit onlineSettingsChanged();
}

online::GeminiSettings AppSettings::geminiSettings() const
{
    online::GeminiSettings s;
    s.enabled = geminiEnabled();
    s.apiKey = geminiKey();
    s.imageModel = geminiImageModel();
    s.textModel = geminiTextModel();
    // Tests point requests at a stand-in server on this computer.
    if (const QString test = qEnvironmentVariable("CF_GEMINI_BASE_URL"); !test.isEmpty())
        s.baseUrl = test;
    return s;
}

QString AppSettings::ffmpegPath() const { return m_settings->value(key::ffmpeg).toString(); }

void AppSettings::setFfmpegPath(const QString& path)
{
    const QString cleaned = path.trimmed().isEmpty() ? QString() : QDir::cleanPath(path.trimmed());
    if (cleaned == ffmpegPath())
        return;
    m_settings->setValue(key::ffmpeg, cleaned);
    emit ffmpegPathChanged(cleaned);
}

QVariantMap AppSettings::exportPreferences() const { return m_settings->value(key::exportPrefs).toMap(); }

void AppSettings::setExportPreferences(const QVariantMap& preferences)
{
    m_settings->setValue(key::exportPrefs, preferences);
}

QString AppSettings::defaultProjectsDirectory() const
{
    const QString stored = m_settings->value(key::projectsDir).toString();
    return stored.isEmpty() ? builtInProjectsDirectory() : stored;
}

void AppSettings::setDefaultProjectsDirectory(const QString& path)
{
    m_settings->setValue(key::projectsDir, path.isEmpty() ? QString() : normalizePath(path));
    emit defaultsChanged();
}

VideoSettings AppSettings::defaultVideoSettings() const
{
    VideoSettings v;
    v.width = m_settings->value(key::width, v.width).toInt();
    v.height = m_settings->value(key::height, v.height).toInt();
    v.fps = m_settings->value(key::fps, v.fps).toInt();
    return validateVideoSettings(v).ok() ? v : VideoSettings{};
}

void AppSettings::setDefaultVideoSettings(const VideoSettings& video)
{
    if (!validateVideoSettings(video).ok())
        return;
    m_settings->setValue(key::width, video.width);
    m_settings->setValue(key::height, video.height);
    m_settings->setValue(key::fps, video.fps);
    emit defaultsChanged();
}

QStringList AppSettings::recentProjects() const { return m_settings->value(key::recent).toStringList(); }

void AppSettings::writeRecent(const QStringList& list)
{
    m_settings->setValue(key::recent, list);
    emit recentProjectsChanged();
}

void AppSettings::addRecentProject(const QString& projectRoot)
{
    const QString path = normalizePath(projectRoot);
    QStringList list = recentProjects();
    list.removeIf([&](const QString& p) { return p.compare(path, Qt::CaseInsensitive) == 0; });
    list.prepend(path);
    while (list.size() > kMaxRecentProjects)
        list.removeLast();
    writeRecent(list);
}

void AppSettings::removeRecentProject(const QString& projectRoot)
{
    const QString path = normalizePath(projectRoot);
    QStringList list = recentProjects();
    if (list.removeIf([&](const QString& p) { return p.compare(path, Qt::CaseInsensitive) == 0; }) > 0)
        writeRecent(list);
}

void AppSettings::clearRecentProjects() { writeRecent({}); }

QByteArray AppSettings::windowGeometry() const { return m_settings->value(key::geometry).toByteArray(); }
QByteArray AppSettings::windowState() const { return m_settings->value(key::state).toByteArray(); }

void AppSettings::setWindowLayout(const QByteArray& geometry, const QByteArray& state)
{
    m_settings->setValue(key::geometry, geometry);
    m_settings->setValue(key::state, state);
}

void AppSettings::sync() { m_settings->sync(); }

} // namespace cf
