#pragma once

#include "core/document/DocumentFileStore.h"
#include "core/scene/Scene.h"

#include <QObject>
#include <QStringList>

class QUndoStack;

namespace cf::scene {

/// The scenes of one project. Works like CharacterLibrary: scenes live in
/// memory, are written to scenes/<id>.json on save, and every change is an
/// undo step. Scenes are listed in natural name order ("Scene 2" before
/// "Scene 10").
class SceneLibrary : public QObject {
    Q_OBJECT

public:
    SceneLibrary(QString scenesDir, QUndoStack& undoStack, QObject* parent = nullptr);

    QStringList loadFromDisk();

    const QList<Scene>& scenes() const { return m_scenes; }
    int count() const { return int(m_scenes.size()); }
    const Scene* find(const QString& id) const;
    bool contains(const QString& id) const { return find(id) != nullptr; }
    QString uniqueName(const QString& base) const;

    /// Names of scenes that contain the character / the image asset.
    QStringList scenesUsingCharacter(const QString& characterId) const;
    QStringList scenesUsingAsset(const QString& assetId) const;

    // Undoable edits
    Result<QString> add(const Scene& scene, const QString& undoText = {});
    /// mergeKey >= 0 merges consecutive updates of the same scene.
    Status update(const Scene& scene, const QString& undoText, int mergeKey = -1);
    Status remove(const QString& id);
    Result<QString> duplicate(const QString& id);

    // Persistence
    Status saveToDisk();
    Status writeAllTo(const QString& dir) const;
    QStringList unmanagedFiles() const { return m_store.untrackedFiles(); }
    QByteArray snapshot() const;
    Status restoreSnapshot(const QByteArray& data);

    // Used by undo commands
    void insertRaw(const Scene& scene);
    void removeRaw(const QString& id);
    void replaceRaw(const Scene& scene);

signals:
    void sceneAdded(const QString& id);
    void sceneRemoved(const QString& id);
    void sceneChanged(const QString& id);
    void libraryReset();

private:
    int indexOf(const QString& id) const;
    void sortScenes();
    QList<DocumentFileStore::Document> documents() const;

    DocumentFileStore m_store;
    QUndoStack& m_undo;
    QList<Scene> m_scenes;
};

} // namespace cf::scene
