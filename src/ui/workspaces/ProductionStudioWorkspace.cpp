#include "ui/workspaces/ProductionStudioWorkspace.h"

#include "core/project/Project.h"
#include "core/render/Ffmpeg.h"
#include "core/render/ProjectExport.h"
#include "core/scene/SceneLibrary.h"
#include "core/settings/AppSettings.h"
#include "ui/Icons.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardItemModel>
#include <QStyle>
#include <QStackedWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <cmath>

namespace cf::ui {

using render::ExportFormat;

namespace {

constexpr int kSceneIdRole = Qt::UserRole + 1;
constexpr int kOutputRole = Qt::UserRole + 2;
constexpr int kLogRole = Qt::UserRole + 3;
constexpr int kEpisodeRole = Qt::UserRole + 4;

QString duration(double seconds)
{
    const int total = int(std::ceil(seconds - 1e-9));
    return QStringLiteral("%1:%2").arg(total / 60).arg(total % 60, 2, 10, QLatin1Char('0'));
}

QString shortTime(qint64 ms)
{
    if (ms < 0)
        return {};
    const qint64 s = (ms + 999) / 1000;
    if (s < 60)
        return QObject::tr("%n s", nullptr, int(s));
    return QObject::tr("%1 min %2 s").arg(s / 60).arg(s % 60);
}

} // namespace

ProductionStudioWorkspace::ProductionStudioWorkspace(AppSettings& settings, QWidget* parent)
    : Workspace(QStringLiteral("production"), tr("Production Studio"), loadIcon(QStringLiteral("production")), parent)
    , m_settings(settings)
{
    m_queue = std::make_unique<render::RenderQueue>(
        [this](const render::RenderTask& task, QStringList* warnings) {
            return m_project ? render::makeExportInput(*m_project, task.sceneIds, ffmpegPath(), warnings)
                             : render::ExportInput{};
        },
        [this](const render::RenderTask& task) {
            return m_project
                       ? render::logPathFor(*m_project, QFileInfo(task.settings.outputPath).completeBaseName())
                       : QString();
        });
    connect(m_queue.get(), &render::RenderQueue::changed, this, [this] { refreshQueue(); });
    connect(m_queue.get(), &render::RenderQueue::taskStarted, this, [this](int index) {
        const render::RenderTask& t = m_queue->tasks().at(index);
        m_progressBox->show();
        m_stage->setText(tr("Starting…"));
        m_stage->setToolTip(t.warnings.join(QLatin1Char('\n')));
        m_progress->setRange(0, 1);
        m_progress->setValue(0);
        m_eta->clear();
        m_cancel->setEnabled(true);
        m_result->hide();
        emit statusMessage(tr("Queue: making \"%1\"…").arg(t.title));
    });
    connect(m_queue.get(), &render::RenderQueue::progress, this,
            [this](int, const render::ExportProgress& p) { onProgress(p); });
    connect(m_queue.get(), &render::RenderQueue::taskFinished, this, [this](int, const render::ExportResult& r) {
        m_lastResult = r;
        addHistory(r);
        emit exportFinished(r);
    });
    connect(m_queue.get(), &render::RenderQueue::finished, this, [this](int done, int failed, bool stopped) {
        m_progressBox->hide();
        refreshFfmpeg(); // Export is free again
        const QString text = stopped ? tr("The queue was stopped: %n made, the rest still waits.", nullptr, done)
                             : failed > 0 ? tr("The queue is finished: %1 made, %2 failed (see their logs).")
                                                .arg(done)
                                                .arg(failed)
                                          : tr("The queue is finished: %n made.", nullptr, done);
        m_queueStatus->setText(text);
        emit statusMessage(text);
        m_outputEdited = false;
        suggestOutputPath(true);
    });

    m_stack = new QStackedWidget(this);
    auto* emptyPage = new QWidget(m_stack);
    {
        auto* l = new QVBoxLayout(emptyPage);
        l->setContentsMargins(40, 32, 40, 32);
        auto* title = new QLabel(tr("Production Studio"), emptyPage);
        title->setObjectName(QStringLiteral("Heading"));
        l->addWidget(title);
        auto* text = new QLabel(tr("Open or create a project to put its scenes in order and export the finished "
                                   "cartoon as a video, GIF, images or sound."),
                                emptyPage);
        text->setObjectName(QStringLiteral("Muted"));
        text->setWordWrap(true);
        l->addWidget(text);
        l->addStretch();
    }
    m_stack->addWidget(emptyPage);

    auto* studio = new QSplitter(Qt::Horizontal, m_stack);
    studio->setObjectName(QStringLiteral("ProductionSplitter"));
    studio->addWidget(buildFilmPanel(studio));
    studio->addWidget(buildExportPanel(studio));
    studio->setStretchFactor(0, 2);
    studio->setStretchFactor(1, 3);
    m_stack->addWidget(studio);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(m_stack);

    connect(&m_settings, &AppSettings::ffmpegPathChanged, this, [this] { refreshFfmpeg(); });
    loadPreferences();
    refreshFormatControls();
    refreshFfmpeg();
}

ProductionStudioWorkspace::~ProductionStudioWorkspace() = default;

// --------------------------------------------------------------------------
// Layout
// --------------------------------------------------------------------------

QWidget* ProductionStudioWorkspace::buildFilmPanel(QWidget* parent)
{
    auto* panel = new QWidget(parent);
    auto* l = new QVBoxLayout(panel);
    l->setContentsMargins(12, 12, 6, 12);
    auto* title = new QLabel(tr("Film"), panel);
    title->setObjectName(QStringLiteral("SectionTitle"));
    l->addWidget(title);
    // Episodes (TD-050): the main film or one of the episodes.
    auto* episodeRow = new QHBoxLayout;
    m_episode = new QComboBox(panel);
    m_episode->setObjectName(QStringLiteral("EpisodeCombo"));
    m_episode->setToolTip(tr("The whole film, or an episode: a film of its own made of chosen scenes"));
    connect(m_episode, &QComboBox::currentIndexChanged, this, [this] {
        if (m_updating)
            return;
        reloadFilm();
        m_outputEdited = false;
        suggestOutputPath(true);
    });
    episodeRow->addWidget(m_episode, 1);
    m_newEpisode = new QPushButton(tr("New Episode…"), panel);
    m_newEpisode->setObjectName(QStringLiteral("NewEpisode"));
    m_newEpisode->setToolTip(tr("Make an episode: tick the scenes it has and put them in order"));
    connect(m_newEpisode, &QPushButton::clicked, this, [this] {
        if (!m_project)
            return;
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("New Episode"), tr("Name of the episode:"),
                                                   QLineEdit::Normal,
                                                   tr("Episode %1").arg(m_project->episodes().size() + 1), &ok);
        if (ok && !name.trimmed().isEmpty())
            addEpisode(name);
    });
    episodeRow->addWidget(m_newEpisode);
    m_renameEpisode = new QPushButton(tr("Rename…"), panel);
    m_renameEpisode->setObjectName(QStringLiteral("RenameEpisode"));
    connect(m_renameEpisode, &QPushButton::clicked, this, [this] {
        const Episode* e = m_project ? m_project->episode(currentEpisode()) : nullptr;
        if (!e)
            return;
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("Rename Episode"), tr("Name of the episode:"),
                                                   QLineEdit::Normal, e->name, &ok);
        if (ok)
            renameEpisode(e->id, name);
    });
    episodeRow->addWidget(m_renameEpisode);
    m_removeEpisode = new QPushButton(tr("Delete"), panel);
    m_removeEpisode->setObjectName(QStringLiteral("RemoveEpisode"));
    m_removeEpisode->setToolTip(tr("Delete the episode (its scenes stay in the project)"));
    connect(m_removeEpisode, &QPushButton::clicked, this, [this] { removeEpisode(currentEpisode()); });
    episodeRow->addWidget(m_removeEpisode);
    l->addLayout(episodeRow);

    m_filmHint = new QLabel(panel);
    m_filmHint->setObjectName(QStringLiteral("Muted"));
    m_filmHint->setWordWrap(true);
    l->addWidget(m_filmHint);

    m_film = new QListWidget(panel);
    m_film->setObjectName(QStringLiteral("FilmList"));
    m_film->setIconSize(QSize(16, 16));
    l->addWidget(m_film, 1);
    connect(m_film, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
        if (m_updating)
            return;
        const QString id = item->data(kSceneIdRole).toString();
        const bool included = item->checkState() == Qt::Checked;
        // Applied after this signal: setFilm() rebuilds the list.
        QMetaObject::invokeMethod(this, [this, id, included] { setSceneIncluded(id, included); },
                                  Qt::QueuedConnection);
    });
    connect(m_film, &QListWidget::currentRowChanged, this, [this](int row) {
        m_up->setEnabled(row > 0);
        m_down->setEnabled(row >= 0 && row < m_film->count() - 1);
    });

    auto* buttons = new QHBoxLayout;
    m_up = new QPushButton(loadIcon(QStringLiteral("chevron-up")), tr("Earlier"), panel);
    m_up->setObjectName(QStringLiteral("FilmUp"));
    m_down = new QPushButton(loadIcon(QStringLiteral("chevron-down")), tr("Later"), panel);
    m_down->setObjectName(QStringLiteral("FilmDown"));
    for (auto [button, delta] : {std::pair{m_up, -1}, std::pair{m_down, 1}}) {
        const int d = delta;
        connect(button, &QPushButton::clicked, this, [this, d] {
            if (QListWidgetItem* item = m_film->currentItem())
                moveScene(item->data(kSceneIdRole).toString(), d);
        });
        button->setEnabled(false);
        buttons->addWidget(button);
    }
    buttons->addStretch();
    l->addLayout(buttons);
    m_filmLength = new QLabel(panel);
    m_filmLength->setObjectName(QStringLiteral("FilmLength"));
    l->addWidget(m_filmLength);
    return panel;
}

