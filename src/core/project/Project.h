#pragma once

#include "core/project/ProjectManifest.h"
#include "core/util/Result.h"

#include <QDateTime>
#include <QObject>
#include <QString>
#include <QStringList>

#include <memory>
#include <optional>

class QLockFile;
class QUndoStack;

namespace cf {

class AssetImageCache;
class AssetModelCache;
class AssetManager;
class ProjectDatabase;
class ThumbnailCache;

namespace audio {
class AudioCache;
}
namespace character {
class CharacterLibrary;
}
namespace scene {
class SceneLibrary;
}

/// Project properties that can be edited (and undone) as a unit.
struct ProjectMetadata {
    QString name;
    QString description;
    VideoSettings video;
    FilmOrder film;
    QList<Episode> episodes;

    friend bool operator==(const ProjectMetadata&, const ProjectMetadata&) = default;
};

/// An open CartoonForge project folder.
///
/// A Project holds an exclusive lock on its folder for as long as it exists,
/// so the same project cannot be opened twice (by this or another process).
/// Destroying a Project never deletes its autosave data; that only happens
/// on save() or an explicit discardAutosave(), so data survives a crash.
class Project : public QObject {
    Q_OBJECT

public:
    /// Creates <parentDir>/<sanitized name>/ with the standard layout.
    /// Fails if that folder already exists and is not empty.
    static Result<std::unique_ptr<Project>> create(const QString& parentDir, const QString& name,
                                                   const VideoSettings& video, const QString& description = {});

    /// Opens a project from its folder or its project.json file.
    static Result<std::unique_ptr<Project>> open(const QString& path);

    /// Folder name used for a project with the given name.
    static QString folderNameFor(const QString& projectName);

    ~Project() override;

    QString rootPath() const { return m_root; }
    QString manifestPath() const;
    QString databasePath() const;
    QString autosaveManifestPath() const;

    const ProjectManifest& manifest() const { return m_manifest; }
    QString name() const { return m_manifest.name; }

    // Metadata edits are undoable steps on undoStack().
    void setName(const QString& name);
    void setDescription(const QString& description);
    Status setVideoSettings(const VideoSettings& video);
    ProjectMetadata metadata() const;
    /// Changes all metadata as one undo step (used by the Properties dialog).
    Status setMetadata(const ProjectMetadata& metadata, const QString& undoText);
    /// Film order for the Production Studio (one undo step).
    void setFilm(const FilmOrder& film, const QString& undoText);
    /// Ids of the scenes in the film, in order.
    QStringList filmSceneIds() const;
    /// Episodes (TD-050): each a named film of chosen scenes.
    const QList<Episode>& episodes() const { return m_manifest.episodes; }
    const Episode* episode(const QString& id) const;
    /// All episodes at once, one undo step. Fails over the limits.
    Status setEpisodes(const QList<Episode>& episodes, const QString& undoText);
    /// The scenes of the main film ("" ) or of an episode, in order.
    QStringList filmSceneIds(const QString& episodeId) const;

    /// Story Studio text and storyboard (saved in project.json).
    const story::StoryDocument& story() const { return m_manifest.story; }
    /// One undo step; consecutive changes with the same mergeKey >= 0 merge
    /// (typing). Fails when the story breaks a limit.
    Status setStory(const story::StoryDocument& story, const QString& undoText, int mergeKey = -1);

    /// True when there are changes that have not been saved. Undoing back to
    /// the saved state makes the project clean again.
    bool isDirty() const { return m_lastDirty; }

    /// Undo history of everything saved with "Save" (metadata, characters,
    /// scenes).
    /// Asset imports are written immediately and are not part of it.
    QUndoStack* undoStack() const { return m_undo; }

    character::CharacterLibrary& characters() { return *m_characters; }
    const character::CharacterLibrary& characters() const { return *m_characters; }
    scene::SceneLibrary& scenes() { return *m_scenes; }
    const scene::SceneLibrary& scenes() const { return *m_scenes; }

    /// Problems found while opening (e.g. damaged character files that were
    /// skipped). Empty when everything loaded.
    QStringList openWarnings() const { return m_openWarnings; }

    /// Writes characters, scenes and project.json atomically, keeps the previous
    /// manifest as project.json.bak, backs up project.db and clears autosave
    /// data.
    Status save();

    /// Copies the project (including unsaved changes) to a new folder with
    /// a new id and name, and returns the opened copy. The original folder
    /// is left as it was on disk.
    Result<std::unique_ptr<Project>> saveCopyAs(const QString& parentDir, const QString& newName) const;

    // --- Crash recovery -------------------------------------------------
    Status writeAutosave();
    bool hasRecoverableAutosave() const;
    std::optional<QDateTime> autosaveTimestampUtc() const;
    /// Replaces in-memory metadata, characters and scenes with the autosaved version
    /// (marks dirty and clears the undo history).
    Status recoverFromAutosave();
    void discardAutosave();

    ProjectDatabase& database() { return *m_db; }
    AssetManager& assets() { return *m_assets; }
    const AssetManager& assets() const { return *m_assets; }
    const ThumbnailCache& thumbnails() const { return *m_thumbnails; }
    AssetImageCache& assetImages() { return *m_assetImages; }
    AssetModelCache& assetModels() { return *m_assetModels; }
    /// Decoded audio assets (Audio Studio, playback, export).
    audio::AudioCache& sounds() { return *m_sounds; }

signals:
    void dirtyChanged(bool dirty);
    void metadataChanged();
    void storyChanged();
    void saved();

private:
    friend class ProjectMetadataCommand;
    friend class StoryCommand;

    Project(QString root, ProjectManifest manifest, std::unique_ptr<QLockFile> lock,
            std::unique_ptr<ProjectDatabase> db);

    static Result<std::unique_ptr<QLockFile>> acquireLock(const QString& root);
    void updateDirty();
    void applyMetadata(const ProjectMetadata& metadata);
    void pushMetadata(const ProjectMetadata& metadata, const QString& text);
    QString autosaveCharactersPath() const;
    QString autosaveScenesPath() const;

    QString m_root;
    ProjectManifest m_manifest;
    std::unique_ptr<QLockFile> m_lock;
    std::unique_ptr<ProjectDatabase> m_db;
    std::unique_ptr<AssetManager> m_assets;
    std::unique_ptr<ThumbnailCache> m_thumbnails;
    std::unique_ptr<AssetImageCache> m_assetImages;
    std::unique_ptr<AssetModelCache> m_assetModels;
    std::unique_ptr<audio::AudioCache> m_sounds;
    QUndoStack* m_undo = nullptr; // child QObject
    std::unique_ptr<character::CharacterLibrary> m_characters;
    std::unique_ptr<scene::SceneLibrary> m_scenes;
    QStringList m_openWarnings;
    bool m_forcedDirty = false; ///< Set by recovery: unsaved even with an empty undo history
    bool m_lastDirty = false;
};

} // namespace cf
