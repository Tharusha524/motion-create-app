#include "ui/workspaces/AssetLibraryWorkspace.h"

#include "core/assets/AssetImageCache.h"
#include "core/assets/AssetModelCache.h"
#include "core/assets/AssetManager.h"
#include "core/character/CharacterLibrary.h"
#include "core/assets/ThumbnailCache.h"
#include "core/project/Project.h"
#include "core/scene/SceneLibrary.h"
#include "core/settings/AppSettings.h"
#include "core/util/FileUtils.h"
#include "core/util/Logging.h"
#include "ui/Icons.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace cf::ui {

namespace {

constexpr int kIdRole = Qt::UserRole + 1;
constexpr int kThumbEdge = 96;

struct ThumbJob {
    QString assetId;
    QImage image;
    QString error;
};

/// Centers an image on a transparent square so grid labels line up.
/// Runs on worker threads (QPainter on a QImage is thread-safe).
QImage padToSquare(const QImage& source)
{
    const int edge = std::max(source.width(), source.height());
    QImage out(edge, edge, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter painter(&out);
    painter.drawImage((edge - source.width()) / 2, (edge - source.height()) / 2, source);
    painter.end();
    return out;
}

} // namespace

AssetLibraryWorkspace::AssetLibraryWorkspace(AppSettings& settings, QWidget* parent)
    : Workspace(QStringLiteral("assets"), tr("Asset Library"), loadIcon(QStringLiteral("assets")), parent)
    , m_settings(settings)
{
    // Thumbnails must never compete with the editor for every CPU core.
    m_thumbnailPool.setMaxThreadCount(2);
    setAcceptDrops(true);

    m_stack = new QStackedWidget(this);

    auto* emptyPage = new QWidget(m_stack);
    {
        auto* l = new QVBoxLayout(emptyPage);
        l->setContentsMargins(40, 32, 40, 32);
        auto* title = new QLabel(tr("Asset Library"), emptyPage);
        title->setObjectName(QStringLiteral("Heading"));
        l->addWidget(title);
        auto* text = new QLabel(tr("Open or create a project to manage its images, vector art, audio, video and 3D "
                                   "model files. Imported files are copied into the project folder so it stays "
                                   "complete when moved or backed up."),
                                emptyPage);
        text->setObjectName(QStringLiteral("Muted"));
        text->setWordWrap(true);
        l->addWidget(text);
        l->addStretch();
    }
    m_stack->addWidget(emptyPage);
    m_stack->addWidget(buildLibraryPage());

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(m_stack);

    connect(&m_settings, &AppSettings::interfaceLevelChanged, this, [this] { applyInterfaceLevel(); });
    applyInterfaceLevel();
    setProject(nullptr);
}

AssetLibraryWorkspace::~AssetLibraryWorkspace()
{
    stopImportJob();
    ++m_generation;
    m_thumbnailPool.clear();
    m_thumbnailPool.waitForDone();
}

QWidget* AssetLibraryWorkspace::buildLibraryPage()
{
    auto* page = new QWidget(m_stack);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(20, 16, 20, 16);
    layout->setSpacing(10);

    auto* toolbar = new QHBoxLayout();
    auto* importButton = new QPushButton(loadIcon(QStringLiteral("import")), tr("Import Files…"), page);
    importButton->setObjectName(QStringLiteral("ImportFilesButton"));
    importButton->setProperty("accent", true);
    importButton->setToolTip(tr("Copy images, SVG, audio, video or 3D model (.glb, .gltf) files into this project. You can also drag "
                                "files onto this page."));
    connect(importButton, &QPushButton::clicked, this, &AssetLibraryWorkspace::onImportClicked);
    m_importButton = importButton;
    toolbar->addWidget(importButton);
    toolbar->addSpacing(12);

    m_search = new QLineEdit(page);
    m_search->setPlaceholderText(tr("Search by name or tag…"));
    m_search->setClearButtonEnabled(true);
    m_search->setMinimumWidth(220);
    connect(m_search, &QLineEdit::textChanged, this, &AssetLibraryWorkspace::reload);
    toolbar->addWidget(m_search);

    m_category = new QComboBox(page);
    m_category->addItem(tr("All types"), QString());
    for (AssetCategory c : allAssetCategories())
        m_category->addItem(displayName(c), toString(c));
    connect(m_category, &QComboBox::currentIndexChanged, this, &AssetLibraryWorkspace::reload);
    toolbar->addWidget(m_category);

    m_favoritesOnly = new QCheckBox(tr("Favorites"), page);
    connect(m_favoritesOnly, &QCheckBox::toggled, this, &AssetLibraryWorkspace::reload);
    toolbar->addWidget(m_favoritesOnly);

    m_missingOnly = new QCheckBox(tr("Missing files"), page);
    m_missingOnly->setToolTip(tr("Show only assets whose file is no longer in the project folder"));
    connect(m_missingOnly, &QCheckBox::toggled, this, &AssetLibraryWorkspace::reload);
    toolbar->addWidget(m_missingOnly);

    toolbar->addStretch();
    m_countLabel = new QLabel(page);
    m_countLabel->setObjectName(QStringLiteral("Muted"));
    toolbar->addWidget(m_countLabel);
    layout->addLayout(toolbar);

    // Shown while a background import runs.
    m_importBar = new QWidget(page);
    m_importBar->setObjectName(QStringLiteral("ImportBar"));
    {
        auto* row = new QHBoxLayout(m_importBar);
        row->setContentsMargins(0, 0, 0, 0);
        m_importLabel = new QLabel(m_importBar);
        m_importLabel->setObjectName(QStringLiteral("Muted"));
        m_importLabel->setMinimumWidth(200);
        row->addWidget(m_importLabel, 1);
        m_importProgress = new QProgressBar(m_importBar);
        m_importProgress->setObjectName(QStringLiteral("ImportProgress"));
        m_importProgress->setRange(0, 100);
        m_importProgress->setMaximumWidth(320);
        row->addWidget(m_importProgress, 1);
        auto* cancel = new QPushButton(tr("Cancel"), m_importBar);
        cancel->setObjectName(QStringLiteral("CancelImportButton"));
        cancel->setToolTip(tr("Stop importing. Files already imported stay in the library."));
        connect(cancel, &QPushButton::clicked, this, &AssetLibraryWorkspace::cancelImport);
        row->addWidget(cancel);
    }
    m_importBar->hide();
    layout->addWidget(m_importBar);

    auto* splitter = new QSplitter(Qt::Horizontal, page);
    m_list = new QListWidget(splitter);
    m_list->setObjectName(QStringLiteral("AssetList"));
    m_list->setViewMode(QListView::IconMode);
    m_list->setIconSize(QSize(kThumbEdge, kThumbEdge));
    m_list->setGridSize(QSize(kThumbEdge + 40, kThumbEdge + 46));
    m_list->setResizeMode(QListView::Adjust);
    m_list->setMovement(QListView::Static);
    m_list->setWordWrap(true);
    m_list->setUniformItemSizes(true);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    connect(m_list, &QListWidget::currentItemChanged, this, &AssetLibraryWorkspace::updateDetails);
    splitter->addWidget(m_list);
    splitter->addWidget(buildDetailsPanel(splitter));
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 1);
    layout->addWidget(splitter, 1);

