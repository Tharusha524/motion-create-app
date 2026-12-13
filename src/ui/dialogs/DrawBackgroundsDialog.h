#pragma once

#include "core/draw/Drawing.h"
#include "core/online/Gemini.h"
#include "core/story/Story.h"
#include "core/util/Result.h"

#include <QDialog>
#include <QHash>
#include <QPointer>

#include <functional>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;

namespace cf::ui {

/// AI drawing (TD-037): draws a background picture for storyboard scenes
/// with a local image model, in the story's video style. One scene is drawn
/// at a time; the pictures are added to the project's assets and the
/// scenes use them when they are built. In the Things mode (TD-049) it
/// draws the things the story names instead, each once, cut out from a
/// plain background.
class DrawBackgroundsDialog : public QDialog {
    Q_OBJECT

public:
    /// Adds a finished picture file to the project; gives its asset id.
    using ImportPicture = std::function<Result<QString>(const QString& file)>;
    enum class Kind { Backgrounds, Things };

    DrawBackgroundsDialog(Kind kind, const QString& folder, const QString& modelId,
                          const QList<story::StoryScene>& scenes, const style::VideoStyle& style,
                          const QSizeF& videoSize, const QString& workFolder, ImportPicture importPicture,
                          QWidget* parent = nullptr);

    DrawBackgroundsDialog(const QString& folder, const QString& modelId, const QList<story::StoryScene>& scenes,
                          const style::VideoStyle& style, const QSizeF& videoSize, const QString& workFolder,
                          ImportPicture importPicture, QWidget* parent = nullptr);
    ~DrawBackgroundsDialog() override;

    QString folder() const { return m_folder; }
    void setFolder(const QString& folder);
    QString modelId() const;
    bool canDraw() const; ///< A program and a model were found

    void setSceneChecked(int scene, bool checked);
    /// Draws the ticked scenes one after the other.
    bool startDrawing();
    void stop();
    bool isDrawing() const { return m_job != nullptr || m_gemini != nullptr; }
    /// Offers Gemini online (TD-053) as a way to draw, when it is usable.
    void setOnline(const online::GeminiSettings& settings);
    /// True when Gemini online is the chosen way to draw.
    bool usingGemini() const;
    /// Ticked scenes go back to the app's simple background.
    void useSimpleBackgrounds();

    /// Scene index → asset id of its new picture ("" = simple background),
    /// for the scenes changed here (in the Things mode: index into things()).
    QHash<int, QString> changes() const { return m_changes; }
    /// Things mode: thing → asset id of its new picture ("" = simple shape).
    QHash<QString, QString> thingChanges() const;
    /// Things mode: the things the scenes show, each once.
    QStringList things() const { return m_things; }
    Kind kind() const { return m_kind; }
    QString status() const;
    /// What the model is asked to draw for a scene (or thing).
    QString promptFor(int scene) const;

    void reject() override;

signals:
    void drawingFinished(bool ok);

private:
    void refreshTools();
    void refreshScenes();
    void refreshButtons();
    void drawNext();
    void pictureDone(const Status& result);
    void handlePicture(const Status& result, const QString& file, bool cancelled, const QStringList& lines);
    draw::DrawingModel currentModel() const;
    void finish(const QString& text, bool ok);
    QString placeFor(const story::StoryScene& scene) const;
    QString lightFor(const story::StoryScene& scene) const;
    int entryCount() const;
    QString entryTitle(int index) const;
    QString pictureBefore(int index) const; ///< Asset id it had before ("" = none)
    draw::DrawRequest requestFor(int index, const draw::DrawingModel& model) const;
    QString noun(int n) const; ///< "%n background(s)" or "%n thing(s)"

    Kind m_kind = Kind::Backgrounds;
    QStringList m_things;
    int m_tries = 0; ///< Tries for the current thing (a second seed when none is cut out)
    QString m_folder;
    QString m_wantedModel;
    QList<story::StoryScene> m_scenes;
    style::VideoStyle m_style;
    QSizeF m_videoSize;
    QString m_work;
    ImportPicture m_import;
    QList<draw::DrawingModel> m_models;
    QString m_engine;

    QList<int> m_queue;
    int m_current = -1;
    int m_done = 0;
    int m_failed = 0;
    QPointer<draw::DrawJob> m_job;
    QPointer<online::GeminiJob> m_gemini;
    online::GeminiSettings m_online;
    QHash<int, QString> m_changes;
    QHash<int, QImage> m_previews;

    QLineEdit* m_folderEdit = nullptr;
    QComboBox* m_model = nullptr;
    QLabel* m_tools = nullptr;
    QListWidget* m_list = nullptr;
    QProgressBar* m_progress = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_draw = nullptr;
    QPushButton* m_stop = nullptr;
    QPushButton* m_simple = nullptr;
    QPushButton* m_use = nullptr;
};

} // namespace cf::ui
