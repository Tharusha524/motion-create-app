#include "ui/workspaces/StoryStudioWorkspace.h"

#include "core/assets/AssetManager.h"
#include "core/audio/AudioCache.h"
#include "core/character/CharacterLibrary.h"
#include "core/project/Project.h"
#include "core/scene/AnimationPresets.h"
#include "core/scene/SceneLibrary.h"
#include "core/scene/SceneTemplates.h"
#include "core/story/StoryBuilder.h"
#include "core/story/StoryCheck.h"
#include "core/story/StoryParser.h"
#include "ui/Icons.h"
#include "ui/audio/VoiceService.h"
#include "core/settings/AppSettings.h"
#include "ui/dialogs/CheckStoryDialog.h"
#include "ui/dialogs/DrawBackgroundsDialog.h"
#include "ui/dialogs/StoryWriterDialog.h"
#include "ui/dialogs/VideoStyleDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QSet>
#include <QSignalBlocker>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTextCursor>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <cmath>
#include <utility>

namespace cf::ui {

using story::BeatKind;
using story::StoryBeat;
using story::StoryDocument;
using story::StoryScene;

namespace {

constexpr int kSceneRole = Qt::UserRole + 1;
constexpr int kBeatRole = Qt::UserRole + 2;
constexpr int kTypingMergeKey = 0;
constexpr int kCommitDelayMs = 400;

QString clock(double seconds)
{
    const int total = int(std::lround(seconds));
    return QStringLiteral("%1:%2").arg(total / 60).arg(total % 60, 2, 10, QLatin1Char('0'));
}

QString settingName(const QString& id)
{
    for (const scene::SceneTemplate& t : scene::sceneTemplates()) {
        if (t.id == id)
            return t.name;
    }
    return id;
}

QString motionName(const QString& id)
{
    if (id.isEmpty())
        return QStringLiteral("—");
    for (const scene::AnimationPreset& p : scene::animationPresets()) {
        if (p.id == id)
            return p.name;
    }
    return id;
}

QString faceName(const QString& id)
{
    if (id.isEmpty())
        return {};
    for (const character::Expression& e : character::builtInExpressions()) {
        if (e.id == id)
            return e.name;
    }
    return id;
}

QString beatLabel(const StoryBeat& b)
{
    switch (b.kind) {
    case BeatKind::Dialogue: return QStringLiteral("“%1”").arg(b.text);
    case BeatKind::Narration: return QObject::tr("Narrator: %1").arg(b.text);
    case BeatKind::Action: break;
    }
    return b.text;
}

/// Selects the item whose data is `value`; returns false if there is none.
bool selectData(QComboBox* combo, const QString& value)
{
    const int i = combo->findData(value);
    if (i < 0)
        return false;
    combo->setCurrentIndex(i);
    return true;
}

} // namespace

StoryStudioWorkspace::StoryStudioWorkspace(QWidget* parent)
    : Workspace(QStringLiteral("story"), tr("Story Studio"), loadIcon(QStringLiteral("story")), parent)
{
    m_stack = new QStackedWidget(this);
    auto* emptyPage = new QWidget(m_stack);
    {
        auto* l = new QVBoxLayout(emptyPage);
        l->setContentsMargins(40, 32, 40, 32);
        auto* title = new QLabel(tr("Story Studio"), emptyPage);
        title->setObjectName(QStringLiteral("Heading"));
        l->addWidget(title);
        auto* text = new QLabel(tr("Open or create a project to turn a written story into a storyboard and then "
                                   "into scenes you can edit."),
                                emptyPage);
        text->setObjectName(QStringLiteral("Muted"));
        text->setWordWrap(true);
        l->addWidget(text);
        l->addStretch();
    }
    m_stack->addWidget(emptyPage);

    auto* studio = new QSplitter(Qt::Horizontal, m_stack);
    studio->setObjectName(QStringLiteral("StorySplitter"));
    studio->addWidget(buildStoryPanel(studio));
    studio->addWidget(buildBoardPanel(studio));
    studio->setStretchFactor(0, 2);
    studio->setStretchFactor(1, 3);
    m_stack->addWidget(studio);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(m_stack);

    m_commitTimer = new QTimer(this);
    m_commitTimer->setSingleShot(true);
    m_commitTimer->setInterval(kCommitDelayMs);
    connect(m_commitTimer, &QTimer::timeout, this, &StoryStudioWorkspace::commitText);
}

StoryStudioWorkspace::~StoryStudioWorkspace() = default;

// --------------------------------------------------------------------------
// Layout
// --------------------------------------------------------------------------

QWidget* StoryStudioWorkspace::buildStoryPanel(QWidget* parent)
{
    auto* panel = new QWidget(parent);
    auto* l = new QVBoxLayout(panel);
    l->setContentsMargins(12, 12, 6, 12);
    auto* title = new QLabel(tr("Story"), panel);
    title->setObjectName(QStringLiteral("SectionTitle"));
    l->addWidget(title);

    m_text = new QPlainTextEdit(panel);
    m_text->setObjectName(QStringLiteral("StoryText"));
    m_text->setPlaceholderText(tr("Write or paste your story here, or click Example to see how it works."));
    m_text->setTabChangesFocus(true);
    l->addWidget(m_text, 1);
    connect(m_text, &QPlainTextEdit::textChanged, this, [this] {
        if (!m_updating)
            m_commitTimer->start();
    });

    auto* help = new QLabel(tr("<b>Scenes:</b> start each with a heading such as <i>Scene 2: The beach</i>.<br>"
                               "<b>Dialogue:</b> <i>Mia: Hello!</i> or <i>Mia (happy): Hello!</i> on its own line, "
                               "or quotes: <i>\"Hello,\" said Mia.</i><br>"
                               "<b>Actions:</b> <i>Leo walks to the bench.</i> Known motions: walk, run, jump, sit, "
                               "stand up, fall, wave, dance, talk, cry, laugh, wait, clap, hug, point, nod, bow, "
                               "climb, kick, throw, eat and more; feelings such as smiles, is sad, gets angry, is "
                               "scared, falls asleep. Stories can also be written in Sinhala.<br>"
                               "Other sentences are told by the narrator."),
                            panel);
    help->setObjectName(QStringLiteral("Muted"));
    help->setWordWrap(true);
    help->setTextFormat(Qt::RichText);
    l->addWidget(help);

    auto* buttons = new QHBoxLayout;
    auto* example = new QPushButton(tr("Example"), panel);
    example->setObjectName(QStringLiteral("StoryExample"));
    example->setToolTip(tr("Put a short example story in the editor"));
    connect(example, &QPushButton::clicked, this, &StoryStudioWorkspace::insertExample);
    buttons->addWidget(example);
    m_aiWriter = new QPushButton(tr("AI Writer…"), panel);
    m_aiWriter->setObjectName(QStringLiteral("AiWriterButton"));
    m_aiWriter->setToolTip(tr("Let a language model on this computer turn your story into a script, or write a "
                              "new one from an idea"));
    m_aiWriter->hide();
    connect(m_aiWriter, &QPushButton::clicked, this, &StoryStudioWorkspace::openStoryWriter);
    buttons->addWidget(m_aiWriter);
    m_styleButton = new QPushButton(tr("Style from Video…"), panel);
    m_styleButton->setObjectName(QStringLiteral("VideoStyleButton"));
    m_styleButton->setToolTip(tr("Let the app watch a cartoon you like and build your story in its style: colours, "
                                 "clothes, light, pace and camera"));
    connect(m_styleButton, &QPushButton::clicked, this, &StoryStudioWorkspace::openVideoStyle);
    buttons->addWidget(m_styleButton);
    buttons->addStretch();
    m_make = new QPushButton(tr("Make Storyboard"), panel);
    m_make->setObjectName(QStringLiteral("MakeStoryboard"));
    m_make->setProperty("primary", true);
    m_make->setToolTip(tr("Read the story and list its scenes, characters, dialogue and actions"));
    connect(m_make, &QPushButton::clicked, this, [this] { makeStoryboard(true); });
    buttons->addWidget(m_make);
    l->addLayout(buttons);

    m_styleRow = new QWidget(panel);
    auto* styleRow = new QHBoxLayout(m_styleRow);
    styleRow->setContentsMargins(0, 0, 0, 0);
    m_styleInfo = new QLabel(m_styleRow);
    m_styleInfo->setObjectName(QStringLiteral("VideoStyleInfo"));
    m_styleInfo->setWordWrap(true);
    styleRow->addWidget(m_styleInfo, 1);
    auto* remove = new QPushButton(tr("Remove Style"), m_styleRow);
    remove->setObjectName(QStringLiteral("RemoveVideoStyle"));
    remove->setToolTip(tr("Go back to the app's own colours, light and pace"));
    connect(remove, &QPushButton::clicked, this, [this] { removeVideoStyle(); });
    styleRow->addWidget(remove);
    m_styleRow->hide();
    l->addWidget(m_styleRow);
    return panel;
}

QWidget* StoryStudioWorkspace::buildBoardPanel(QWidget* parent)
{
    auto* panel = new QWidget(parent);
    auto* l = new QVBoxLayout(panel);
    l->setContentsMargins(6, 12, 12, 12);
    l->setSpacing(8);

    auto* head = new QHBoxLayout;
    auto* title = new QLabel(tr("Storyboard"), panel);
    title->setObjectName(QStringLiteral("SectionTitle"));
    head->addWidget(title);
    head->addStretch();
    m_summary = new QLabel(panel);
    m_summary->setObjectName(QStringLiteral("StorySummary"));
    head->addWidget(m_summary);
    l->addLayout(head);

    auto* split = new QSplitter(Qt::Vertical, panel);
    m_tree = new QTreeWidget(split);
    m_tree->setObjectName(QStringLiteral("Storyboard"));
    m_tree->setHeaderLabels({tr("Scene / moment"), tr("Who"), tr("Motion"), tr("Face"), tr("Time")});
    m_tree->setRootIsDecorated(true);
    m_tree->setUniformRowHeights(true);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int c = 1; c < 5; ++c)
        m_tree->header()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this] { refreshDetails(); });
    split->addWidget(m_tree);

    // Below the storyboard: details on the left, cast and warnings on the right.
    auto* lower = new QWidget(split);
    auto* ll = new QHBoxLayout(lower);
    ll->setContentsMargins(0, 0, 0, 0);
    ll->addWidget(buildDetails(lower), 1);
    auto* side = new QVBoxLayout;
    ll->addLayout(side, 1);

    auto* castBox = new QGroupBox(tr("Cast"), lower);
    auto* cl = new QVBoxLayout(castBox);
    m_cast = new QTableWidget(0, 3, castBox);
    m_cast->setObjectName(QStringLiteral("StoryCast"));
    m_cast->setHorizontalHeaderLabels({tr("In the story"), tr("Played by"), tr("Voice")});
    m_cast->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_cast->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_cast->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_cast->setColumnHidden(2, true); // shown when there are voices
    m_cast->verticalHeader()->hide();
    m_cast->setSelectionMode(QAbstractItemView::NoSelection);
    m_cast->setEditTriggers(QAbstractItemView::NoEditTriggers);
    cl->addWidget(m_cast);
    auto* narratorRow = new QHBoxLayout;
    auto* narratorLabel = new QLabel(tr("Narrator's voice"), castBox);
    m_narratorVoice = new QComboBox(castBox);
    m_narratorVoice->setObjectName(QStringLiteral("NarratorVoice"));
    connect(m_narratorVoice, &QComboBox::currentIndexChanged, this, [this] {
        if (!m_updating) {
            const QString id = m_narratorVoice->currentData().toString();
            QMetaObject::invokeMethod(this, [this, id] { setCastVoice(QString(), id); }, Qt::QueuedConnection);
        }
    });
    narratorRow->addWidget(narratorLabel);
    narratorRow->addWidget(m_narratorVoice, 1);
    cl->addLayout(narratorRow);
    narratorLabel->setObjectName(QStringLiteral("NarratorVoiceLabel"));
    side->addWidget(castBox, 1);

    m_warnings = new QListWidget(lower);
    m_warnings->setObjectName(QStringLiteral("StoryWarnings"));
    m_warnings->setWordWrap(true);
    side->addWidget(m_warnings, 1);

    split->addWidget(lower);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    l->addWidget(split, 1);

    auto* buildRow = new QHBoxLayout;
    m_result = new QLabel(panel);
    m_result->setObjectName(QStringLiteral("StoryResult"));
    m_result->setWordWrap(true);
    buildRow->addWidget(m_result, 1);
    m_open = new QPushButton(loadIcon(QStringLiteral("animation")), tr("Open in Animation Studio"), panel);
    m_open->setObjectName(QStringLiteral("StoryOpenScene"));
    m_open->hide();
    connect(m_open, &QPushButton::clicked, this, [this] {
        const QString id = sceneIdForOpening();
        if (!id.isEmpty())
            emit openSceneRequested(id);
    });
    buildRow->addWidget(m_open);
    m_check = new QPushButton(tr("Check Story…"), panel);
    m_check->setObjectName(QStringLiteral("CheckStoryButton"));
    m_check->setToolTip(tr("See everything the story needs — characters, places, things and actions — and what the app "
                           "can do, will make, or is missing, with fixes. Then build."));
    connect(m_check, &QPushButton::clicked, this, &StoryStudioWorkspace::openCheckStory);
    buildRow->addWidget(m_check);
    m_build = new QPushButton(loadIcon(QStringLiteral("scene")), tr("Build Scenes"), panel);
    m_build->setObjectName(QStringLiteral("BuildScenes"));
    m_build->setProperty("primary", true);
    m_build->setToolTip(tr("Make the scenes and any missing characters. You can undo it."));
    connect(m_build, &QPushButton::clicked, this, [this] {
        if (buildScenes(true) && m_showBuild->isChecked())
            emit buildTourRequested(builtSceneIds(), m_newCharacterIds);
    });
    buildRow->addWidget(m_build);
    m_drawButton = new QPushButton(tr("Draw Backgrounds…"), panel);
    m_drawButton->setObjectName(QStringLiteral("DrawBackgroundsButton"));
    m_drawButton->setToolTip(tr("Let an AI drawing model on this computer draw a background picture for each scene, "
                                "in your video style"));
    connect(m_drawButton, &QPushButton::clicked, this, &StoryStudioWorkspace::openDrawBackgrounds);
    buildRow->addWidget(m_drawButton);
    m_drawThingsButton = new QPushButton(tr("Draw Things…"), panel);
    m_drawThingsButton->setObjectName(QStringLiteral("DrawThingsButton"));
    m_drawThingsButton->setToolTip(tr("Let an AI drawing model on this computer draw the things the story names "
                                      "(a biscuit packet, a cup …) instead of simple shapes"));
    connect(m_drawThingsButton, &QPushButton::clicked, this, &StoryStudioWorkspace::openDrawThings);
    buildRow->addWidget(m_drawThingsButton);
    m_showBuild = new QCheckBox(tr("Show me how it's built"), panel);
    m_showBuild->setObjectName(QStringLiteral("ShowBuildTour"));
    m_showBuild->setChecked(true);
    m_showBuild->setToolTip(tr("After building, a cursor shows the steps: new characters made, the background, the characters dragged in, "
                               "the motions and the voices. Skip it at any time (Esc)."));
    connect(m_showBuild, &QCheckBox::toggled, this, &StoryStudioWorkspace::showBuildTourChanged);
    buildRow->addWidget(m_showBuild);
    m_makeVoices = new QPushButton(loadIcon(QStringLiteral("audio")), tr("Make Voices"), panel);
    m_makeVoices->setObjectName(QStringLiteral("MakeVoices"));
    m_makeVoices->setToolTip(tr("Read the dialogue of the built scenes aloud with the chosen voices. "
                                "The voices go in place of the placeholders. You can undo it."));
    m_makeVoices->hide();
    connect(m_makeVoices, &QPushButton::clicked, this, [this] { makeVoices(true); });
    buildRow->addWidget(m_makeVoices);
    l->addLayout(buildRow);
    return panel;
}