    auto* hint = new QLabel(tr("Tip: drag files from File Explorer onto this page to import them."), page);
    hint->setObjectName(QStringLiteral("Muted"));
    layout->addWidget(hint);
    return page;
}

QWidget* AssetLibraryWorkspace::buildDetailsPanel(QWidget* parent)
{
    m_details = new QWidget(parent);
    m_details->setMinimumWidth(330);
    auto* l = new QVBoxLayout(m_details);
    l->setContentsMargins(12, 0, 0, 0);

    m_preview = new QLabel(m_details);
    m_preview->setAlignment(Qt::AlignCenter);
    m_preview->setMinimumHeight(170);
    m_preview->setObjectName(QStringLiteral("Card"));
    l->addWidget(m_preview);

    m_missingWarning = new QLabel(tr("The file for this asset is missing from the project folder. Use "
                                     "\"Relocate…\" to choose a replacement."),
                                  m_details);
    m_missingWarning->setObjectName(QStringLiteral("ErrorText"));
    m_missingWarning->setWordWrap(true);
    l->addWidget(m_missingWarning);

    auto* form = new QFormLayout();
    m_name = new QLineEdit(m_details);
    connect(m_name, &QLineEdit::editingFinished, this, [this] {
        const auto record = selectedRecord();
        if (m_updatingDetails || !record || !m_project || m_name->text().simplified() == record->name)
            return;
        if (auto st = m_project->assets().rename(record->id, m_name->text()); !st.ok()) {
            QMessageBox::warning(this, tr("Rename Asset"), st.error());
            m_name->setText(record->name);
            return;
        }
        reload();
    });
    form->addRow(tr("Name"), m_name);

    m_tags = new QLineEdit(m_details);
    m_tags->setPlaceholderText(tr("e.g. forest, night"));
    m_tags->setToolTip(tr("Comma-separated tags used by search"));
    connect(m_tags, &QLineEdit::editingFinished, this, [this] {
        const auto record = selectedRecord();
        if (m_updatingDetails || !record || !m_project)
            return;
        const QStringList tags = AssetManager::normalizeTags(m_tags->text().split(QLatin1Char(',')));
        if (tags == record->tags)
            return;
        if (auto st = m_project->assets().setTags(record->id, tags); !st.ok()) {
            QMessageBox::warning(this, tr("Asset Tags"), st.error());
            return;
        }
        reload();
    });
    form->addRow(tr("Tags"), m_tags);

    m_favorite = new QCheckBox(tr("Favorite"), m_details);
    connect(m_favorite, &QCheckBox::toggled, this, [this](bool on) {
        const auto record = selectedRecord();
        if (m_updatingDetails || !record || !m_project)
            return;
        if (auto st = m_project->assets().setFavorite(record->id, on); !st.ok()) {
            QMessageBox::warning(this, tr("Favorite"), st.error());
            return;
        }
        reload();
    });
    form->addRow(QString(), m_favorite);
    l->addLayout(form);

    m_info = new QLabel(m_details);
    m_info->setWordWrap(true);
    m_info->setTextInteractionFlags(Qt::TextSelectableByMouse);
    l->addWidget(m_info);

    m_technical = new QLabel(m_details);
    m_technical->setObjectName(QStringLiteral("Muted"));
    m_technical->setWordWrap(true);
    m_technical->setTextInteractionFlags(Qt::TextSelectableByMouse);
    l->addWidget(m_technical);

    auto* buttons = new QHBoxLayout();
    m_reveal = new QPushButton(loadIcon(QStringLiteral("folder")), tr("Show File"), m_details);
    m_reveal->setToolTip(tr("Open the folder that contains this file"));
    connect(m_reveal, &QPushButton::clicked, this, [this] {
        const auto record = selectedRecord();
        if (record && m_project) {
            const QString path = m_project->assets().absolutePath(*record);
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
        }
    });
    m_relocate = new QPushButton(tr("Relocate…"), m_details);
    m_relocate->setToolTip(tr("Replace this asset's file with another file of the same type"));
    connect(m_relocate, &QPushButton::clicked, this, &AssetLibraryWorkspace::onRelocateClicked);
    m_remove = new QPushButton(loadIcon(QStringLiteral("trash")), tr("Remove"), m_details);
    m_remove->setToolTip(tr("Remove this asset and its copy inside the project"));
    connect(m_remove, &QPushButton::clicked, this, &AssetLibraryWorkspace::onRemoveClicked);
    buttons->addWidget(m_reveal);
    buttons->addWidget(m_relocate);
    buttons->addWidget(m_remove);
    l->addLayout(buttons);
    l->addStretch();
    return m_details;
}