QWidget* ProductionStudioWorkspace::buildExportPanel(QWidget* parent)
{
    auto* scroll = new QScrollArea(parent);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* page = new QWidget(scroll);
    auto* l = new QVBoxLayout(page);
    l->setContentsMargins(6, 12, 12, 12);
    l->setSpacing(10);

    auto* what = new QGroupBox(tr("Export"), page);
    auto* wf = new QFormLayout(what);
    auto* whatRow = new QHBoxLayout;
    m_wholeFilm = new QRadioButton(tr("Whole film"), what);
    m_wholeFilm->setObjectName(QStringLiteral("WholeFilm"));
    m_wholeFilm->setChecked(true);
    m_oneScene = new QRadioButton(tr("One scene:"), what);
    m_oneScene->setObjectName(QStringLiteral("OneScene"));
    auto* group = new QButtonGroup(what);
    group->addButton(m_wholeFilm);
    group->addButton(m_oneScene);
    m_scene = new QComboBox(what);
    m_scene->setObjectName(QStringLiteral("ExportScene"));
    m_scene->setMinimumWidth(160);
    whatRow->addWidget(m_wholeFilm);
    whatRow->addWidget(m_oneScene);
    whatRow->addWidget(m_scene, 1);
    wf->addRow(tr("What"), whatRow);
    auto onWhat = [this] {
        m_scene->setEnabled(m_oneScene->isChecked());
        suggestOutputPath(false);
        refreshSummary();
    };
    connect(m_wholeFilm, &QRadioButton::toggled, this, onWhat);
    connect(m_scene, &QComboBox::currentIndexChanged, this, onWhat);

    m_format = new QComboBox(what);
    m_format->setObjectName(QStringLiteral("FormatCombo"));
    for (ExportFormat f : render::exportFormats())
        m_format->addItem(render::displayName(f), render::toString(f));
    connect(m_format, &QComboBox::currentIndexChanged, this, [this] {
        if (m_updating)
            return;
        if (exportSettings().format == ExportFormat::Gif && m_preset->currentData().toString() != QLatin1String("gif"))
            setPreset(QStringLiteral("gif"));
        refreshFormatControls();
        suggestOutputPath(false);
        refreshFfmpeg();
    });
    wf->addRow(tr("Format"), m_format);

    m_preset = new QComboBox(what);
    m_preset->setObjectName(QStringLiteral("PresetCombo"));
    m_preset->addItem(tr("Project size"), QStringLiteral("project"));
    for (const render::ExportPreset& p : render::exportPresets())
        m_preset->addItem(p.name, p.id);
    m_preset->addItem(tr("Custom"), QStringLiteral("custom"));
    connect(m_preset, &QComboBox::currentIndexChanged, this, [this] {
        if (!m_updating)
            setPreset(m_preset->currentData().toString());
    });
    wf->addRow(tr("Size"), m_preset);

    auto* sizeRow = new QHBoxLayout;
    m_width = new QSpinBox(what);
    m_width->setObjectName(QStringLiteral("ExportWidth"));
    m_width->setRange(16, 8192);
    m_width->setSingleStep(2);
    m_height = new QSpinBox(what);
    m_height->setObjectName(QStringLiteral("ExportHeight"));
    m_height->setRange(16, 8192);
    m_height->setSingleStep(2);
    m_fps = new QSpinBox(what);
    m_fps->setObjectName(QStringLiteral("ExportFps"));
    m_fps->setRange(1, 120);
    m_fps->setSuffix(tr(" fps"));
    for (QSpinBox* box : {m_width, m_height, m_fps})
        connect(box, &QSpinBox::valueChanged, this, [this] { refreshSummary(); });
    sizeRow->addWidget(m_width);
    sizeRow->addWidget(new QLabel(QStringLiteral("×"), what));
    sizeRow->addWidget(m_height);
    sizeRow->addSpacing(8);
    sizeRow->addWidget(m_fps);
    sizeRow->addStretch();
    wf->addRow(QString(), sizeRow);

    m_quality = new QComboBox(what);
    m_quality->setObjectName(QStringLiteral("QualityCombo"));
    m_quality->addItem(tr("Smaller file"), 0);
    m_quality->addItem(tr("Normal"), 1);
    m_quality->addItem(tr("High quality"), 2);
    m_quality->setCurrentIndex(1);
    connect(m_quality, &QComboBox::currentIndexChanged, this, [this] { refreshSummary(); });
    wf->addRow(tr("Quality"), m_quality);

    m_encoder = new QComboBox(what);
    m_encoder->setObjectName(QStringLiteral("EncoderCombo"));
    m_encoder->addItem(tr("Windows video encoder (recommended)"), QStringLiteral("h264_mf"));
    m_encoder->addItem(tr("Intel Quick Sync"), QStringLiteral("h264_qsv"));
    m_encoder->setToolTip(tr("Both use encoders built into Windows or the graphics chip; nothing extra is "
                             "installed. Quick Sync needs an Intel graphics chip."));
    wf->addRow(tr("Encoder"), m_encoder);

    m_sound = new QCheckBox(tr("Include sound"), what);
    m_sound->setObjectName(QStringLiteral("IncludeSound"));
    m_sound->setChecked(true);
    wf->addRow(QString(), m_sound);
    auto* subtitleRow = new QHBoxLayout;
    m_subtitleFile = new QCheckBox(tr("Subtitle file (.srt)"), what);
    m_subtitleFile->setObjectName(QStringLiteral("SubtitleFile"));
    m_subtitleFile->setToolTip(tr("Save the spoken lines as subtitles next to the video, for video players and "
                                  "video sites."));
    m_burnSubtitles = new QCheckBox(tr("Subtitles in the picture"), what);
    m_burnSubtitles->setObjectName(QStringLiteral("BurnSubtitles"));
    m_burnSubtitles->setToolTip(tr("Draw the spoken lines at the bottom of every frame. Lines without text can "
                                   "be transcribed in the Audio Studio."));
    subtitleRow->addWidget(m_subtitleFile);
    subtitleRow->addWidget(m_burnSubtitles);
    subtitleRow->addStretch();
    wf->addRow(tr("Subtitles"), subtitleRow);
    m_transparent = new QCheckBox(tr("See-through background (characters only)"), what);
    m_transparent->setObjectName(QStringLiteral("TransparentBackground"));
    m_transparent->setToolTip(tr("Leave out the background: only the characters and what they hold, to lay over "
                                 "other video in a video editor. For WebM, ProRes and PNG images."));
    connect(m_transparent, &QCheckBox::toggled, this, [this] { refreshSummary(); });
    wf->addRow(QString(), m_transparent);

    auto* outRow = new QHBoxLayout;
    m_output = new QLineEdit(what);
    m_output->setObjectName(QStringLiteral("OutputPath"));
    connect(m_output, &QLineEdit::textEdited, this, [this] { m_outputEdited = true; });
    m_browse = new QPushButton(tr("Browse…"), what);
    connect(m_browse, &QPushButton::clicked, this, [this] {
        const ExportFormat f = exportSettings().format;
        QString path;
        if (f == ExportFormat::PngSequence) {
            path = QFileDialog::getExistingDirectory(this, tr("Folder for the PNG images"),
                                                     QFileInfo(m_output->text()).absolutePath());
        } else {
            const QString ext = render::fileExtension(f);
            path = QFileDialog::getSaveFileName(this, tr("Export As"), m_output->text(),
                                                tr("%1 (*.%2)").arg(render::displayName(f), ext));
        }
        if (!path.isEmpty())
            setOutputPath(path);
    });
    outRow->addWidget(m_output, 1);
    outRow->addWidget(m_browse);
    wf->addRow(tr("Save to"), outRow);
    l->addWidget(what);

    m_summary = new QLabel(page);
    m_summary->setObjectName(QStringLiteral("ExportSummary"));
    m_summary->setWordWrap(true);
    l->addWidget(m_summary);
    m_ffmpegNote = new QLabel(page);
    m_ffmpegNote->setObjectName(QStringLiteral("ErrorText"));
    m_ffmpegNote->setWordWrap(true);
    l->addWidget(m_ffmpegNote);

    m_export = new QPushButton(tr("Export"), page);
    m_export->setObjectName(QStringLiteral("ExportButton"));
    m_export->setDefault(true);
    m_export->setMinimumHeight(34);
    connect(m_export, &QPushButton::clicked, this, [this] { startExport(); });
    m_addQueue = new QPushButton(tr("Add to Queue"), page);
    m_addQueue->setObjectName(QStringLiteral("AddToQueue"));
    m_addQueue->setMinimumHeight(34);
    m_addQueue->setToolTip(tr("Make it later, one after another with other exports"));
    connect(m_addQueue, &QPushButton::clicked, this, [this] { addToQueue(); });
    auto* exportRow = new QHBoxLayout;
    exportRow->addWidget(m_export, 2);
    exportRow->addWidget(m_addQueue, 1);
    l->addLayout(exportRow);
    m_result = new QLabel(page);
    m_result->setObjectName(QStringLiteral("ExportResult"));
    m_result->setWordWrap(true);
    m_result->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_result->hide();
    l->addWidget(m_result);

    m_progressBox = new QGroupBox(tr("Progress"), page);
    auto* pl = new QVBoxLayout(m_progressBox);
    m_stage = new QLabel(m_progressBox);
    m_stage->setObjectName(QStringLiteral("ExportStage"));
    pl->addWidget(m_stage);
    m_progress = new QProgressBar(m_progressBox);
    m_progress->setObjectName(QStringLiteral("ExportProgress"));
    pl->addWidget(m_progress);
    auto* etaRow = new QHBoxLayout;
    m_eta = new QLabel(m_progressBox);
    m_eta->setObjectName(QStringLiteral("Muted"));
    etaRow->addWidget(m_eta, 1);
    m_cancel = new QPushButton(tr("Cancel"), m_progressBox);
    m_cancel->setObjectName(QStringLiteral("CancelExport"));
    connect(m_cancel, &QPushButton::clicked, this, [this] {
        if (m_queue->isRunning())
            stopQueue();
        else
            cancelExport();
    });
    etaRow->addWidget(m_cancel);
    pl->addLayout(etaRow);
    m_progressBox->hide();
    l->addWidget(m_progressBox);

    // The render queue (TD-050).
    auto* queueBox = new QGroupBox(tr("Render queue"), page);
    auto* ql = new QVBoxLayout(queueBox);
    m_queueList = new QListWidget(queueBox);
    m_queueList->setObjectName(QStringLiteral("QueueList"));
    m_queueList->setMinimumHeight(80);
    connect(m_queueList, &QListWidget::currentRowChanged, this, [this] { refreshButtons(); });
    ql->addWidget(m_queueList);
    auto* qButtons = new QHBoxLayout;
    m_startQueue = new QPushButton(tr("Start Queue"), queueBox);
    m_startQueue->setObjectName(QStringLiteral("StartQueue"));
    connect(m_startQueue, &QPushButton::clicked, this, [this] { startQueue(); });
    m_stopQueue = new QPushButton(tr("Stop"), queueBox);
    m_stopQueue->setObjectName(QStringLiteral("StopQueue"));
    m_stopQueue->setToolTip(tr("Stop the export being made; the others keep waiting"));
    connect(m_stopQueue, &QPushButton::clicked, this, [this] { stopQueue(); });
    m_addAll = new QPushButton(tr("Add All Episodes"), queueBox);
    m_addAll->setObjectName(QStringLiteral("AddAllEpisodes"));
    m_addAll->setToolTip(tr("Queue every episode with the settings above"));
    connect(m_addAll, &QPushButton::clicked, this, [this] { addAllEpisodesToQueue(); });
    m_removeTask = new QPushButton(tr("Remove"), queueBox);
    m_removeTask->setObjectName(QStringLiteral("RemoveTask"));
    connect(m_removeTask, &QPushButton::clicked, this, [this] { m_queue->remove(m_queueList->currentRow()); });
    m_clearTasks = new QPushButton(tr("Clear Finished"), queueBox);
    m_clearTasks->setObjectName(QStringLiteral("ClearFinishedTasks"));
    connect(m_clearTasks, &QPushButton::clicked, this, [this] { m_queue->clearFinished(); });
    // Two rows, so the panel stays narrow.
    for (QPushButton* b : {m_startQueue, m_stopQueue, m_addAll})
        qButtons->addWidget(b);
    qButtons->addStretch();
    ql->addLayout(qButtons);
    auto* qButtons2 = new QHBoxLayout;
    for (QPushButton* b : {m_removeTask, m_clearTasks})
        qButtons2->addWidget(b);
    qButtons2->addStretch();
    ql->addLayout(qButtons2);
    m_queueStatus = new QLabel(queueBox);
    m_queueStatus->setObjectName(QStringLiteral("Muted"));
    m_queueStatus->setWordWrap(true);
    ql->addWidget(m_queueStatus);
    l->addWidget(queueBox);

    auto* historyBox = new QGroupBox(tr("Finished exports"), page);
    auto* hl = new QVBoxLayout(historyBox);
    m_history = new QListWidget(historyBox);
    m_history->setObjectName(QStringLiteral("ExportHistory"));
    m_history->setMinimumHeight(90);
    hl->addWidget(m_history);
    auto* hButtons = new QHBoxLayout;
    auto* showFile = new QPushButton(loadIcon(QStringLiteral("folder")), tr("Show in Folder"), historyBox);
    auto* openLog = new QPushButton(tr("Open Log"), historyBox);
    connect(showFile, &QPushButton::clicked, this, [this] {
        if (QListWidgetItem* item = m_history->currentItem())
            QDesktopServices::openUrl(
                QUrl::fromLocalFile(QFileInfo(item->data(kOutputRole).toString()).absolutePath()));
    });
    connect(openLog, &QPushButton::clicked, this, [this] {
        if (QListWidgetItem* item = m_history->currentItem())
            QDesktopServices::openUrl(QUrl::fromLocalFile(item->data(kLogRole).toString()));
    });
    connect(m_history, &QListWidget::itemDoubleClicked, showFile, &QPushButton::click);
    hButtons->addWidget(showFile);
    hButtons->addWidget(openLog);
    hButtons->addStretch();
    hl->addLayout(hButtons);
    l->addWidget(historyBox);
    l->addStretch();
    scroll->setWidget(page);
    return scroll;
}

