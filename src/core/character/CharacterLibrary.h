#pragma once

#include "core/character/Character.h"
#include "core/util/Result.h"

#include <QHash>
#include <QObject>
#include <QStringList>

#include <optional>

class QUndoStack;

namespace cf {
class AssetManager;
}

namespace cf::character {

/// Value of the "format" field in exported .cfchar files.
inline const QString kCharacterExportFormatId = QStringLiteral("cartoonforge-character-export");
inline constexpr int kCharacterExportVersion = 1;
inline const QString kCharacterExportExtension = QStringLiteral("cfchar");

/// The characters of one project.
///
/// Characters live in memory while the project is open and are written to
/// characters/<id>.json on save(). Every change goes through the project's
/// undo stack, so it can be undone and marks the project as modified.
/// Files that cannot be read are skipped (with a warning) and never
/// modified or deleted.
///
/// Threading: main thread only.
class CharacterLibrary : public QObject {
    Q_OBJECT

public:
    CharacterLibrary(QString charactersDir, QUndoStack& undoStack, QObject* parent = nullptr);

    /// Reads all character files. Returns user-facing warnings for files
    /// that were skipped.
    QStringList loadFromDisk();

    QString directory() const { return m_dir; }

    /// All characters sorted by name.
    const QList<Character>& characters() const { return m_characters; }
    int count() const { return int(m_characters.size()); }
    const Character* find(const QString& id) const;
    bool contains(const QString& id) const { return find(id) != nullptr; }

    /// Distinct non-empty categories, sorted.
    QStringList categories() const;
    /// Characters whose name or category contains text (case-insensitive)
    /// and, if category is not empty, that belong to that category.
    QList<Character> search(const QString& text, const QString& category = {}) const;
    /// Names of characters that use the asset in an image layer.
    QStringList charactersUsingAsset(const QString& assetId) const;
    /// A name not used by another character ("Name", "Name 2", ...).
    QString uniqueName(const QString& base) const;

    // --- Undoable edits ---------------------------------------------------
    /// Adds a character (validated). Returns its id.
    Result<QString> add(const Character& character, const QString& undoText = {});
    /// Replaces the stored character with the same id. Consecutive updates
    /// with the same mergeKey (>= 0) on the same character become one undo
    /// step (used for sliders and typing).
    Status update(const Character& character, const QString& undoText, int mergeKey = -1);
    Status remove(const QString& id);
    Result<QString> duplicate(const QString& id);

    // --- Persistence --------------------------------------------------------
    /// Writes changed characters and deletes files of removed characters.
    Status saveToDisk();
    /// Writes every character to dir/<id>.json (used by Save As).
    Status writeAllTo(const QString& dir) const;
    /// Files in the characters folder that are not managed (e.g. damaged).
    QStringList unmanagedFiles() const;

    /// All characters as one JSON document (used by autosave).
    QByteArray snapshot() const;
    /// Replaces the in-memory characters with a snapshot. The files on disk
    /// are unchanged until the next save.
    Status restoreSnapshot(const QByteArray& data);

    // --- Exchange between projects -----------------------------------------
    /// Writes a .cfchar file with the character and its images embedded.
    Status exportCharacter(const QString& id, const QString& filePath, const AssetManager& assets) const;
    /// Imports a .cfchar file. Its images are added to the asset library
    /// (immediately, as all asset imports); the character is added as an
    /// undoable step with a new id. Returns the new id.
    Result<QString> importCharacter(const QString& filePath, AssetManager& assets);

    // --- Used by undo commands (no undo entry) -----------------------------
    void insertRaw(const Character& character);
    void removeRaw(const QString& id);
    void replaceRaw(const Character& character);

signals:
    void characterAdded(const QString& id);
    void characterRemoved(const QString& id);
    void characterChanged(const QString& id);
    /// The whole list changed (load or snapshot restore).
    void libraryReset();

private:
    int indexOf(const QString& id) const;
    void sortCharacters();

    QString m_dir;
    QUndoStack& m_undo;
    QList<Character> m_characters;
    QHash<QString, QByteArray> m_savedBytes; ///< id -> bytes currently on disk
    QHash<QString, QString> m_paths;         ///< id -> file path on disk
};

} // namespace cf::character