QWidget* StoryStudioWorkspace::buildDetails(QWidget* parent)
{
    m_details = new QStackedWidget(parent);
    m_details->setObjectName(QStringLiteral("StoryDetails"));

    auto* none = new QLabel(tr("Select a scene or a moment to change it."), m_details);
    none->setObjectName(QStringLiteral("Muted"));
    none->setAlignment(Qt::AlignCenter);
    m_details->addWidget(none);

    // Scene
    auto* sceneBox = new QGroupBox(tr("Scene"), m_details);
    {
        auto* f = new QFormLayout(sceneBox);
        m_sceneTitle = new QLineEdit(sceneBox);
        m_sceneTitle->setObjectName(QStringLiteral("StorySceneTitle"));
        m_sceneTitle->setMaxLength(100);
        f->addRow(tr("Title"), m_sceneTitle);
        m_sceneSetting = new QComboBox(sceneBox);
        m_sceneSetting->setObjectName(QStringLiteral("StorySceneSetting"));
        for (const scene::SceneTemplate& t : scene::sceneTemplates())
            m_sceneSetting->addItem(t.name, t.id);
        f->addRow(tr("Background"), m_sceneSetting);
        m_sceneLight = new QComboBox(sceneBox);
        m_sceneLight->setObjectName(QStringLiteral("StorySceneLight"));
        m_sceneLight->setToolTip(tr("Time of day. Automatic uses the background's own light."));
        m_sceneLight->addItem(tr("Automatic"), QString());
        for (const scene::LightingPreset& lp : scene::lightingPresets()) {
            if (lp.id != QLatin1String("none"))
                m_sceneLight->addItem(lp.name, lp.id);
        }
        f->addRow(tr("Light"), m_sceneLight);
        m_sceneStill = new QCheckBox(tr("Keep the camera still"), sceneBox);
        m_sceneStill->setObjectName(QStringLiteral("StorySceneStillCamera"));
        m_sceneStill->setToolTip(tr("Otherwise the camera moves gently closer to whoever speaks and back out for "
                                    "big moves."));
        f->addRow(QString(), m_sceneStill);
        auto* remove = new QPushButton(loadIcon(QStringLiteral("trash")), tr("Remove Scene"), sceneBox);
        remove->setObjectName(QStringLiteral("StoryRemoveScene"));
        f->addRow(QString(), remove);
        auto apply = [this] {
            const auto [s, b] = selection();
            if (!m_updating && s >= 0)
                updateScene(s, m_sceneTitle->text(), m_sceneSetting->currentData().toString(),
                            m_sceneLight->currentData().toString(), m_sceneStill->isChecked());
        };
        connect(m_sceneTitle, &QLineEdit::editingFinished, this, apply);
        connect(m_sceneSetting, &QComboBox::currentIndexChanged, this, apply);
        connect(m_sceneLight, &QComboBox::currentIndexChanged, this, apply);
        connect(m_sceneStill, &QCheckBox::toggled, this, apply);
        connect(remove, &QPushButton::clicked, this, [this] {
            if (const auto [s, b] = selection(); s >= 0)
                removeScene(s);
        });
    }
    m_details->addWidget(sceneBox);

    // Moment
    auto* beatBox = new QGroupBox(tr("Moment"), m_details);
    {
        auto* f = new QFormLayout(beatBox);
        m_beatKind = new QLabel(beatBox);
        f->addRow(tr("Kind"), m_beatKind);
        m_beatWho = new QComboBox(beatBox);
        m_beatWho->setObjectName(QStringLiteral("StoryBeatWho"));
        f->addRow(tr("Who"), m_beatWho);
        m_beatText = new QLineEdit(beatBox);
        m_beatText->setObjectName(QStringLiteral("StoryBeatText"));
        m_beatText->setMaxLength(story::kMaxBeatTextLength);
        f->addRow(tr("Text"), m_beatText);
        m_beatMotion = new QComboBox(beatBox);
        m_beatMotion->setObjectName(QStringLiteral("StoryBeatMotion"));
        m_beatMotion->addItem(tr("No motion"), QString());
        for (const scene::AnimationPreset& p : scene::animationPresets())
            m_beatMotion->addItem(p.name, p.id);
        f->addRow(tr("Motion"), m_beatMotion);
        m_beatFace = new QComboBox(beatBox);
        m_beatFace->setObjectName(QStringLiteral("StoryBeatFace"));
        m_beatFace->addItem(tr("No change"), QString());
        for (const character::Expression& e : character::builtInExpressions())
            m_beatFace->addItem(e.name, e.id);
        f->addRow(tr("Face"), m_beatFace);
        m_beatLight = new QComboBox(beatBox);
        m_beatLight->setObjectName(QStringLiteral("StoryBeatLight"));
        m_beatLight->addItem(tr("No change"), QString());
        for (const scene::AnimationPreset& p : scene::lightChanges())
            m_beatLight->addItem(p.name.section(QStringLiteral(": "), 1), p.id);
        m_beatLight->setToolTip(tr("The light changes during this moment: sunset, night falls, lights off …"));
        f->addRow(tr("Light"), m_beatLight);
        m_beatSeconds = new QDoubleSpinBox(beatBox);
        m_beatSeconds->setObjectName(QStringLiteral("StoryBeatSeconds"));
        m_beatSeconds->setRange(story::kMinBeatSeconds, story::kMaxBeatSeconds);
        m_beatSeconds->setDecimals(1);
        m_beatSeconds->setSingleStep(0.5);
        m_beatSeconds->setSuffix(tr(" s"));
        f->addRow(tr("Length"), m_beatSeconds);
        m_beatTogether = new QCheckBox(tr("Starts together with the moment before"), beatBox);
        m_beatTogether->setObjectName(QStringLiteral("StoryBeatTogether"));
        f->addRow(QString(), m_beatTogether);
        m_beatNote = new QLabel(beatBox);
        m_beatNote->setObjectName(QStringLiteral("Muted"));
        m_beatNote->setWordWrap(true);
        f->addRow(QString(), m_beatNote);
        auto* remove = new QPushButton(loadIcon(QStringLiteral("trash")), tr("Remove Moment"), beatBox);
        remove->setObjectName(QStringLiteral("StoryRemoveBeat"));
        f->addRow(QString(), remove);

        connect(m_beatWho, &QComboBox::currentIndexChanged, this, [this] { beatEdited(); });
        connect(m_beatText, &QLineEdit::editingFinished, this, [this] { beatEdited(); });
        connect(m_beatMotion, &QComboBox::currentIndexChanged, this, [this] { beatEdited(); });
        connect(m_beatFace, &QComboBox::currentIndexChanged, this, [this] { beatEdited(); });
        connect(m_beatLight, &QComboBox::currentIndexChanged, this, [this] { beatEdited(); });
        connect(m_beatSeconds, &QDoubleSpinBox::valueChanged, this, [this] {
            const auto [s, b] = selection();
            beatEdited(1000 + s * 1000 + b); // spin-box steps of one moment merge
        });
        connect(m_beatTogether, &QCheckBox::toggled, this, [this] { beatEdited(); });
        connect(remove, &QPushButton::clicked, this, [this] {
            if (const auto [s, b] = selection(); s >= 0 && b >= 0)
                removeBeat(s, b);
        });
    }
    m_details->addWidget(beatBox);
    return m_details;
}