// --------------------------------------------------------------------------
// Project
// --------------------------------------------------------------------------

void ProductionStudioWorkspace::setProject(Project* project)
{
    if (m_job) {
        m_job->cancel();
        m_job.reset(); // waits for the worker
        m_progressBox->hide();
    }
    m_queue->clear();
    m_progressBox->hide();
    m_queueStatus->clear();
    if (m_project) {
        disconnect(&m_project->scenes(), nullptr, this, nullptr);
        disconnect(m_project, nullptr, this, nullptr);
    }
    m_project = project;
    m_history->clear();
    m_outputEdited = false;
    m_stack->setCurrentIndex(project ? 1 : 0);
    if (project) {
        scene::SceneLibrary& lib = project->scenes();
        auto reload = [this] { reloadFilm(); };
        connect(&lib, &scene::SceneLibrary::sceneAdded, this, reload);
        connect(&lib, &scene::SceneLibrary::sceneRemoved, this, reload);
        connect(&lib, &scene::SceneLibrary::sceneChanged, this, reload);
        connect(&lib, &scene::SceneLibrary::libraryReset, this, reload);
        connect(project, &Project::metadataChanged, this, reload);
    }
    reloadFilm();
    suggestOutputPath(true);
}

void ProductionStudioWorkspace::activated()
{
    refreshFfmpeg();
    reloadFilm();
}

