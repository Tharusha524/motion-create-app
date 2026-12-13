#pragma once

#include "core/story/Story.h"
#include "ui/workspaces/Workspace.h"

#include <QHash>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QTableWidget;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;

namespace cf {
class AppSettings;
}

namespace cf::ui {

class StoryWriterService;
class VoiceService;

/// Story Studio: write a story, turn it into a storyboard, check and change
/// the storyboard, then build ordinary scenes from it (TD-022).
///
/// Left: the story text. Right: the storyboard (scenes and their moments),
/// details of the selected item, the cast (who plays whom), warnings and
/// Build Scenes. Everything is stored in the project and is undoable; the
/// built scenes are normal scenes that the other studios edit.
class StoryStudioWorkspace : public Workspace {
    Q_OBJECT

public:
    explicit StoryStudioWorkspace(QWidget* parent = nullptr);
    ~StoryStudioWorkspace() override;

    void setProject(Project* project) override;
    void activated() override;

    // Story text. Typing is stored shortly after it stops.
    QString storyText() const;
    void setStoryText(const QString& text); ///< Stored at once
    void insertExample();

    /// Makes the storyboard from the text. With confirm, asks before
    /// replacing a storyboard that already exists.
    bool makeStoryboard(bool confirm = true);
    const story::Storyboard* storyboard() const;
    QStringList warnings() const;

    // Storyboard edits; each is one undo step.
    bool selectItem(int scene, int beat = -1); ///< beat -1 = the scene itself
    bool updateScene(int scene, const QString& title, const QString& setting, const QString& light = {},
                     bool stillCamera = false);
    bool updateBeat(int scene, int beat, const story::StoryBeat& value, int mergeKey = -1);
    bool removeScene(int scene);
    bool removeBeat(int scene, int beat);
    bool setCastCharacter(const QString& name, const QString& characterId);
    /// Voice of a story character ("" name = the narrator; "" voice = automatic).
    bool setCastVoice(const QString& name, const QString& voiceId);

    /// Text-to-speech for the built scenes (null = no voices).
    void setVoices(VoiceService* voices);
    /// The AI writer (null = no AI Writer button, TD-027).
    void setStoryWriter(StoryWriterService* writer);
    /// Opens the AI writer; using its script replaces the story text.
    void openStoryWriter();
    /// Style from a video (TD-036): opens the window that watches a video.
    void openVideoStyle();
    /// Uses a style for the story (one undo step; the storyboard's moments
    /// take its pace). With useShape the project's video gets its shape too.
    bool setVideoStyle(const style::VideoStyle& videoStyle, bool useShape = false);
    bool removeVideoStyle();
    /// AI drawing (TD-037): where the drawing folder and model are kept
    /// (null = the built-in folder, nothing remembered).
    void setSettings(AppSettings* settings) { m_settings = settings; }
    /// Opens the window that draws scene backgrounds with a local AI model.
    void openDrawBackgrounds();
    /// Storyboard scene index → background picture (asset id; "" = the
    /// simple background). One undo step; Build Scenes then uses them.
    bool setScenePictures(const QHash<int, QString>& pictures);
    /// Opens the window that draws the things the story names (TD-049).
    void openDrawThings();
    /// Thing → its drawn picture (asset id; "" = a simple shape) in every
    /// scene that shows it. One undo step; Build Scenes then uses them.
    bool setThingPictures(const QHash<QString, QString>& pictures);
    /// Puts a script in place of the story text (one undo step) and, with
    /// makeBoard, makes the storyboard from it.
    bool useScript(const QString& script, bool makeBoard);
    /// Speaks the dialogue placeholders of the built scenes. With confirm,
    /// offers to make voiced lines again when no placeholder is left.
    bool makeVoices(bool confirm = true);

    /// Check Story (TD-043): opens the window that lists what the story
    /// needs and what the app can do, then builds or draws backgrounds.
    void openCheckStory();
    /// Uses a storyboard fixed in Check Story (one undo step).
    bool useCheckedStoryboard(const story::Storyboard& board);