void AssetLibraryWorkspace::applyInterfaceLevel()
{
    if (m_technical)
        m_technical->setVisible(m_settings.interfaceLevel() == InterfaceLevel::Advanced);
}

void AssetLibraryWorkspace::setProject(Project* project)
{
    stopImportJob(); // the job refers to the old project's asset manager
    ++m_generation; // results of running thumbnail jobs are now ignored
    m_project = project;
    m_records.clear();
    m_items.clear();
    m_thumbnails.clear();
    m_list->clear();
    m_stack->setCurrentIndex(project ? 1 : 0);
    if (project)
        reload();
}

void AssetLibraryWorkspace::activated()
{
    if (m_project)
        reload(); // picks up files deleted or restored outside the app
}

QIcon AssetLibraryWorkspace::placeholderIcon(const AssetRecord& record) const
{
    switch (record.category) {
    case AssetCategory::Audio: return loadIcon(QStringLiteral("file-audio"));
    case AssetCategory::Video: return loadIcon(QStringLiteral("file-video"));
    case AssetCategory::Model: return loadIcon(QStringLiteral("file-model"));
    case AssetCategory::Image:
    case AssetCategory::Vector: break;
    }
    return loadIcon(QStringLiteral("file-image"));
}

void AssetLibraryWorkspace::reload()
{
    if (!m_project)
        return;

    const QString previousId = selectedRecord() ? selectedRecord()->id : QString();
    ++m_generation;
    m_records.clear();
    m_items.clear();
    m_list->clear();

    AssetFilter filter;
    filter.text = m_search->text();
    filter.favoritesOnly = m_favoritesOnly->isChecked();
    filter.category = categoryFromString(m_category->currentData().toString());

    auto result = m_project->assets().list(filter);
    if (!result.ok()) {
        m_countLabel->setText(tr("Could not load assets"));
        emit statusMessage(result.error());
        qCWarning(lcAssets) << result.error();
        updateDetails();
        return;
    }

    int missingCount = 0;
    for (const AssetRecord& record : result.value()) {
        const bool missing = m_project->assets().isMissing(record);
        if (missing)
            ++missingCount;
        if (m_missingOnly->isChecked() && !missing)
            continue;

        auto* item = new QListWidgetItem(m_list);
        item->setData(kIdRole, record.id);
        item->setText(record.favorite ? QStringLiteral("★ ") + record.name : record.name);
        if (missing) {
            item->setIcon(loadIcon(QStringLiteral("warning")));
            item->setToolTip(tr("%1\nFile missing").arg(record.name));
        } else {
            const auto cached = m_thumbnails.constFind(record.id);
            item->setIcon(cached != m_thumbnails.constEnd() ? QIcon(QPixmap::fromImage(*cached))
                                                            : placeholderIcon(record));
            item->setToolTip(QStringLiteral("%1\n%2 · %3")
                                 .arg(record.name, displayName(record.category), fs::formatBytes(record.sizeBytes)));
            if (cached == m_thumbnails.constEnd())
                requestThumbnail(record);
        }
        m_records.insert(record.id, record);
        m_items.insert(record.id, item);
        if (record.id == previousId)
            m_list->setCurrentItem(item);
    }

    QString countText = tr("%n asset(s)", nullptr, m_list->count());
    if (missingCount > 0)
        countText += tr(" · %n missing", nullptr, missingCount);
    m_countLabel->setText(countText);
    updateDetails();
}