void ProductionStudioWorkspace::reloadFilm()
{
    m_updating = true;
    const QString currentId = m_film->currentItem() ? m_film->currentItem()->data(kSceneIdRole).toString() : QString();
    const QString exportScene = m_scene->currentData().toString();
    // The episode list (TD-050).
    QString episodeId = m_episode->currentData().toString();
    m_episode->clear();
    m_episode->addItem(tr("Whole film"), QString());
    if (m_project) {
        for (const Episode& e : m_project->episodes())
            m_episode->addItem(e.name, e.id);
    }
    const int ei = m_episode->findData(episodeId);
    m_episode->setCurrentIndex(ei >= 0 ? ei : 0);
    episodeId = m_episode->currentData().toString();
    const Episode* episode = m_project ? m_project->episode(episodeId) : nullptr;
    m_renameEpisode->setEnabled(episode != nullptr);
    m_removeEpisode->setEnabled(episode != nullptr);
    m_newEpisode->setEnabled(m_project != nullptr);
    m_filmHint->setText(episode ? tr("Tick the scenes this episode has; they play in this order.")
                                : tr("The scenes play in this order. Untick a scene to leave it out."));
    m_wholeFilm->setText(episode ? tr("Whole episode") : tr("Whole film"));
    const QString outText = episode ? tr("not in the episode") : tr("not in the film");

    m_film->clear();
    m_scene->clear();
    double seconds = 0;
    int included = 0;
    if (m_project) {
        QStringList all;
        for (const scene::Scene& s : m_project->scenes().scenes())
            all << s.id;
        const FilmOrder& film = m_project->manifest().film;
        const QStringList inEpisode = episode ? episode->resolve(all) : QStringList();
        const double fps = std::max(1, m_project->manifest().video.fps);
        int number = 0;
        for (const QString& id : episode ? episode->arrange(all) : film.arrange(all)) {
            const scene::Scene* s = m_project->scenes().find(id);
            const bool in = episode ? inEpisode.contains(id) : !film.excluded.contains(id);
            const double length = s->animation.durationFrames / fps;
            auto* item = new QListWidgetItem(
                in ? tr("%1.  %2   (%3)").arg(++number).arg(s->name, duration(length))
                   : tr("–   %1   (%2, %3)").arg(s->name, duration(length), outText),
                m_film);
            item->setData(kSceneIdRole, id);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(in ? Qt::Checked : Qt::Unchecked);
            if (!s->audio.isEmpty())
                item->setToolTip(tr("Has sound"));
            if (id == currentId)
                m_film->setCurrentItem(item);
            m_scene->addItem(s->name, id);
            if (in) {
                seconds += length;
                ++included;
            }
        }
    }
    const int i = m_scene->findData(exportScene);
    m_scene->setCurrentIndex(i >= 0 ? i : 0);
    m_updating = false;
    m_filmLength->setText(!m_project ? QString()
                          : episode  ? tr("%n scene(s) in the episode, %1 long", nullptr, included).arg(duration(seconds))
                                     : tr("%n scene(s) in the film, %1 long", nullptr, included).arg(duration(seconds)));
    const int row = m_film->currentRow();
    m_up->setEnabled(row > 0);
    m_down->setEnabled(row >= 0 && row < m_film->count() - 1);
    refreshSummary();
}

QStringList ProductionStudioWorkspace::filmSceneIds() const
{
    return m_project ? m_project->filmSceneIds(currentEpisode()) : QStringList();
}