// --------------------------------------------------------------------------
// Project
// --------------------------------------------------------------------------

void StoryStudioWorkspace::setProject(Project* project)
{
    if (m_project) {
        commitText();
        disconnect(&m_project->characters(), nullptr, this, nullptr);
        disconnect(&m_project->scenes(), nullptr, this, nullptr);
        disconnect(m_project, nullptr, this, nullptr);
    }
    m_commitTimer->stop();
    m_project = project;
    m_parseWarnings.clear();
    m_buildWarnings.clear();
    m_result->clear();
    m_stack->setCurrentIndex(project ? 1 : 0);
    if (project) {
        connect(project, &Project::storyChanged, this, &StoryStudioWorkspace::onStoryChanged);
        character::CharacterLibrary& chars = project->characters();
        auto castChanged = [this] {
            refreshCast();
            refreshWarnings();
        };
        connect(&chars, &character::CharacterLibrary::characterAdded, this, castChanged);
        connect(&chars, &character::CharacterLibrary::characterRemoved, this, castChanged);
        connect(&chars, &character::CharacterLibrary::characterChanged, this, castChanged);
        connect(&chars, &character::CharacterLibrary::libraryReset, this, castChanged);
        auto scenesChanged = [this] {
            m_open->setVisible(!sceneIdForOpening().isEmpty());
            m_makeVoices->setEnabled(m_voices && !m_voices->voices().isEmpty() && !sceneIdForOpening().isEmpty());
        };
        connect(&project->scenes(), &scene::SceneLibrary::sceneAdded, this, scenesChanged);
        connect(&project->scenes(), &scene::SceneLibrary::sceneRemoved, this, scenesChanged);
        connect(&project->scenes(), &scene::SceneLibrary::libraryReset, this, scenesChanged);
    }
    refreshText();
    onStoryChanged();
}