void AssetLibraryWorkspace::requestThumbnail(const AssetRecord& record)
{
    if (!m_project || (record.category != AssetCategory::Image && record.category != AssetCategory::Vector &&
                       record.category != AssetCategory::Model))
        return;
    const QString source = m_project->assets().absolutePath(record);
    if (source.isEmpty())
        return;

    // Copy what the job needs: the job must not touch the Project, which may
    // be closed while the job runs.
    const ThumbnailCache cache(m_project->thumbnails().cacheDir(), kThumbEdge * 2);
    const QString id = record.id;
    const QString key = record.sha256;
    const quint64 generation = m_generation;

    auto* watcher = new QFutureWatcher<ThumbJob>(this);
    connect(watcher, &QFutureWatcher<ThumbJob>::finished, this, [this, watcher, generation] {
        const ThumbJob job = watcher->result();
        watcher->deleteLater();
        if (generation != m_generation)
            return;
        if (job.image.isNull()) {
            qCDebug(lcAssets) << "Thumbnail failed:" << job.error;
            return;
        }
        m_thumbnails.insert(job.assetId, job.image);
        if (QListWidgetItem* item = m_items.value(job.assetId))
            item->setIcon(QIcon(QPixmap::fromImage(job.image)));
        if (const auto selected = selectedRecord(); selected && selected->id == job.assetId)
            updateDetails();
    });
    watcher->setFuture(QtConcurrent::run(&m_thumbnailPool, [cache, key, source, id] {
        ThumbJob job;
        job.assetId = id;
        auto result = cache.getOrCreate(key, source);
        if (result.ok())
            job.image = padToSquare(result.value());
        else
            job.error = result.error();
        return job;
    }));
}