QString ProductionStudioWorkspace::currentEpisode() const
{
    const QString id = m_episode->currentData().toString();
    return (m_project && m_project->episode(id)) ? id : QString();
}

bool ProductionStudioWorkspace::setCurrentEpisode(const QString& episodeId)
{
    const int i = m_episode->findData(episodeId);
    if (i < 0)
        return false;
    m_episode->setCurrentIndex(i);
    return true;
}

QString ProductionStudioWorkspace::addEpisode(const QString& name, const QStringList& sceneIds)
{
    if (!m_project || name.trimmed().isEmpty())
        return {};
    QList<Episode> list = m_project->episodes();
    const Episode e = makeEpisode(name, sceneIds);
    list << e;
    if (auto st = m_project->setEpisodes(list, tr("New episode")); !st.ok()) {
        emit statusMessage(st.error());
        return {};
    }
    reloadFilm();
    setCurrentEpisode(e.id);
    emit statusMessage(sceneIds.isEmpty() ? tr("Episode \"%1\" made: tick the scenes it has.").arg(e.name)
                                          : tr("Episode \"%1\" made.").arg(e.name));
    return e.id;
}

bool ProductionStudioWorkspace::renameEpisode(const QString& episodeId, const QString& name)
{
    if (!m_project || name.trimmed().isEmpty())
        return false;
    QList<Episode> list = m_project->episodes();
    for (Episode& e : list) {
        if (e.id == episodeId) {
            if (e.name == name.simplified())
                return false;
            e.name = name.simplified().left(kMaxEpisodeNameLength);
            return m_project->setEpisodes(list, tr("Rename episode")).ok();
        }
    }
    return false;
}

bool ProductionStudioWorkspace::removeEpisode(const QString& episodeId)
{
    if (!m_project)
        return false;
    QList<Episode> list = m_project->episodes();
    const auto removed = list.removeIf([&](const Episode& e) { return e.id == episodeId; });
    if (removed == 0)
        return false;
    return m_project->setEpisodes(list, tr("Delete episode")).ok();
}

bool ProductionStudioWorkspace::moveScene(const QString& sceneId, int delta)
{
    if (!m_project || isExporting())
        return false;
    QStringList all;
    for (const scene::Scene& s : m_project->scenes().scenes())
        all << s.id;
    if (const Episode* episode = m_project->episode(currentEpisode())) {
        // Only the episode's own scenes have an order.
        Episode e = *episode;
        QStringList order = e.resolve(all);
        const int from = order.indexOf(sceneId);
        const int to = from + delta;
        if (from < 0 || to < 0 || to >= order.size())
            return false;
        order.move(from, to);
        e.scenes = order;
        QList<Episode> list = m_project->episodes();
        for (Episode& x : list) {
            if (x.id == e.id)
                x = e;
        }
        m_project->setEpisodes(list, tr("Move scene in the episode"));
        if (QListWidgetItem* item = m_film->item(to); item && item->data(kSceneIdRole).toString() == sceneId)
            m_film->setCurrentItem(item);
        return true;
    }
    FilmOrder film = m_project->manifest().film;
    QStringList order = film.arrange(all);
    const int from = order.indexOf(sceneId);
    const int to = from + delta;
    if (from < 0 || to < 0 || to >= order.size())
        return false;
    order.move(from, to);
    film.order = order;
    m_project->setFilm(film, tr("Move scene in the film"));
    if (QListWidgetItem* item = m_film->item(to); item && item->data(kSceneIdRole).toString() == sceneId)
        m_film->setCurrentItem(item);
    return true;
}

bool ProductionStudioWorkspace::setSceneIncluded(const QString& sceneId, bool included)
{
    if (!m_project || !m_project->scenes().find(sceneId))
        return false;
    if (const Episode* episode = m_project->episode(currentEpisode())) {
        QList<Episode> list = m_project->episodes();
        for (Episode& e : list) {
            if (e.id != episode->id)
                continue;
            if (included == e.scenes.contains(sceneId))
                return false;
            if (included)
                e.scenes << sceneId; // joins at the end of the episode
            else
                e.scenes.removeAll(sceneId);
        }
        return m_project->setEpisodes(list, included ? tr("Put scene in the episode") : tr("Take scene out of the episode"))
            .ok();
    }
    FilmOrder film = m_project->manifest().film;
    if (included == !film.excluded.contains(sceneId))
        return false;
    if (included)
        film.excluded.removeAll(sceneId);
    else
        film.excluded << sceneId;
    m_project->setFilm(film, included ? tr("Put scene in the film") : tr("Leave scene out of the film"));
    return true;
}

// --------------------------------------------------------------------------
// Settings
// --------------------------------------------------------------------------

render::ExportSettings ProductionStudioWorkspace::exportSettings() const
{
    render::ExportSettings s;
    s.format = render::exportFormatFromString(m_format->currentData().toString()).value_or(ExportFormat::Mp4);
    s.size = QSize(m_width->value(), m_height->value());
    s.fps = m_fps->value();
    s.quality = m_quality->currentData().toInt();
    s.encoder = m_encoder->currentData().toString();
    s.includeAudio = m_sound->isChecked();
    s.transparent = m_transparent->isChecked() && render::supportsTransparency(s.format);
    s.subtitleFile = m_subtitleFile->isChecked();
    s.burnSubtitles = m_burnSubtitles->isChecked() && s.format != ExportFormat::Wav;
    s.outputPath = m_output->text().trimmed();
    return s;
}

void ProductionStudioWorkspace::setFormat(ExportFormat format)
{
    m_format->setCurrentIndex(m_format->findData(render::toString(format)));
}

void ProductionStudioWorkspace::setTransparent(bool transparent) { m_transparent->setChecked(transparent); }

bool ProductionStudioWorkspace::canMake(ExportFormat format) const
{
    if (!render::needsFfmpeg(format))
        return true;
    const QString path = ffmpegPath();
    if (path.isEmpty())
        return false;
    const QString needed = render::requiredEncoder(format);
    if (needed.isEmpty())
        return true;
    const QStringList have = ffmpeg::encoders(path);
    return have.isEmpty() || have.contains(needed); // unknown: let FFmpeg say
}

void ProductionStudioWorkspace::setPreset(const QString& presetId)
{
    m_updating = true;
    const int index = m_preset->findData(presetId);
    m_preset->setCurrentIndex(index >= 0 ? index : 0);
    const QString id = m_preset->currentData().toString();
    if (id == QLatin1String("project")) {
        const VideoSettings v = m_project ? m_project->manifest().video : VideoSettings{};
        m_width->setValue(v.width);
        m_height->setValue(v.height);
        m_fps->setValue(v.fps);
    } else {
        for (const render::ExportPreset& p : render::exportPresets()) {
            if (p.id == id) {
                m_width->setValue(p.size.width());
                m_height->setValue(p.size.height());
                m_fps->setValue(p.fps);
            }
        }
    }
    m_updating = false;
    refreshFormatControls();
}

void ProductionStudioWorkspace::setCustomSize(const QSize& size, int fps)
{
    setPreset(QStringLiteral("custom"));
    m_width->setValue(size.width());
    m_height->setValue(size.height());
    m_fps->setValue(fps);
}

void ProductionStudioWorkspace::setOutputPath(const QString& path)
{
    m_output->setText(QDir::toNativeSeparators(path));
    m_outputEdited = true;
}