void StoryStudioWorkspace::activated()
{
    refreshCast();
    refreshWarnings();
}

void StoryStudioWorkspace::hideEvent(QHideEvent* event)
{
    commitText();
    Workspace::hideEvent(event);
}

const story::Storyboard* StoryStudioWorkspace::storyboard() const
{
    return m_project ? &m_project->story().board : nullptr;
}

QStringList StoryStudioWorkspace::warnings() const
{
    QStringList out;
    for (int i = 0; i < m_warnings->count(); ++i)
        out << m_warnings->item(i)->text();
    return out;
}

bool StoryStudioWorkspace::applyStory(const StoryDocument& doc, const QString& undoText, int mergeKey)
{
    if (!m_project)
        return false;
    if (auto st = m_project->setStory(doc, undoText, mergeKey); !st.ok()) {
        QMessageBox::warning(this, tr("Story Studio"), st.error());
        refreshBoard(); // put the widgets back
        return false;
    }
    return true;
}

void StoryStudioWorkspace::onStoryChanged()
{
    refreshText();
    refreshStyle();
    refreshBoard();
    refreshCast();
    refreshWarnings();
}

// --------------------------------------------------------------------------
// Text
// --------------------------------------------------------------------------

QString StoryStudioWorkspace::storyText() const { return m_text->toPlainText(); }

void StoryStudioWorkspace::setStoryText(const QString& text)
{
    m_text->setPlainText(text);
    commitText();
}

void StoryStudioWorkspace::setStoryWriter(StoryWriterService* writer)
{
    m_writer = writer;
    m_aiWriter->setVisible(writer != nullptr);
}

