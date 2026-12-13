#pragma once

#include "core/render/ExportJob.h"
#include "core/render/RenderQueue.h"
#include "ui/workspaces/Workspace.h"

#include <QPointer>

#include <memory>
#include <optional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QStackedWidget;

namespace cf {
class AppSettings;
}

namespace cf::ui {

/// Production Studio: put scenes in film order and export the film (or one
/// scene) to MP4, GIF, a PNG sequence or WAV in the background.
///
/// Left: the film — every scene in order, with a tick for "in the film" —
/// or one of the project's episodes (TD-050), chosen at the top.
/// Right: export settings, progress, the render queue and the list of
/// finished exports. The export works on a copy of the project, so editing
/// can continue.
class ProductionStudioWorkspace : public Workspace {
    Q_OBJECT

public:
    explicit ProductionStudioWorkspace(AppSettings& settings, QWidget* parent = nullptr);
    ~ProductionStudioWorkspace() override;

    void setProject(Project* project) override;
    void activated() override;

    // Film order (of the main film or the chosen episode)
    QStringList filmSceneIds() const;
    /// The film shown on the left: "" = the main film, else an episode id.
    QString currentEpisode() const;
    bool setCurrentEpisode(const QString& episodeId);
    /// A new episode (one undo step), shown at once; "" on failure.
    QString addEpisode(const QString& name, const QStringList& sceneIds = {});
    bool renameEpisode(const QString& episodeId, const QString& name);
    bool removeEpisode(const QString& episodeId);
    bool moveScene(const QString& sceneId, int delta);
    bool setSceneIncluded(const QString& sceneId, bool included);

    // Export settings
    render::ExportSettings exportSettings() const;
    void setFormat(render::ExportFormat format);
    /// See-through background (TD-051), for WebM, ProRes and PNG images.
    void setTransparent(bool transparent);
    /// False when the FFmpeg in use lacks the format's encoder.
    bool canMake(render::ExportFormat format) const;
    void setPreset(const QString& presetId); ///< "project", "custom" or an exportPresets() id
    void setCustomSize(const QSize& size, int fps);
    void setOutputPath(const QString& path);
    void setExportWholeFilm(bool wholeFilm, const QString& sceneId = {});
    QString ffmpegPath() const;

    /// Starts an export. When confirmOverwrite is false an existing file is
    /// replaced without asking (tests).
    bool startExport(bool confirmOverwrite = true);
    void cancelExport();
    bool isExporting() const;
    /// Result of the last finished export (status ok when none yet).
    const render::ExportResult& lastResult() const { return m_lastResult; }

    // Render queue (TD-050)
    /// Adds the export as set up now to the queue.
    bool addToQueue();
    /// Adds every episode with its scenes, with the settings set up now.
    int addAllEpisodesToQueue();
    bool startQueue();
    void stopQueue();
    render::RenderQueue& queue() { return *m_queue; }

signals:
    void statusMessage(const QString& text);
    void exportFinished(const cf::render::ExportResult& result);

private:
    QWidget* buildFilmPanel(QWidget* parent);
    QWidget* buildExportPanel(QWidget* parent);
    void reloadFilm();
    void refreshFormatControls();
    void refreshFfmpeg();
    void refreshSummary();
    void suggestOutputPath(bool force);
    void onProgress(const render::ExportProgress& progress);
    void onFinished(const render::ExportResult& result);
    void addHistory(const render::ExportResult& result);
    void showResult(const render::ExportResult& result);
    /// The settings set up now, made ready to run (or an error).
    std::optional<render::ExportSettings> readySettings(QString* error);
    QStringList queuedOutputs() const;
    void refreshQueue();
    void refreshButtons();
    void savePreferences() const;
    void loadPreferences();
    QString exportBaseName() const;

    AppSettings& m_settings;
    QPointer<Project> m_project;
    std::unique_ptr<render::ExportJob> m_job;
    std::unique_ptr<render::RenderQueue> m_queue;
    render::ExportResult m_lastResult;
    bool m_updating = false;
    bool m_outputEdited = false;

    QStackedWidget* m_stack = nullptr;

    // Film
    QComboBox* m_episode = nullptr;
    QPushButton* m_newEpisode = nullptr;
    QPushButton* m_renameEpisode = nullptr;
    QPushButton* m_removeEpisode = nullptr;
    QLabel* m_filmHint = nullptr;
    QListWidget* m_film = nullptr;
    QPushButton* m_up = nullptr;
    QPushButton* m_down = nullptr;
    QLabel* m_filmLength = nullptr;

    // Export
    QRadioButton* m_wholeFilm = nullptr;
    QRadioButton* m_oneScene = nullptr;
    QComboBox* m_scene = nullptr;
    QComboBox* m_format = nullptr;
    QComboBox* m_preset = nullptr;
    QSpinBox* m_width = nullptr;
    QSpinBox* m_height = nullptr;
    QSpinBox* m_fps = nullptr;
    QComboBox* m_quality = nullptr;
    QComboBox* m_encoder = nullptr;
    QCheckBox* m_sound = nullptr;
    QCheckBox* m_subtitleFile = nullptr;
    QCheckBox* m_burnSubtitles = nullptr;
    QCheckBox* m_transparent = nullptr;
    QLineEdit* m_output = nullptr;
    QPushButton* m_browse = nullptr;
    QLabel* m_summary = nullptr;
    QLabel* m_ffmpegNote = nullptr;
    QPushButton* m_export = nullptr;
    QPushButton* m_addQueue = nullptr;
    QLabel* m_result = nullptr; ///< Outcome of the last export (errors stay visible)

    // Progress
    QWidget* m_progressBox = nullptr;
    QLabel* m_stage = nullptr;
    QProgressBar* m_progress = nullptr;
    QLabel* m_eta = nullptr;
    QPushButton* m_cancel = nullptr;
    QListWidget* m_history = nullptr;

    // Queue
    QListWidget* m_queueList = nullptr;
    QPushButton* m_addAll = nullptr;
    QPushButton* m_startQueue = nullptr;
    QPushButton* m_stopQueue = nullptr;
    QPushButton* m_removeTask = nullptr;
    QPushButton* m_clearTasks = nullptr;
    QLabel* m_queueStatus = nullptr;
};

} // namespace cf::ui