void ProductionStudioWorkspace::setExportWholeFilm(bool wholeFilm, const QString& sceneId)
{
    (wholeFilm ? m_wholeFilm : m_oneScene)->setChecked(true);
    if (!sceneId.isEmpty())
        m_scene->setCurrentIndex(m_scene->findData(sceneId));
}

QString ProductionStudioWorkspace::ffmpegPath() const { return ffmpeg::find(m_settings.ffmpegPath()); }

QString ProductionStudioWorkspace::exportBaseName() const
{
    if (m_oneScene->isChecked() && m_scene->currentIndex() >= 0)
        return m_scene->currentText();
    if (const Episode* e = m_project ? m_project->episode(currentEpisode()) : nullptr)
        return e->name;
    return m_project ? m_project->name() : QString();
}

void ProductionStudioWorkspace::refreshFormatControls()
{
    const ExportFormat f = exportSettings().format;
    const bool video = f != ExportFormat::Wav;
    const bool custom = m_preset->currentData().toString() == QLatin1String("custom");
    m_preset->setEnabled(video);
    for (QSpinBox* box : {m_width, m_height, m_fps})
        box->setEnabled(video && custom);
    m_quality->setEnabled(f == ExportFormat::Mp4 || f == ExportFormat::WebM);
    m_transparent->setEnabled(render::supportsTransparency(f));
    m_encoder->setEnabled(f == ExportFormat::Mp4);
    m_sound->setEnabled(render::carriesSound(f));
    m_burnSubtitles->setEnabled(f != ExportFormat::Wav);
    refreshSummary();
}

void ProductionStudioWorkspace::refreshFfmpeg()
{
    const bool needs = render::needsFfmpeg(exportSettings().format);
    const bool found = !ffmpegPath().isEmpty();
    const ExportFormat format = exportSettings().format;
    const bool encoder = canMake(format);
    m_ffmpegNote->setVisible(needs && (!found || !encoder));
    m_ffmpegNote->setText(!found ? tr("FFmpeg was not found, so videos and GIFs cannot be made. Set the location of "
                                      "ffmpeg.exe in Settings, or export a PNG sequence or WAV.")
                                 : tr("This FFmpeg cannot make %1 (it has no %2 encoder). Choose another format, "
                                      "or set a fuller FFmpeg in Settings.")
                                       .arg(render::displayName(format), render::requiredEncoder(format)));
    m_export->setEnabled(!isExporting() && (!needs || (found && encoder)));
    // Formats this FFmpeg cannot make are greyed out (TD-051).
    if (auto* model = qobject_cast<QStandardItemModel*>(m_format->model()); model && found) {
        for (int i = 0; i < m_format->count(); ++i) {
            const auto f = render::exportFormatFromString(m_format->itemData(i).toString());
            if (QStandardItem* item = model->item(i); item && f)
                item->setEnabled(canMake(*f));
        }
    }
    // An encoder this FFmpeg does not have cannot be chosen (the FFmpeg that
    // comes with the app has only the Windows encoder, TD-042).
    if (auto* model = qobject_cast<QStandardItemModel*>(m_encoder->model()); model && found) {
        const QStringList have = ffmpeg::encoders(ffmpegPath());
        for (int i = 0; i < m_encoder->count(); ++i) {
            const bool ok = have.isEmpty() || have.contains(m_encoder->itemData(i).toString());
            if (QStandardItem* item = model->item(i))
                item->setEnabled(ok);
            if (!ok && m_encoder->currentIndex() == i)
                m_encoder->setCurrentIndex(0);
        }
    }
    refreshButtons();
}

void ProductionStudioWorkspace::refreshSummary()
{
    if (!m_project) {
        m_summary->clear();
        return;
    }
    const render::ExportSettings s = exportSettings();
    QStringList ids = m_oneScene->isChecked() ? QStringList{m_scene->currentData().toString()} : filmSceneIds();
    QList<scene::Scene> scenes;
    for (const QString& id : ids) {
        if (const scene::Scene* sc = m_project->scenes().find(id))
            scenes << *sc;
    }
    const render::FilmTiming t = render::filmTiming(scenes, m_project->manifest().video.fps);
    if (scenes.isEmpty()) {
        m_summary->setText(tr("Nothing to export: tick at least one scene in the film."));
        return;
    }
    QString text = tr("%n scene(s), %1", nullptr, int(scenes.size())).arg(duration(t.totalSeconds));
    if (s.format != ExportFormat::Wav)
        text += tr(" · %1 frames at %2×%3").arg(t.frameCount(s.fps)).arg(s.size.width()).arg(s.size.height());
    if (s.format == ExportFormat::Mp4) {
        const double mb = render::videoBitrate(s.size, s.fps, s.quality) * t.totalSeconds / 8.0 / 1e6;
        text += tr(" · about %1 MB").arg(std::max(0.1, mb), 0, 'f', mb < 10 ? 1 : 0);
    }
    m_summary->setText(text);
}

void ProductionStudioWorkspace::suggestOutputPath(bool force)
{
    if (!m_project) {
        m_output->clear();
        return;
    }
    if (m_outputEdited && !force) {
        // Keep the user's folder and name; only fix the extension.
        const ExportFormat f = exportSettings().format;
        const QFileInfo info(m_output->text());
        const QString ext = render::fileExtension(f);
        if (!ext.isEmpty() && info.suffix().toLower() != ext)
            m_output->setText(QDir::toNativeSeparators(info.dir().filePath(info.completeBaseName() + QLatin1Char('.') + ext)));
        return;
    }
    if (force)
        m_outputEdited = false;
    m_output->setText(
        QDir::toNativeSeparators(render::defaultOutputPath(*m_project, exportBaseName(), exportSettings().format,
                                                           queuedOutputs())));
}

void ProductionStudioWorkspace::loadPreferences()
{
    const QVariantMap p = m_settings.exportPreferences();
    m_updating = true;
    const int f = m_format->findData(p.value(QStringLiteral("format"), QStringLiteral("mp4")).toString());
    m_format->setCurrentIndex(std::max(0, f));
    const int q = m_quality->findData(p.value(QStringLiteral("quality"), 1).toInt());
    m_quality->setCurrentIndex(std::max(0, q));
    const int e = m_encoder->findData(p.value(QStringLiteral("encoder"), QStringLiteral("h264_mf")).toString());
    m_encoder->setCurrentIndex(std::max(0, e));
    m_sound->setChecked(p.value(QStringLiteral("sound"), true).toBool());
    m_subtitleFile->setChecked(p.value(QStringLiteral("subtitleFile"), false).toBool());
    m_burnSubtitles->setChecked(p.value(QStringLiteral("burnSubtitles"), false).toBool());
    m_transparent->setChecked(p.value(QStringLiteral("transparent"), false).toBool());
    m_updating = false;
    const QString preset = p.value(QStringLiteral("preset"), QStringLiteral("project")).toString();
    setPreset(preset);
    if (preset == QLatin1String("custom")) {
        m_width->setValue(p.value(QStringLiteral("width"), 1920).toInt());
        m_height->setValue(p.value(QStringLiteral("height"), 1080).toInt());
        m_fps->setValue(p.value(QStringLiteral("fps"), 24).toInt());
    }
}