void StoryStudioWorkspace::openStoryWriter()
{
    if (!m_project || !m_writer)
        return;
    commitText();
    QStringList known;
    for (const character::Character& c : m_project->characters().characters())
        known << c.name;
    StoryWriterDialog dialog(*m_writer, m_project->story().text, known, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    useScript(dialog.script(), dialog.makeStoryboard());
}

bool StoryStudioWorkspace::useScript(const QString& script, bool makeBoard)
{
    if (!m_project || script.trimmed().isEmpty())
        return false;
    commitText();
    StoryDocument doc = m_project->story();
    doc.text = script.left(story::kMaxStoryTextLength);
    if (doc.text != m_project->story().text) {
        if (auto st = m_project->setStory(doc, tr("Use AI script")); !st.ok()) {
            emit statusMessage(st.error());
            return false;
        }
    }
    refreshText();
    if (makeBoard)
        return makeStoryboard(true);
    emit statusMessage(tr("Script added. Click Make Storyboard to continue."));
    return true;
}

void StoryStudioWorkspace::openVideoStyle()
{
    if (!m_project)
        return;
    const VideoSettings& v = m_project->manifest().video;
    VideoStyleDialog dialog(m_project->sounds().ffmpegPath(), m_project->story().style, QSize(v.width, v.height),
                            this);
    if (dialog.exec() != QDialog::Accepted || dialog.videoStyle().isEmpty())
        return;
    setVideoStyle(dialog.videoStyle(), dialog.useVideoShape());
}

bool StoryStudioWorkspace::setVideoStyle(const style::VideoStyle& videoStyle, bool useShape)
{
    if (!m_project || videoStyle.isEmpty())
        return false;
    commitText();
    StoryDocument doc = m_project->story();
    // The storyboard's moments take the new pace (undoing the old one).
    const double before = doc.style.isEmpty() ? 1.0 : doc.style.paceFactor();
    style::scalePace(doc.board, videoStyle.paceFactor() / before);
    doc.style = videoStyle;
    if (!applyStory(doc, tr("Use video style")))
        return false;
    if (useShape) {
        const QSize size = style::projectSizeFor(videoStyle);
        VideoSettings video = m_project->manifest().video;
        video.width = size.width();
        video.height = size.height();
        if (auto st = m_project->setVideoSettings(video); !st.ok())
            QMessageBox::warning(this, tr("Style from Video"), st.error());
    }
    emit statusMessage(tr("Style from \"%1\" is used. Build Scenes to see your story in it.").arg(videoStyle.source));
    return true;
}

bool StoryStudioWorkspace::removeVideoStyle()
{
    if (!m_project || m_project->story().style.isEmpty())
        return false;
    commitText();
    StoryDocument doc = m_project->story();
    style::scalePace(doc.board, 1.0 / doc.style.paceFactor());
    doc.style = {};
    if (!applyStory(doc, tr("Remove video style")))
        return false;
    emit statusMessage(tr("Video style removed. Build Scenes to use the app's own colours again."));
    return true;
}

void StoryStudioWorkspace::openCheckStory()
{
    if (!m_project || m_project->story().board.scenes.isEmpty())
        return;
    commitText();
    const character::CharacterLibrary* lib = &m_project->characters();
    CheckStoryDialog dialog(m_project->story().board, [lib](const QString& id) { return lib->find(id); }, this);
    if (m_settings)
        dialog.setOnline(m_settings->geminiSettings()); // TD-053
    if (dialog.exec() != QDialog::Accepted)
        return;
    if (dialog.changed())
        useCheckedStoryboard(dialog.board());
    if (dialog.outcome() == CheckStoryDialog::DrawBackgrounds) {
        openDrawBackgrounds();
    } else if (dialog.outcome() == CheckStoryDialog::DrawThings) {
        openDrawThings();
    } else if (dialog.outcome() == CheckStoryDialog::Build) {
        if (buildScenes(true) && m_showBuild->isChecked())
            emit buildTourRequested(builtSceneIds(), m_newCharacterIds);
    }
}

bool StoryStudioWorkspace::useCheckedStoryboard(const story::Storyboard& board)
{
    if (!m_project)
        return false;
    StoryDocument doc = m_project->story();
    if (doc.board == board)
        return false;
    doc.board = board;
    return applyStory(doc, tr("Fix story actions"));
}

void StoryStudioWorkspace::openDrawBackgrounds() { openDrawing(false); }

void StoryStudioWorkspace::openDrawThings() { openDrawing(true); }

void StoryStudioWorkspace::openDrawing(bool things)
{
    if (!m_project || m_project->story().board.scenes.isEmpty())
        return;
    commitText();
    const VideoSettings& v = m_project->manifest().video;
    const QString work = QDir(m_project->rootPath()).filePath(QStringLiteral(".drawing"));
    Project* project = m_project;
    auto import = [project](const QString& file) -> Result<QString> {
        auto r = project->assets().importFile(file);
        if (!r.ok())
            return r.status();
        return r.value().record.id;
    };
    DrawBackgroundsDialog dialog(things ? DrawBackgroundsDialog::Kind::Things : DrawBackgroundsDialog::Kind::Backgrounds,
                                 m_settings ? m_settings->drawingDirectory() : AppSettings::builtInDrawingDirectory(),
                                 m_settings ? m_settings->drawingModel() : QString(),
                                 m_project->story().board.scenes, m_project->story().style, QSizeF(v.width, v.height),
                                 work, import, this);
    if (m_settings)
        dialog.setOnline(m_settings->geminiSettings()); // TD-053
    const bool accepted = dialog.exec() == QDialog::Accepted;
    QDir(work).removeRecursively();
    if (m_settings) {
        m_settings->setDrawingDirectory(dialog.folder());
        if (!dialog.modelId().isEmpty())
            m_settings->setDrawingModel(dialog.modelId());
    }
    if (m_project != project)
        return;
    if (accepted && !dialog.changes().isEmpty()) {
        if (things)
            setThingPictures(dialog.thingChanges());
        else
            setScenePictures(dialog.changes());
        return;
    }
    // Not used: pictures drawn now that nothing else uses leave the project.
    QSet<QString> used;
    for (const story::StoryScene& s : m_project->story().board.scenes) {
        used.insert(s.picture);
        for (const story::StoryProp& p : s.props)
            used.insert(p.assetId);
    }
    for (const scene::Scene& s : m_project->scenes().scenes()) {
        for (const scene::SceneObject& o : s.objects)
            used.insert(o.refId);
    }
    for (const QString& id : dialog.changes()) {
        if (!id.isEmpty() && !used.contains(id))
            (void)m_project->assets().remove(id);
    }
}

bool StoryStudioWorkspace::setScenePictures(const QHash<int, QString>& pictures)
{
    if (!m_project || pictures.isEmpty())
        return false;
    commitText();
    StoryDocument doc = m_project->story();
    int drawn = 0, simple = 0;
    for (auto it = pictures.cbegin(); it != pictures.cend(); ++it) {
        if (it.key() < 0 || it.key() >= doc.board.scenes.size())
            continue;
        doc.board.scenes[it.key()].picture = it.value();
        (it.value().isEmpty() ? simple : drawn) += 1;
    }
    if (doc == m_project->story() || !applyStory(doc, tr("Draw backgrounds")))
        return false;
    emit statusMessage(drawn > 0 ? tr("%n drawn background(s) added. Click Build Scenes to see them.", nullptr, drawn)
                                 : tr("%n scene(s) use the simple background again. Click Build Scenes.", nullptr,
                                      simple));
    return true;
}

bool StoryStudioWorkspace::setThingPictures(const QHash<QString, QString>& pictures)
{
    if (!m_project || pictures.isEmpty())
        return false;
    commitText();
    StoryDocument doc = m_project->story();
    int drawn = 0, simple = 0;
    for (auto it = pictures.cbegin(); it != pictures.cend(); ++it) {
        doc.board = story::withThingPicture(doc.board, it.key(), it.value());
        (it.value().isEmpty() ? simple : drawn) += 1;
    }
    if (doc == m_project->story() || !applyStory(doc, tr("Draw things")))
        return false;
    emit statusMessage(drawn > 0 ? tr("%n drawn thing(s) added. Click Build Scenes to see them.", nullptr, drawn)
                                 : tr("%n thing(s) are simple shapes again. Click Build Scenes.", nullptr, simple));
    return true;
}

void StoryStudioWorkspace::refreshStyle()
{
    const style::VideoStyle* st = m_project && !m_project->story().style.isEmpty() ? &m_project->story().style : nullptr;
    m_styleRow->setVisible(st != nullptr);
    m_styleButton->setEnabled(m_project != nullptr);
    if (st)
        m_styleInfo->setText(tr("<b>Style:</b> %1 — %2").arg(st->source.toHtmlEscaped(), st->summary().toHtmlEscaped()));
}

void StoryStudioWorkspace::insertExample()
{
    if (!m_project)
        return;
    if (!m_text->toPlainText().trimmed().isEmpty() &&
        QMessageBox::question(this, tr("Example"), tr("Replace your story with the example?")) != QMessageBox::Yes)
        return;
    setStoryText(story::exampleStory());
    emit statusMessage(tr("Example story added. Click Make Storyboard to continue."));
}

void StoryStudioWorkspace::commitText()
{
    m_commitTimer->stop();
    if (!m_project)
        return;
    const QString text = m_text->toPlainText();
    if (text == m_project->story().text)
        return;
    StoryDocument doc = m_project->story();
    doc.text = text;
    if (auto st = m_project->setStory(doc, tr("Edit story"), kTypingMergeKey); !st.ok())
        emit statusMessage(st.error());
}

void StoryStudioWorkspace::refreshText()
{
    const QString text = m_project ? m_project->story().text : QString();
    if (m_text->toPlainText() == text)
        return;
    // Undo/redo or another project: show the stored text.
    m_commitTimer->stop();
    // Put the cursor at the end of what changed, like an editor's own undo.
    const QString old = m_text->toPlainText();
    qsizetype prefix = 0;
    while (prefix < old.size() && prefix < text.size() && old.at(prefix) == text.at(prefix))
        ++prefix;
    qsizetype suffix = 0;
    while (suffix < old.size() - prefix && suffix < text.size() - prefix &&
           old.at(old.size() - 1 - suffix) == text.at(text.size() - 1 - suffix))
        ++suffix;
    const bool wasUpdating = std::exchange(m_updating, true);
    m_text->setPlainText(text);
    QTextCursor c = m_text->textCursor();
    c.setPosition(int(text.size() - suffix));
    m_text->setTextCursor(c);
    m_updating = wasUpdating;
}

// --------------------------------------------------------------------------
// Storyboard
// --------------------------------------------------------------------------

QList<story::CastMember> StoryStudioWorkspace::libraryCast() const
{
    QList<story::CastMember> out;
    if (m_project) {
        for (const character::Character& c : m_project->characters().characters())
            out << story::CastMember{c.name, c.id};
    }
    return out;
}

bool StoryStudioWorkspace::makeStoryboard(bool confirm)
{
    if (!m_project)
        return false;
    commitText();
    const StoryDocument& current = m_project->story();
    if (current.text.trimmed().isEmpty()) {
        QMessageBox::information(this, tr("Make Storyboard"), tr("Write or paste a story first, or click Example."));
        return false;
    }
    if (confirm && !current.board.isEmpty() &&
        QMessageBox::question(this, tr("Make Storyboard"),
                              tr("Make the storyboard again from the text? Changes you made to the storyboard are "
                                 "replaced. Scenes you already built stay, and Build Scenes updates them.")) !=
            QMessageBox::Yes)
        return false;

    story::ParseResult parsed = story::parseStory(current.text, libraryCast());
    style::applyPace(parsed.board, current.style); // moments as long as the video's shots
    // Keep what the user chose before: built scenes (by position) and casting.
    for (int i = 0; i < parsed.board.scenes.size() && i < current.board.scenes.size(); ++i) {
        parsed.board.scenes[i].sceneId = current.board.scenes.at(i).sceneId;
        parsed.board.scenes[i].picture = current.board.scenes.at(i).picture;
    }
    for (story::CastMember& m : parsed.board.cast) {
        if (const story::CastMember* old = current.board.castMember(m.name)) {
            if (!old->characterId.isEmpty())
                m.characterId = old->characterId;
            m.voiceId = old->voiceId;
        }
    }
    StoryDocument doc = current;
    doc.board = parsed.board;
    m_parseWarnings = parsed.warnings;
    m_buildWarnings.clear();
    if (!applyStory(doc, tr("Make storyboard"))) {
        refreshWarnings();
        return false;
    }
    refreshWarnings(); // the parse warnings change even when the storyboard does not
    if (m_tree->topLevelItemCount() > 0)
        m_tree->setCurrentItem(m_tree->topLevelItem(0));
    emit statusMessage(tr("Storyboard: %n scene(s), %1 moment(s).", nullptr, int(doc.board.scenes.size()))
                           .arg(doc.board.beatCount()));
    return !doc.board.scenes.isEmpty();
}

std::pair<int, int> StoryStudioWorkspace::selection() const
{
    const QTreeWidgetItem* item = m_tree->currentItem();
    if (!item)
        return {-1, -1};
    return {item->data(0, kSceneRole).toInt(), item->data(0, kBeatRole).toInt()};
}

bool StoryStudioWorkspace::selectItem(int scene, int beat)
{
    if (scene < 0 || scene >= m_tree->topLevelItemCount())
        return false;
    QTreeWidgetItem* item = m_tree->topLevelItem(scene);
    if (beat >= 0) {
        if (beat >= item->childCount())
            return false;
        item = item->child(beat);
    }
    m_tree->setCurrentItem(item);
    return true;
}

void StoryStudioWorkspace::refreshBoard()
{
    const auto [selScene, selBeat] = selection();
    const bool wasUpdating = std::exchange(m_updating, true);
    m_tree->clear();
    const story::Storyboard* board = storyboard();
    double total = 0;
    if (board) {
        for (int s = 0; s < board->scenes.size(); ++s) {
            const StoryScene& sc = board->scenes.at(s);
            auto* sceneItem = new QTreeWidgetItem(m_tree);
            QString place = settingName(sc.setting);
            for (const scene::LightingPreset& lp : scene::lightingPresets()) {
                if (!sc.light.isEmpty() && lp.id == sc.light)
                    place += QStringLiteral(", ") + lp.name.toLower();
            }
            sceneItem->setText(0, QStringLiteral("%1. %2  ·  %3").arg(s + 1).arg(sc.title, place));
            sceneItem->setText(4, clock(sc.seconds()));
            sceneItem->setData(0, kSceneRole, s);
            sceneItem->setData(0, kBeatRole, -1);
            QFont bold = sceneItem->font(0);
            bold.setBold(true);
            sceneItem->setFont(0, bold);
            if (!sc.sceneId.isEmpty() && m_project && m_project->scenes().contains(sc.sceneId))
                sceneItem->setToolTip(0, tr("Built: Build Scenes updates this scene."));
            total += sc.seconds() + 1.0; // lead-in and end pause
            for (int b = 0; b < sc.beats.size(); ++b) {
                const StoryBeat& beat = sc.beats.at(b);
                auto* item = new QTreeWidgetItem(sceneItem);
                item->setText(0, beatLabel(beat));
                item->setText(1, beat.kind == BeatKind::Narration ? tr("Narrator") : beat.character);
                QString motion = motionName(beat.motion);
                if (!beat.light.isEmpty()) {
                    for (const scene::AnimationPreset& p : scene::lightChanges()) {
                        if (p.id == beat.light)
                            motion = beat.motion.isEmpty() ? p.name : motion + QStringLiteral(" · ") + p.name;
                    }
                }
                item->setText(2, motion);
                item->setText(3, faceName(beat.expression));
                item->setText(4, (beat.withPrevious ? QStringLiteral("‖ ") : QString()) +
                                     tr("%1 s").arg(beat.seconds, 0, 'f', 1));
                item->setData(0, kSceneRole, s);
                item->setData(0, kBeatRole, b);
                item->setToolTip(0, beat.text);
                if (beat.withPrevious)
                    item->setToolTip(4, tr("Starts together with the moment before"));
                if (!beat.note.isEmpty()) {
                    item->setIcon(0, loadIcon(QStringLiteral("warning")));
                    item->setToolTip(0, beat.note);
                }
            }
            sceneItem->setExpanded(true);
        }
        m_summary->setText(board->scenes.isEmpty()
                               ? QString()
                               : tr("%n scene(s), %1 moment(s), about %2", nullptr, int(board->scenes.size()))
                                     .arg(board->beatCount())
                                     .arg(clock(total)));
    } else {
        m_summary->clear();
    }
    m_updating = wasUpdating;
    if (!selectItem(selScene, selBeat) && !selectItem(selScene))
        m_tree->setCurrentItem(nullptr);
    m_build->setEnabled(board && !board->scenes.isEmpty());
    m_check->setEnabled(board && !board->scenes.isEmpty());
    m_drawButton->setEnabled(board && !board->scenes.isEmpty());
    m_drawThingsButton->setEnabled(board && std::any_of(board->scenes.begin(), board->scenes.end(),
                                                        [](const story::StoryScene& s) {
                                                            return !story::thingsToShow(s).isEmpty();
                                                        }));
    m_open->setVisible(!sceneIdForOpening().isEmpty());
    refreshDetails();
}

void StoryStudioWorkspace::refreshDetails()
{
    const auto [s, b] = selection();
    const story::Storyboard* board = storyboard();
    if (!board || s < 0 || s >= board->scenes.size()) {
        m_details->setCurrentIndex(0);
        return;
    }
    const StoryScene& sc = board->scenes.at(s);
    const bool wasUpdating = std::exchange(m_updating, true);
    if (b < 0) {
        m_details->setCurrentIndex(1);
        m_sceneTitle->setText(sc.title);
        selectData(m_sceneSetting, sc.setting);
        selectData(m_sceneLight, sc.light);
        m_sceneStill->setChecked(sc.stillCamera);
    } else if (b < sc.beats.size()) {
        m_details->setCurrentIndex(2);
        const StoryBeat& beat = sc.beats.at(b);
        m_beatKind->setText(story::displayName(beat.kind));
        m_beatWho->clear();
        if (beat.kind == BeatKind::Narration) {
            m_beatWho->addItem(tr("Narrator"), QString());
        } else {
            for (const story::CastMember& m : board->cast)
                m_beatWho->addItem(m.name, m.name);
            if (m_beatWho->findData(beat.character) < 0)
                m_beatWho->addItem(beat.character, beat.character);
            selectData(m_beatWho, beat.character);
        }
        m_beatWho->setEnabled(beat.kind != BeatKind::Narration);
        m_beatText->setText(beat.text);
        const bool character = beat.kind != BeatKind::Narration;
        m_beatMotion->setEnabled(character);
        m_beatFace->setEnabled(character);
        selectData(m_beatMotion, beat.motion);
        selectData(m_beatFace, beat.expression);
        selectData(m_beatLight, beat.light);
        m_beatSeconds->setValue(beat.seconds);
        m_beatTogether->setChecked(beat.withPrevious);
        m_beatTogether->setEnabled(b > 0);
        m_beatNote->setText(beat.note);
        m_beatNote->setVisible(!beat.note.isEmpty());
    } else {
        m_details->setCurrentIndex(0);
    }
    m_updating = wasUpdating;
}

void StoryStudioWorkspace::beatEdited(int mergeKey)
{
    if (m_updating || !m_project)
        return;
    const auto [s, b] = selection();
    const story::Storyboard& board = m_project->story().board;
    if (s < 0 || b < 0 || s >= board.scenes.size() || b >= board.scenes.at(s).beats.size())
        return;
    StoryBeat beat = board.scenes.at(s).beats.at(b);
    if (beat.kind != BeatKind::Narration)
        beat.character = m_beatWho->currentData().toString();
    beat.text = m_beatText->text();
    const QString motion = m_beatMotion->currentData().toString();
    if (motion != beat.motion && !motion.isEmpty())
        beat.note.clear(); // the user chose a motion: the note no longer applies
    beat.motion = motion;
    beat.expression = m_beatFace->currentData().toString();
    beat.light = m_beatLight->currentData().toString();
    beat.seconds = m_beatSeconds->value();
    beat.withPrevious = b > 0 && m_beatTogether->isChecked();
    updateBeat(s, b, beat, mergeKey);
}

bool StoryStudioWorkspace::updateScene(int scene, const QString& title, const QString& setting,
                                       const QString& light, bool stillCamera)
{
    if (!m_project || scene < 0 || scene >= m_project->story().board.scenes.size())
        return false;
    StoryDocument doc = m_project->story();
    StoryScene& sc = doc.board.scenes[scene];
    if (sc.title == title.trimmed() && sc.setting == setting && sc.light == light && sc.stillCamera == stillCamera)
        return false;
    sc.title = title.trimmed();
    sc.setting = setting;
    sc.light = light;
    sc.stillCamera = stillCamera;
    return applyStory(doc, tr("Change storyboard scene"));
}

bool StoryStudioWorkspace::updateBeat(int scene, int beat, const StoryBeat& value, int mergeKey)
{
    if (!m_project || scene < 0 || scene >= m_project->story().board.scenes.size())
        return false;
    StoryDocument doc = m_project->story();
    QList<StoryBeat>& beats = doc.board.scenes[scene].beats;
    if (beat < 0 || beat >= beats.size() || beats.at(beat) == value)
        return false;
    beats[beat] = value;
    if (beat == 0)
        beats[beat].withPrevious = false;
    if (value.kind != BeatKind::Narration && !doc.board.castMember(value.character))
        doc.board.cast << story::CastMember{value.character, {}};
    return applyStory(doc, tr("Change moment"), mergeKey);
}

bool StoryStudioWorkspace::removeScene(int scene)
{
    if (!m_project || scene < 0 || scene >= m_project->story().board.scenes.size())
        return false;
    StoryDocument doc = m_project->story();
    doc.board.scenes.removeAt(scene);
    return applyStory(doc, tr("Remove storyboard scene"));
}

bool StoryStudioWorkspace::removeBeat(int scene, int beat)
{
    if (!m_project || scene < 0 || scene >= m_project->story().board.scenes.size())
        return false;
    StoryDocument doc = m_project->story();
    QList<StoryBeat>& beats = doc.board.scenes[scene].beats;
    if (beat < 0 || beat >= beats.size())
        return false;
    beats.removeAt(beat);
    if (!beats.isEmpty())
        beats[0].withPrevious = false;
    return applyStory(doc, tr("Remove moment"));
}

bool StoryStudioWorkspace::setCastCharacter(const QString& name, const QString& characterId)
{
    if (!m_project)
        return false;
    StoryDocument doc = m_project->story();
    story::CastMember* m = doc.board.castMember(name);
    if (!m || m->characterId == characterId)
        return false;
    m->characterId = characterId;
    return applyStory(doc, tr("Choose who plays %1").arg(name));
}

bool StoryStudioWorkspace::setCastVoice(const QString& name, const QString& voiceId)
{
    if (!m_project)
        return false;
    StoryDocument doc = m_project->story();
    if (name.isEmpty()) {
        if (doc.narratorVoice == voiceId)
            return false;
        doc.narratorVoice = voiceId;
        return applyStory(doc, tr("Choose the narrator's voice"));
    }
    story::CastMember* m = doc.board.castMember(name);
    if (!m || m->voiceId == voiceId)
        return false;
    m->voiceId = voiceId;
    return applyStory(doc, tr("Choose the voice of %1").arg(name));
}

void StoryStudioWorkspace::setVoices(VoiceService* voices)
{
    if (m_voices)
        disconnect(m_voices, nullptr, this, nullptr);
    m_voices = voices;
    if (m_voices)
        connect(m_voices, &VoiceService::voicesChanged, this, &StoryStudioWorkspace::refreshCast);
    refreshCast();
}

bool StoryStudioWorkspace::makeVoices(bool confirm)
{
    if (!m_project || !m_voices)
        return false;
    commitText();
    if (m_voices->voices().isEmpty()) {
        QMessageBox::information(this, tr("Make Voices"),
                                 tr("No voices are installed. See Settings → Voices."));
        return false;
    }
    QList<scene::Scene> scenes;
    QStringList speakers;
    for (const StoryScene& sc : m_project->story().board.scenes) {
        if (const scene::Scene* s = m_project->scenes().find(sc.sceneId)) {
            scenes << *s;
            for (const audio::AudioTrack& t : s->audio.tracks) {
                for (const audio::AudioClip& c : t.clips)
                    speakers << c.speaker;
            }
        }
    }
    if (scenes.isEmpty()) {
        m_result->setText(tr("Build the scenes first: Make Voices reads the lines of the built scenes."));
        return false;
    }
    speakers.removeDuplicates();
    const QMap<QString, QString> chosen = m_voices->voicesFor(*m_project, speakers);
    const auto voiceFor = [&chosen](const QString& who) { return chosen.value(who, chosen.value(QString())); };
    QList<speech::VoiceLine> lines = speech::voiceLines(scenes, false, voiceFor);
    if (lines.isEmpty()) {
        const QList<speech::VoiceLine> again = speech::voiceLines(scenes, true, voiceFor);
        if (again.isEmpty()) {
            m_result->setText(tr("There are no lines to speak: every line has a recording, or there is no "
                                 "dialogue."));
            return false;
        }
        if (confirm && QMessageBox::question(this, tr("Make Voices"),
                                             tr("Every line already has a voice. Make the %n line(s) again with "
                                                "the voices chosen now? Recordings are kept.",
                                                nullptr, int(again.size()))) != QMessageBox::Yes)
            return false;
        lines = again;
    }
    const speech::VoiceApplyResult r = m_voices->makeVoices(this, *m_project, lines, tr("Make voices"));
    m_result->setText(VoiceService::describe(r));
    emit statusMessage(VoiceService::describe(r));
    return r.made > 0;
}

void StoryStudioWorkspace::refreshCast()
{
    const story::Storyboard* board = storyboard();
    const bool wasUpdating = std::exchange(m_updating, true);
    const QList<speech::Voice> voices = m_voices ? m_voices->voices() : QList<speech::Voice>();
    // What "Automatic" means for each character: the voices they would get
    // if nobody chose one.
    QMap<QString, QString> automatic;
    if (m_voices && m_project) {
        StoryDocument plain = m_project->story();
        plain.narratorVoice.clear();
        for (story::CastMember& m : plain.board.cast)
            m.voiceId.clear();
        automatic = speech::storyVoices(plain, voices, m_voices->defaultVoice());
    }
    const auto voiceName = [&voices](const QString& id) {
        for (const speech::Voice& v : voices) {
            if (v.id == id)
                return v.name;
        }
        return QString();
    };
    m_cast->setRowCount(0);
    if (board) {
        m_cast->setRowCount(int(board->cast.size()));
        for (int row = 0; row < board->cast.size(); ++row) {
            const story::CastMember& member = board->cast.at(row);
            m_cast->setItem(row, 0, new QTableWidgetItem(member.name));
            auto* combo = new QComboBox(m_cast);
            combo->setObjectName(QStringLiteral("CastFor_%1").arg(member.name));
            combo->addItem(loadIcon(QStringLiteral("plus")), tr("New character"), QString());
            for (const character::Character& c : m_project->characters().characters())
                combo->addItem(c.name, c.id);
            if (!member.characterId.isEmpty() && !selectData(combo, member.characterId))
                combo->setCurrentIndex(0); // chosen character was deleted: a new one will be made
            const QString name = member.name;
            connect(combo, &QComboBox::currentIndexChanged, this, [this, combo, name] {
                if (!m_updating) {
                    const QString id = combo->currentData().toString();
                    // Applied after this signal: the table is rebuilt.
                    QMetaObject::invokeMethod(this, [this, name, id] { setCastCharacter(name, id); },
                                              Qt::QueuedConnection);
                }
            });
            m_cast->setCellWidget(row, 1, combo);
            if (voices.isEmpty())
                continue;
            auto* voice = new QComboBox(m_cast);
            voice->setObjectName(QStringLiteral("VoiceFor_%1").arg(member.name));
            fillVoiceCombo(voice, voices, member.voiceId,
                           tr("Automatic (%1)").arg(voiceName(automatic.value(member.name))));
            connect(voice, &QComboBox::currentIndexChanged, this, [this, voice, name] {
                if (!m_updating) {
                    const QString id = voice->currentData().toString();
                    QMetaObject::invokeMethod(this, [this, name, id] { setCastVoice(name, id); },
                                              Qt::QueuedConnection);
                }
            });
            m_cast->setCellWidget(row, 2, voice);
        }
    }
    m_cast->setColumnHidden(2, voices.isEmpty());
    if (!voices.isEmpty())
        fillVoiceCombo(m_narratorVoice, voices, m_project ? m_project->story().narratorVoice : QString(),
                       tr("Automatic (%1)").arg(voiceName(automatic.value(QString()))));
    m_narratorVoice->setVisible(!voices.isEmpty());
    if (auto* label = findChild<QLabel*>(QStringLiteral("NarratorVoiceLabel")))
        label->setVisible(!voices.isEmpty());
    m_makeVoices->setVisible(m_voices != nullptr);
    m_makeVoices->setEnabled(!voices.isEmpty() && !sceneIdForOpening().isEmpty());
    m_updating = wasUpdating;
}

void StoryStudioWorkspace::refreshWarnings()
{
    m_warnings->clear();
    const story::Storyboard* board = storyboard();
    if (!board)
        return;
    QStringList all = m_parseWarnings;
    if (!board->isEmpty() || !m_project->story().text.isEmpty()) {
        const character::CharacterLibrary* lib = &m_project->characters();
        all << story::storyWarnings(*board, [lib](const QString& id) { return lib->find(id); });
    }
    all << m_buildWarnings;
    for (const QString& w : all)
        new QListWidgetItem(loadIcon(QStringLiteral("warning")), w, m_warnings);
    m_warnings->setVisible(!all.isEmpty());
}

// --------------------------------------------------------------------------
// Build
// --------------------------------------------------------------------------

QString StoryStudioWorkspace::sceneIdForOpening() const
{
    const story::Storyboard* board = storyboard();
    if (!board)
        return {};
    const auto [s, b] = selection();
    if (s >= 0 && s < board->scenes.size()) {
        const QString id = board->scenes.at(s).sceneId;
        if (!id.isEmpty() && m_project->scenes().contains(id))
            return id;
    }
    for (const StoryScene& sc : board->scenes) {
        if (!sc.sceneId.isEmpty() && m_project->scenes().contains(sc.sceneId))
            return sc.sceneId;
    }
    return {};
}

bool StoryStudioWorkspace::showBuildTour() const { return m_showBuild->isChecked(); }

void StoryStudioWorkspace::setShowBuildTour(bool show)
{
    const QSignalBlocker block(m_showBuild);
    m_showBuild->setChecked(show);
}

QStringList StoryStudioWorkspace::builtSceneIds() const
{
    QStringList ids;
    if (!m_project)
        return ids;
    for (const story::StoryScene& sc : m_project->story().board.scenes) {
        if (!sc.sceneId.isEmpty() && m_project->scenes().contains(sc.sceneId) && !ids.contains(sc.sceneId))
            ids << sc.sceneId;
    }
    return ids;
}

bool StoryStudioWorkspace::buildScenes(bool confirm)
{
    if (!m_project)
        return false;
    commitText();
    m_newCharacterIds.clear();
    auto plan = story::planBuild(m_project->story().board, story::buildContext(*m_project));
    if (!plan.ok()) {
        QMessageBox::warning(this, tr("Build Scenes"), plan.error());
        return false;
    }
    const story::BuildPlan& p = plan.value();
    if (confirm && !p.replacedScenes.isEmpty()) {
        QStringList names;
        for (const scene::Scene& s : p.replacedScenes)
            names << QStringLiteral("• %1").arg(m_project->scenes().find(s.id)->name);
        if (QMessageBox::question(this, tr("Build Scenes"),
                                  tr("These scenes were built from the story before and will be made again, so "
                                     "changes made to them in other studios are replaced:\n\n%1\n\nYou can undo "
                                     "this with Ctrl+Z. Build them again?")
                                      .arg(names.join(QLatin1Char('\n')))) != QMessageBox::Yes)
            return false;
    }
    if (auto st = story::applyBuild(*m_project, p); !st.ok()) {
        QMessageBox::warning(this, tr("Build Scenes"), st.error());
        return false;
    }
    m_buildWarnings = p.warnings;
    for (const character::Character& c : p.newCharacters)
        m_newCharacterIds << c.id;
    refreshWarnings();
    QStringList parts;
    if (!p.newScenes.isEmpty())
        parts << tr("made %n scene(s)", nullptr, int(p.newScenes.size()));
    if (!p.replacedScenes.isEmpty())
        parts << tr("updated %n scene(s)", nullptr, int(p.replacedScenes.size()));
    if (!p.newCharacters.isEmpty())
        parts << tr("added %n new character(s)", nullptr, int(p.newCharacters.size()));
    QString text = tr("Done: %1.").arg(parts.join(QStringLiteral(", ")));
    if (!p.warnings.isEmpty())
        text += QLatin1Char(' ') + tr("%n warning(s) are listed above.", nullptr, int(p.warnings.size()));
    text += QLatin1Char(' ') + (m_voices && !m_voices->voices().isEmpty()
                                    ? tr("Dialogue lines are placeholders on the sound tracks: click Make Voices, "
                                         "or record them in the Audio Studio.")
                                    : tr("Dialogue lines are placeholders on the sound tracks: record them in the "
                                         "Audio Studio."));
    m_result->setText(text);
    m_open->setVisible(!sceneIdForOpening().isEmpty());
    refreshCast(); // Make Voices can be used now
    emit statusMessage(tr("Scenes built from the story."));
    return true;
}

} // namespace cf::ui