void AssetLibraryWorkspace::waitForThumbnails()
{
    m_thumbnailPool.waitForDone();
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();
}

std::optional<AssetRecord> AssetLibraryWorkspace::selectedRecord() const
{
    const QListWidgetItem* item = m_list ? m_list->currentItem() : nullptr;
    if (!item)
        return std::nullopt;
    const auto it = m_records.constFind(item->data(kIdRole).toString());
    if (it == m_records.constEnd())
        return std::nullopt;
    return *it;
}

void AssetLibraryWorkspace::updateDetails()
{
    const auto record = selectedRecord();
    m_details->setEnabled(record.has_value());
    m_updatingDetails = true;

    if (!record || !m_project) {
        m_preview->setPixmap({});
        m_preview->setText(tr("Select an asset to see its details."));
        m_name->clear();
        m_tags->clear();
        m_favorite->setChecked(false);
        m_info->clear();
        m_technical->clear();
        m_missingWarning->hide();
        m_relocate->setEnabled(false);
        m_updatingDetails = false;
        return;
    }

    const bool missing = m_project->assets().isMissing(*record);
    const auto thumb = m_thumbnails.constFind(record->id);
    if (thumb != m_thumbnails.constEnd()) {
        m_preview->setPixmap(QPixmap::fromImage(*thumb));
    } else {
        m_preview->setPixmap(missing ? loadIcon(QStringLiteral("warning")).pixmap(64, 64)
                                     : placeholderIcon(*record).pixmap(64, 64));
    }

    m_name->setText(record->name);
    m_tags->setText(record->tags.join(QStringLiteral(", ")));
    m_favorite->setChecked(record->favorite);
    m_missingWarning->setVisible(missing);
    m_relocate->setEnabled(true);
    m_reveal->setEnabled(!missing);

    const QLocale locale;
    m_info->setText(tr("%1 · %2\nImported %3")
                        .arg(displayName(record->category), fs::formatBytes(record->sizeBytes),
                             locale.toString(record->importedUtc.toLocalTime(), QLocale::ShortFormat)));
    m_technical->setText(tr("File: %1\nSHA-256: %2\nImported from: %3")
                             .arg(record->relativePath, record->sha256,
                                  QDir::toNativeSeparators(record->sourcePath)));
    m_updatingDetails = false;
}