void ProductionStudioWorkspace::savePreferences() const
{
    const render::ExportSettings s = exportSettings();
    m_settings.setExportPreferences({{QStringLiteral("format"), render::toString(s.format)},
                                     {QStringLiteral("preset"), m_preset->currentData().toString()},
                                     {QStringLiteral("width"), s.size.width()},
                                     {QStringLiteral("height"), s.size.height()},
                                     {QStringLiteral("fps"), s.fps},
                                     {QStringLiteral("quality"), s.quality},
                                     {QStringLiteral("encoder"), s.encoder},
                                     {QStringLiteral("sound"), s.includeAudio},
                                     {QStringLiteral("subtitleFile"), s.subtitleFile},
                                     {QStringLiteral("burnSubtitles"), m_burnSubtitles->isChecked()},
                                     {QStringLiteral("transparent"), m_transparent->isChecked()}});
}

// --------------------------------------------------------------------------
// Export
// --------------------------------------------------------------------------

bool ProductionStudioWorkspace::isExporting() const
{
    return (m_job && m_job->isRunning()) || (m_queue && m_queue->isRunning());
}

bool ProductionStudioWorkspace::startExport(bool confirmOverwrite)
{
    if (!m_project || isExporting())
        return false;
    const QStringList ids = m_oneScene->isChecked() ? QStringList{m_scene->currentData().toString()} : filmSceneIds();
    if (ids.isEmpty() || (ids.size() == 1 && ids.first().isEmpty())) {
        QMessageBox::information(this, tr("Export"), tr("There is nothing to export. Tick at least one scene."));
        return false;
    }
    QString error;
    const std::optional<render::ExportSettings> ready = readySettings(&error);
    if (!ready) {
        QMessageBox::warning(this, tr("Export"), error);
        return false;
    }
    const render::ExportSettings s = *ready;
    if (s.format != ExportFormat::PngSequence && QFileInfo::exists(s.outputPath) && confirmOverwrite) {
        if (QMessageBox::question(this, tr("Export"),
                                  tr("\"%1\" already exists. Replace it?").arg(QFileInfo(s.outputPath).fileName()))
            != QMessageBox::Yes)
            return false;
    }

    QStringList warnings;
    render::ExportInput input;
    {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        input = render::makeExportInput(*m_project, ids, ffmpegPath(), &warnings);
        QApplication::restoreOverrideCursor();
    }
    const QString base = QFileInfo(s.outputPath).completeBaseName();
    m_job = std::make_unique<render::ExportJob>(std::move(input), s, render::logPathFor(*m_project, base));
    connect(m_job.get(), &render::ExportJob::progress, this, &ProductionStudioWorkspace::onProgress);
    connect(m_job.get(), &render::ExportJob::finished, this, &ProductionStudioWorkspace::onFinished);
    savePreferences();

    m_progressBox->show();
    m_stage->setText(tr("Starting…"));
    m_progress->setRange(0, std::max(1, m_job->totalFrames()));
    m_progress->setValue(0);
    m_eta->clear();
    m_cancel->setEnabled(true);
    m_export->setEnabled(false);
    m_result->hide();
    m_job->start();
    emit statusMessage(warnings.isEmpty()
                           ? tr("Exporting \"%1\"…").arg(QFileInfo(s.outputPath).fileName())
                           : tr("Exporting with %n warning(s): %1", nullptr, int(warnings.size())).arg(warnings.first()));
    if (!warnings.isEmpty())
        m_stage->setToolTip(warnings.join(QLatin1Char('\n')));
    return true;
}

void ProductionStudioWorkspace::cancelExport()
{
    if (!isExporting())
        return;
    m_job->cancel();
    m_cancel->setEnabled(false);
    m_stage->setText(tr("Cancelling…"));
}

void ProductionStudioWorkspace::onProgress(const render::ExportProgress& p)
{
    if (!m_job && !m_queue->isRunning())
        return;
    if (m_queue->isRunning()) {
        const int i = m_queue->runningIndex();
        const int total = int(m_queue->tasks().size());
        m_stage->setText(tr("Queue %1 of %2: %3 — %4").arg(i + 1).arg(total).arg(m_queue->tasks().at(i).title, p.stage));
    }
    if (!m_queue->isRunning())
        m_stage->setText(p.stage);
    if (p.totalFrames > 0) {
        m_progress->setRange(0, p.totalFrames);
        m_progress->setValue(p.frame);
        QString eta = tr("Frame %1 of %2").arg(p.frame).arg(p.totalFrames);
        if (p.framesPerSecond > 0)
            eta += tr(" · %1 frames/s").arg(p.framesPerSecond, 0, 'f', 1);
        if (p.remainingMs >= 0 && p.frame < p.totalFrames)
            eta += tr(" · about %1 left").arg(shortTime(p.remainingMs));
        m_eta->setText(eta);
    } else {
        m_progress->setRange(0, 0); // busy
    }
}

void ProductionStudioWorkspace::onFinished(const render::ExportResult& result)
{
    m_lastResult = result;
    addHistory(result);
    m_progressBox->hide();
    // The job emitted this signal: delete it once the signal has returned.
    m_job.release()->deleteLater();
    refreshFfmpeg();
    showResult(result);
    emit exportFinished(result);
}

void ProductionStudioWorkspace::addHistory(const render::ExportResult& result)
{
    const QString name = QFileInfo(result.outputPath).fileName();
    QString text;
    if (result.status.ok())
        text = tr("✔ %1 — %2").arg(name, shortTime(result.elapsedMs));
    else if (result.cancelled)
        text = tr("✖ %1 — cancelled").arg(name);
    else
        text = tr("✖ %1 — failed").arg(name);
    auto* item = new QListWidgetItem(text);
    item->setData(kOutputRole, result.outputPath);
    item->setData(kLogRole, result.logPath);
    item->setToolTip(result.status.ok() ? QDir::toNativeSeparators(result.outputPath) : result.status.error());
    m_history->insertItem(0, item);
    m_history->setCurrentItem(item);
}

void ProductionStudioWorkspace::showResult(const render::ExportResult& result)
{
    const QString name = QFileInfo(result.outputPath).fileName();
    m_result->show();
    if (result.status.ok()) {
        m_result->setObjectName(QStringLiteral("Muted"));
        m_result->setText(result.subtitlePath.isEmpty()
                              ? tr("Saved %1").arg(QDir::toNativeSeparators(result.outputPath))
                              : tr("Saved %1\nSubtitles: %2")
                                    .arg(QDir::toNativeSeparators(result.outputPath),
                                         QDir::toNativeSeparators(result.subtitlePath)));
        emit statusMessage(tr("Exported \"%1\".").arg(name));
        m_outputEdited = false;
        suggestOutputPath(true); // the next export gets a new free name
    } else if (result.cancelled) {
        m_result->setObjectName(QStringLiteral("Muted"));
        m_result->setText(tr("The export was cancelled. Nothing was saved."));
        emit statusMessage(tr("Export cancelled."));
    } else {
        m_result->setObjectName(QStringLiteral("ErrorText"));
        m_result->setText(tr("The export failed: %1\nDetails are in the log: %2")
                              .arg(result.status.error(), QDir::toNativeSeparators(result.logPath)));
        emit statusMessage(tr("Export failed."));
    }
    // Object names drive the stylesheet colour.
    m_result->style()->unpolish(m_result);
    m_result->style()->polish(m_result);
}

