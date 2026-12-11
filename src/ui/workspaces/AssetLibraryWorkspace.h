#pragma once

#include "core/assets/AssetRecord.h"
#include "core/assets/AssetImportJob.h"
#include "ui/workspaces/Workspace.h"

#include <QHash>
#include <QPointer>
#include <QThreadPool>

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
class QStackedWidget;

namespace cf {
class AppSettings;
}

namespace cf::ui {

/// Browses, imports and manages the files of the open project.
///
/// Thumbnails are generated on a small background thread pool (two threads
/// at most) and cached on disk, so the UI stays responsive and large images
/// are never fully decoded on the UI thread.
class AssetLibraryWorkspace : public Workspace {
    Q_OBJECT

public:
    struct ImportSummary {
        int imported = 0;
        int duplicates = 0;
        int restored = 0;
        QStringList errors;
    };

    explicit AssetLibraryWorkspace(AppSettings& settings, QWidget* parent = nullptr);
    ~AssetLibraryWorkspace() override;

    void setProject(Project* project) override;
    void activated() override;

    /// Imports files into the open project and refreshes the view, blocking
    /// until done. Does not show dialogs. Used by tests and small imports.
    ImportSummary importFiles(const QStringList& paths);

    /// Imports files on a background thread with a progress bar and Cancel
    /// button; the window stays usable. Returns false if an import is
    /// already running. importFinished() is emitted at the end.
    bool startImport(const QStringList& paths);
    bool isImporting() const { return m_importJob != nullptr; }
    void cancelImport();

    int visibleAssetCount() const;
    /// Waits for pending thumbnail jobs (used by tests).
    void waitForThumbnails();

signals:
    void statusMessage(const QString& text);
    void importFinished(const cf::ui::AssetLibraryWorkspace::ImportSummary& summary);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    QWidget* buildLibraryPage();
    QWidget* buildDetailsPanel(QWidget* parent);
    void reload();
    void updateDetails();
    void applyInterfaceLevel();
    void requestThumbnail(const AssetRecord& record);
    void reportImport(const ImportSummary& summary);
    void announceImport(const ImportSummary& summary);
    void stopImportJob();
    std::optional<AssetRecord> selectedRecord() const;
    QIcon placeholderIcon(const AssetRecord& record) const;

    void onImportClicked();
    void onRemoveClicked();
    void onRelocateClicked();

    AppSettings& m_settings;
    QPointer<Project> m_project;

    QStackedWidget* m_stack = nullptr;
    QLineEdit* m_search = nullptr;
    QComboBox* m_category = nullptr;
    QCheckBox* m_favoritesOnly = nullptr;
    QCheckBox* m_missingOnly = nullptr;
    QLabel* m_countLabel = nullptr;
    QListWidget* m_list = nullptr;

    QWidget* m_details = nullptr;
    QLabel* m_preview = nullptr;
    QLineEdit* m_name = nullptr;
    QLabel* m_info = nullptr;
    QLabel* m_technical = nullptr;
    QLabel* m_missingWarning = nullptr;
    QCheckBox* m_favorite = nullptr;
    QLineEdit* m_tags = nullptr;
    QPushButton* m_relocate = nullptr;
    QPushButton* m_reveal = nullptr;
    QPushButton* m_remove = nullptr;

    QWidget* m_importBar = nullptr;
    QLabel* m_importLabel = nullptr;
    QProgressBar* m_importProgress = nullptr;
    QPushButton* m_importButton = nullptr;
    std::unique_ptr<AssetImportJob> m_importJob;

    QHash<QString, AssetRecord> m_records;
    QHash<QString, QListWidgetItem*> m_items;
    QHash<QString, QImage> m_thumbnails;
    QThreadPool m_thumbnailPool;
    quint64 m_generation = 0;
    bool m_updatingDetails = false;
};

} // namespace cf::ui
