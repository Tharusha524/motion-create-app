#pragma once

#include "core/online/Gemini.h"
#include "core/project/ProjectManifest.h"

#include <QByteArray>
#include <QObject>
#include <QVariantMap>
#include <QStringList>

#include <memory>

class QSettings;

namespace cf {

enum class ThemeId { Dark, Light };
enum class InterfaceLevel { Beginner, Advanced };

/// Application-wide user preferences, stored in an INI file.
/// Every setter persists immediately and emits a change signal.
class AppSettings : public QObject {
    Q_OBJECT

public:
    static constexpr int kMaxRecentProjects = 10;
    static constexpr int kMaxAutosaveMinutes = 60;
    static constexpr int kDefaultAutosaveMinutes = 2;

    /// Settings in the per-user location (%APPDATA%\CartoonForge\...).
    static std::unique_ptr<AppSettings> createDefault();
    /// Settings in a specific INI file (used by tests).
    static std::unique_ptr<AppSettings> createAt(const QString& iniPath);

    ~AppSettings() override;

    QString filePath() const;

    ThemeId theme() const;
    void setTheme(ThemeId theme);

    InterfaceLevel interfaceLevel() const;
    void setInterfaceLevel(InterfaceLevel level);

    /// Minutes between autosaves; 0 = disabled. Clamped to 0..60.
    int autosaveIntervalMinutes() const;
    void setAutosaveIntervalMinutes(int minutes);

    /// Where new projects are created by default. Prefers D:\CartoonForge\Projects
    /// when a D: drive exists, otherwise Documents\CartoonForge Projects.
    QString defaultProjectsDirectory() const;
    void setDefaultProjectsDirectory(const QString& path);
    static QString builtInProjectsDirectory();

    VideoSettings defaultVideoSettings() const;
    void setDefaultVideoSettings(const VideoSettings& video);

    /// Most recent first, at most kMaxRecentProjects, no duplicates.
    QStringList recentProjects() const;
    void addRecentProject(const QString& projectRoot);
    void removeRecentProject(const QString& projectRoot);
    void clearRecentProjects();

    /// Location of ffmpeg.exe chosen by the user (empty = look in the usual places).
    QString ffmpegPath() const;
    void setFfmpegPath(const QString& path);
    /// Folder of voice models (one sub-folder per voice). Prefers
    /// D:\CartoonForge\Voices like the projects folder.
    QString voiceModelsDirectory() const;
    void setVoiceModelsDirectory(const QString& path);
    static QString builtInVoiceModelsDirectory();
    /// onnxruntime.dll chosen by the user (empty = look next to the application).
    QString onnxRuntimePath() const;
    void setOnnxRuntimePath(const QString& path);
    /// Voice used for the narrator and for new lines (empty = the first voice).
    QString defaultVoice() const;
    void setDefaultVoice(const QString& voiceId);
    /// Speaking speed of made voices (0.5..2).
    /// Story Studio: show the cursor tour after Build Scenes (TD-034).
    bool showBuildTour() const;
    void setShowBuildTour(bool show);
    double voiceSpeed() const;
    void setVoiceSpeed(double speed);

    /// Speech recognition (subtitles, TD-026): models folder (prefers
    /// D:\CartoonForge\Recognition), whisper.cpp folder (empty = next to
    /// the application), chosen model id and language ("" = detect).
    QString recognitionModelsDirectory() const;
    void setRecognitionModelsDirectory(const QString& path);
    static QString builtInRecognitionModelsDirectory();
    QString whisperDirectory() const;
    void setWhisperDirectory(const QString& path);
    QString recognitionModel() const;
    void setRecognitionModel(const QString& modelId);
    QString recognitionLanguage() const;
    void setRecognitionLanguage(const QString& language);

    /// AI story writer (TD-027): language models folder (prefers
    /// D:\CartoonForge\StoryModels) and the chosen model id.
    QString storyModelsDirectory() const;
    void setStoryModelsDirectory(const QString& path);
    static QString builtInStoryModelsDirectory();
    QString storyModel() const;
    void setStoryModel(const QString& modelId);

    /// AI drawing (TD-037): folder with the drawing program and image
    /// models (prefers D:\CartoonForge\Drawing) and the chosen model id.
    QString drawingDirectory() const;
    void setDrawingDirectory(const QString& path);
    static QString builtInDrawingDirectory();
    QString drawingModel() const;
    void setDrawingModel(const QString& modelId);

    /// Online AI (Gemini, TD-053): off until turned on. The key is stored
    /// encrypted for this Windows user (cf::secret), never in a project.
    bool geminiEnabled() const;
    void setGeminiEnabled(bool enabled);
    /// The key ("" when none, or when it cannot be read here).
    QString geminiKey() const;
    /// Stores the key ("" removes it); fails when it cannot be stored safely.
    Status setGeminiKey(const QString& key);
    bool hasGeminiKey() const;
    QString geminiImageModel() const;
    void setGeminiImageModel(const QString& model);
    QString geminiTextModel() const;
    void setGeminiTextModel(const QString& model);
    /// Everything a Gemini request needs.
    online::GeminiSettings geminiSettings() const;

    /// Last export choices of the Production Studio (opaque to settings).
    QVariantMap exportPreferences() const;
    void setExportPreferences(const QVariantMap& preferences);

    QByteArray windowGeometry() const;
    QByteArray windowState() const;
    void setWindowLayout(const QByteArray& geometry, const QByteArray& state);

    void sync();

signals:
    void themeChanged(cf::ThemeId theme);
    void interfaceLevelChanged(cf::InterfaceLevel level);
    void autosaveIntervalChanged(int minutes);
    void recentProjectsChanged();
    void defaultsChanged();
    void ffmpegPathChanged(const QString& path);
    void voiceSettingsChanged();
    void storyWriterSettingsChanged();
    void onlineSettingsChanged();

private:
    explicit AppSettings(std::unique_ptr<QSettings> settings);
    void writeRecent(const QStringList& list);

    std::unique_ptr<QSettings> m_settings;
};

} // namespace cf