    /// Builds the scenes. With confirm, asks before replacing scenes built
    /// earlier from the story.
    bool buildScenes(bool confirm = true);
    bool showBuildTour() const;
    void setShowBuildTour(bool show);
    /// Scenes built from the storyboard, in story order.
    QStringList builtSceneIds() const;
    /// Characters the last Build Scenes made (empty after a failed build).
    QStringList newCharacterIds() const { return m_newCharacterIds; }

signals:
    void statusMessage(const QString& text);
    /// "Open in Animation Studio" was clicked for a built scene.
    void openSceneRequested(const QString& sceneId);
    /// Build Scenes was clicked with "Show me how it's built" on (TD-034).
    void buildTourRequested(const QStringList& sceneIds, const QStringList& newCharacterIds);
    void showBuildTourChanged(bool show);

protected:
    void hideEvent(QHideEvent* event) override;

private:
    void openDrawing(bool things);
    QWidget* buildStoryPanel(QWidget* parent);
    QWidget* buildBoardPanel(QWidget* parent);
    QWidget* buildDetails(QWidget* parent);

    void commitText();
    bool applyStory(const story::StoryDocument& doc, const QString& undoText, int mergeKey = -1);
    void onStoryChanged();
    void refreshText();
    void refreshBoard();
    void refreshDetails();
    void refreshCast();
    void refreshWarnings();
    void refreshStyle();
    QList<story::CastMember> libraryCast() const;
    /// Selected scene and beat (-1 when none).
    std::pair<int, int> selection() const;
    void beatEdited(int mergeKey = -1);
    QString sceneIdForOpening() const;

    Project* m_project = nullptr;
    bool m_updating = false;
    QStringList m_parseWarnings;
    QStringList m_buildWarnings;
    QStringList m_newCharacterIds;

    QStackedWidget* m_stack = nullptr;
    QPlainTextEdit* m_text = nullptr;
    QTimer* m_commitTimer = nullptr;
    QPushButton* m_make = nullptr;

    QLabel* m_summary = nullptr;
    QTreeWidget* m_tree = nullptr;
    QStackedWidget* m_details = nullptr;
    // Scene details
    QLineEdit* m_sceneTitle = nullptr;
    QComboBox* m_sceneSetting = nullptr;
    QComboBox* m_sceneLight = nullptr;
    QCheckBox* m_sceneStill = nullptr;
    // Moment details
    QLabel* m_beatKind = nullptr;
    QComboBox* m_beatWho = nullptr;
    QLineEdit* m_beatText = nullptr;
    QComboBox* m_beatMotion = nullptr;
    QComboBox* m_beatFace = nullptr;
    QComboBox* m_beatLight = nullptr;
    QDoubleSpinBox* m_beatSeconds = nullptr;
    QCheckBox* m_beatTogether = nullptr;
    QLabel* m_beatNote = nullptr;

    QTableWidget* m_cast = nullptr;
    QListWidget* m_warnings = nullptr;
    QPushButton* m_build = nullptr;
    QPushButton* m_check = nullptr;
    QPushButton* m_drawButton = nullptr;
    QPushButton* m_drawThingsButton = nullptr;
    AppSettings* m_settings = nullptr;
    class QCheckBox* m_showBuild = nullptr;
    QPushButton* m_makeVoices = nullptr;
    QComboBox* m_narratorVoice = nullptr;
    VoiceService* m_voices = nullptr;
    StoryWriterService* m_writer = nullptr;
    QPushButton* m_aiWriter = nullptr;
    QPushButton* m_styleButton = nullptr;
    QWidget* m_styleRow = nullptr;
    QLabel* m_styleInfo = nullptr;
    QLabel* m_result = nullptr;
    QPushButton* m_open = nullptr;
};

} // namespace cf::ui