AssetLibraryWorkspace::ImportSummary AssetLibraryWorkspace::importFiles(const QStringList& paths)
{
    ImportSummary summary;
    if (!m_project) {
        summary.errors << tr("No project is open.");
        return summary;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (const QString& path : paths) {
        auto result = m_project->assets().importFile(path);
        if (!result.ok()) {
            summary.errors << result.error();
            continue;
        }
        if (result.value().duplicate) {
            ++summary.duplicates;
            if (result.value().restoredMissingFile)
                ++summary.restored;
        } else {
            ++summary.imported;
        }
    }
    QApplication::restoreOverrideCursor();
    reload();
    announceImport(summary);
    return summary;
}

void AssetLibraryWorkspace::announceImport(const ImportSummary& summary)
{
    QStringList parts;
    if (summary.imported > 0)
        parts << tr("%n file(s) imported", nullptr, summary.imported);
    if (summary.duplicates > 0)
        parts << tr("%n already in the library", nullptr, summary.duplicates);
    if (summary.restored > 0)
        parts << tr("%n missing file(s) restored", nullptr, summary.restored);
    if (!summary.errors.isEmpty())
        parts << tr("%n failed", nullptr, int(summary.errors.size()));
    if (!parts.isEmpty())
        emit statusMessage(parts.join(QStringLiteral(" · ")));
}

bool AssetLibraryWorkspace::startImport(const QStringList& paths)
{
    if (!m_project || paths.isEmpty())
        return false;
    if (m_importJob) {
        emit statusMessage(tr("An import is already running. Wait for it to finish or cancel it."));
        return false;
    }
    m_importJob = std::make_unique<AssetImportJob>(m_project->assets(), m_project->rootPath(), paths);
    AssetImportJob* job = m_importJob.get();
    const int count = job->fileCount();
    connect(job, &AssetImportJob::progress, this, [this, count](int index, const QString& name, int percent) {
        m_importLabel->setText(tr("Importing %1 (%2 of %3)…").arg(name).arg(index + 1).arg(count));
        m_importProgress->setValue(percent);
    });
    connect(job, &AssetImportJob::fileImported, this, [this] { reload(); });
    connect(job, &AssetImportJob::finished, this, [this](const AssetImportSummary& result) {
        ImportSummary summary;
        summary.errors = result.errors;
        for (const ImportResult& r : result.results) {
            if (r.duplicate) {
                ++summary.duplicates;
                if (r.restoredMissingFile)
                    ++summary.restored;
            } else {
                ++summary.imported;
            }
        }
        // Delete the job after this signal handler returns.
        m_importJob.release()->deleteLater();
        m_importBar->hide();
        m_importButton->setEnabled(true);
        reload();
        announceImport(summary);
        if (result.cancelled)
            emit statusMessage(tr("Import cancelled. %n file(s) were added before it stopped.", nullptr,
                                  summary.imported));
        emit importFinished(summary);
        if (isVisible())
            reportImport(summary);
    });
    m_importLabel->setText(tr("Preparing import…"));
    m_importProgress->setValue(0);
    m_importBar->show();
    m_importButton->setEnabled(false);
    job->start();
    return true;
}

void AssetLibraryWorkspace::cancelImport()
{
    if (m_importJob) {
        m_importJob->cancel();
        m_importLabel->setText(tr("Cancelling…"));
    }
}

void AssetLibraryWorkspace::stopImportJob()
{
    if (!m_importJob)
        return;
    m_importJob->disconnect(this);
    m_importJob.reset(); // cancels and waits for the worker
    m_importBar->hide();
    m_importButton->setEnabled(true);
}

void AssetLibraryWorkspace::reportImport(const ImportSummary& summary)
{
    if (summary.errors.isEmpty())
        return;
    QMessageBox box(QMessageBox::Warning, tr("Import Files"),
                    tr("%n file(s) could not be imported.", nullptr, int(summary.errors.size())), QMessageBox::Ok,
                    this);
    box.setDetailedText(summary.errors.join(QStringLiteral("\n\n")));
    box.setInformativeText(summary.errors.first());
    box.exec();
}

void AssetLibraryWorkspace::onImportClicked()
{
    if (!m_project)
        return;
    const QStringList files =
        QFileDialog::getOpenFileNames(this, tr("Import Files"), QString(), AssetManager::fileDialogFilter());
    if (!files.isEmpty())
        startImport(files);
}

void AssetLibraryWorkspace::onRemoveClicked()
{
    const auto record = selectedRecord();
    if (!record || !m_project)
        return;
    QString message = tr("Remove \"%1\" from this project?\n\nThe copy inside the project folder will be deleted. "
                         "The original file you imported from is not touched.")
                          .arg(record->name);
    const QStringList users = m_project->characters().charactersUsingAsset(record->id);
    if (!users.isEmpty()) {
        message += tr("\n\nWarning: this image is used by %n character(s): %1. They will show a placeholder "
                      "instead. Removing an asset cannot be undone.",
                      nullptr, int(users.size()))
                       .arg(users.join(QStringLiteral(", ")));
    }
    const QStringList scenes = m_project->scenes().scenesUsingAsset(record->id);
    if (!scenes.isEmpty()) {
        message += tr("\n\nWarning: this image is used in %n scene(s): %1. It will show a placeholder there.",
                      nullptr, int(scenes.size()))
                       .arg(scenes.join(QStringLiteral(", ")));
    }
    const auto answer =
        QMessageBox::question(this, tr("Remove Asset"), message, QMessageBox::Yes | QMessageBox::Cancel,
                              QMessageBox::Cancel);
    if (answer != QMessageBox::Yes)
        return;
    if (auto st = m_project->assets().remove(record->id); !st.ok()) {
        QMessageBox::warning(this, tr("Remove Asset"), st.error());
        return;
    }
    m_thumbnails.remove(record->id);
    m_project->assetImages().invalidate(record->id);
    m_project->assetModels().invalidate(record->id);
    emit statusMessage(tr("Removed \"%1\"").arg(record->name));
    reload();
}

void AssetLibraryWorkspace::onRelocateClicked()
{
    const auto record = selectedRecord();
    if (!record || !m_project)
        return;

    QStringList patterns;
    for (const QString& ext : AssetManager::supportedExtensions()) {
        if (AssetManager::categoryForFile(QStringLiteral("x.") + ext) == record->category)
            patterns << QStringLiteral("*.") + ext;
    }
    const QString filter = QStringLiteral("%1 (%2)").arg(displayName(record->category), patterns.join(QLatin1Char(' ')));
    const QString file = QFileDialog::getOpenFileName(this, tr("Choose a Replacement File"),
                                                      QFileInfo(record->sourcePath).absolutePath(), filter);
    if (file.isEmpty())
        return;
    if (auto st = m_project->assets().relocate(record->id, file); !st.ok()) {
        QMessageBox::warning(this, tr("Relocate Asset"), st.error());
        return;
    }
    m_thumbnails.remove(record->id);
    m_project->assetImages().invalidate(record->id);
    m_project->assetModels().invalidate(record->id);
    emit statusMessage(tr("Relocated \"%1\"").arg(record->name));
    reload();
}

void AssetLibraryWorkspace::dragEnterEvent(QDragEnterEvent* event)
{
    if (m_project && event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void AssetLibraryWorkspace::dropEvent(QDropEvent* event)
{
    if (!m_project)
        return;
    QStringList files;
    for (const QUrl& url : event->mimeData()->urls()) {
        if (url.isLocalFile())
            files << url.toLocalFile();
    }
    if (files.isEmpty())
        return;
    event->acceptProposedAction();
    startImport(files);
}

int AssetLibraryWorkspace::visibleAssetCount() const { return m_list->count(); }

} // namespace cf::ui