// --------------------------------------------------------------------------
// Render queue (TD-050)
// --------------------------------------------------------------------------

std::optional<render::ExportSettings> ProductionStudioWorkspace::readySettings(QString* error)
{
    if (!m_project)
        return std::nullopt;
    // The project size preset follows the project's current settings.
    if (m_preset->currentData().toString() == QLatin1String("project"))
        setPreset(QStringLiteral("project"));
    render::ExportSettings s = exportSettings();
    s.outputPath = QDir::fromNativeSeparators(s.outputPath);
    if (!s.outputPath.isEmpty() && QFileInfo(s.outputPath).isRelative())
        s.outputPath = QDir(QDir(m_project->rootPath()).filePath(QStringLiteral("renders"))).filePath(s.outputPath);
    if (auto st = render::validateExportSettings(s); !st.ok()) {
        if (error)
            *error = st.error();
        return std::nullopt;
    }
    if (render::needsFfmpeg(s.format) && ffmpegPath().isEmpty()) {
        if (error)
            *error = m_ffmpegNote->text();
        return std::nullopt;
    }
    if (!canMake(s.format)) {
        if (error)
            *error = tr("This FFmpeg cannot make %1 (it has no %2 encoder).")
                         .arg(render::displayName(s.format), render::requiredEncoder(s.format));
        return std::nullopt;
    }
    return s;
}

QStringList ProductionStudioWorkspace::queuedOutputs() const
{
    QStringList out;
    if (!m_queue)
        return out;
    for (const render::RenderTask& t : m_queue->tasks()) {
        if (t.state == render::TaskState::Waiting || t.state == render::TaskState::Running)
            out << t.settings.outputPath;
    }
    return out;
}

bool ProductionStudioWorkspace::addToQueue()
{
    if (!m_project)
        return false;
    const QStringList ids = m_oneScene->isChecked() ? QStringList{m_scene->currentData().toString()} : filmSceneIds();
    if (ids.isEmpty() || (ids.size() == 1 && ids.first().isEmpty())) {
        m_queueStatus->setText(tr("There is nothing to add: tick at least one scene."));
        return false;
    }
    QString error;
    const std::optional<render::ExportSettings> s = readySettings(&error);
    if (!s) {
        m_queueStatus->setText(error);
        return false;
    }
    render::RenderTask task;
    task.title = tr("%1 (%2)").arg(QFileInfo(s->outputPath).completeBaseName(), render::displayName(s->format));
    task.episodeId = m_oneScene->isChecked() ? QString() : currentEpisode();
    task.sceneIds = ids;
    task.settings = *s;
    if (m_queue->add(task) < 0) {
        m_queueStatus->setText(tr("Another export in the queue saves to the same file: choose another name."));
        return false;
    }
    savePreferences();
    m_queueStatus->setText(tr("Added \"%1\". Click Start Queue when everything is in.").arg(task.title));
    m_outputEdited = false;
    suggestOutputPath(true);
    return true;
}

int ProductionStudioWorkspace::addAllEpisodesToQueue()
{
    if (!m_project)
        return 0;
    QString error;
    const std::optional<render::ExportSettings> base = readySettings(&error);
    if (!base) {
        m_queueStatus->setText(error);
        return 0;
    }
    int added = 0, empty = 0;
    for (const Episode& e : m_project->episodes()) {
        const QStringList ids = m_project->filmSceneIds(e.id);
        if (ids.isEmpty()) {
            ++empty;
            continue;
        }
        render::RenderTask task;
        task.settings = *base;
        task.settings.outputPath = render::defaultOutputPath(*m_project, e.name, base->format, queuedOutputs());
        task.title = tr("%1 (%2)").arg(e.name, render::displayName(base->format));
        task.episodeId = e.id;
        task.sceneIds = ids;
        added += m_queue->add(task) >= 0 ? 1 : 0;
    }
    if (added > 0)
        savePreferences();
    m_queueStatus->setText(m_project->episodes().isEmpty() ? tr("The project has no episodes yet: click New Episode.")
                           : empty > 0 ? tr("%n episode(s) added; %1 without scenes left out.", nullptr, added).arg(empty)
                                       : tr("%n episode(s) added. Click Start Queue.", nullptr, added));
    m_outputEdited = false;
    suggestOutputPath(true);
    return added;
}

bool ProductionStudioWorkspace::startQueue()
{
    if (!m_project || (m_job && m_job->isRunning()))
        return false;
    for (const render::RenderTask& t : m_queue->tasks()) {
        if (t.state == render::TaskState::Waiting && render::needsFfmpeg(t.settings.format) && ffmpegPath().isEmpty()) {
            m_queueStatus->setText(m_ffmpegNote->text());
            return false;
        }
    }
    if (!m_queue->start())
        return false;
    m_queueStatus->setText(tr("Making the queue… You can keep working."));
    refreshButtons();
    return true;
}

void ProductionStudioWorkspace::stopQueue()
{
    if (!m_queue->isRunning())
        return;
    m_queue->stop();
    m_cancel->setEnabled(false);
    m_stage->setText(tr("Stopping…"));
}

void ProductionStudioWorkspace::refreshQueue()
{
    const int row = m_queueList->currentRow();
    m_queueList->clear();
    const QList<render::RenderTask>& tasks = m_queue->tasks();
    for (int i = 0; i < tasks.size(); ++i) {
        const render::RenderTask& t = tasks.at(i);
        QString mark;
        switch (t.state) {
        case render::TaskState::Waiting: mark = QStringLiteral("…"); break;
        case render::TaskState::Running: mark = QStringLiteral("▶"); break;
        case render::TaskState::Done: mark = QStringLiteral("✔"); break;
        case render::TaskState::Failed:
        case render::TaskState::Cancelled: mark = QStringLiteral("✖"); break;
        }
        auto* item = new QListWidgetItem(tr("%1 %2 — %3").arg(mark, t.title, render::displayName(t.state)), m_queueList);
        item->setData(kOutputRole, t.settings.outputPath);
        item->setData(kEpisodeRole, t.episodeId);
        item->setToolTip(t.state == render::TaskState::Failed ? t.result.status.error()
                                                              : QDir::toNativeSeparators(t.settings.outputPath));
    }
    if (row >= 0 && row < m_queueList->count())
        m_queueList->setCurrentRow(row);
    refreshButtons();
}

void ProductionStudioWorkspace::refreshButtons()
{
    if (!m_queueList)
        return;
    const bool queueRuns = m_queue->isRunning();
    const bool jobRuns = m_job && m_job->isRunning();
    const int row = m_queueList->currentRow();
    m_addQueue->setEnabled(m_project != nullptr);
    m_addAll->setEnabled(m_project && !m_project->episodes().isEmpty());
    m_startQueue->setEnabled(!queueRuns && !jobRuns && m_queue->count(render::TaskState::Waiting) > 0);
    m_stopQueue->setEnabled(queueRuns);
    m_removeTask->setEnabled(row >= 0 && row != m_queue->runningIndex());
    m_clearTasks->setEnabled(m_queue->count(render::TaskState::Done) + m_queue->count(render::TaskState::Failed) +
                                 m_queue->count(render::TaskState::Cancelled) >
                             0);
    if (queueRuns)
        m_export->setEnabled(false);
}

} // namespace cf::ui
