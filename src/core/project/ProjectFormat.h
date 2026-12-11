#pragma once

#include <QString>
#include <QStringList>

/// Names and versions that define the on-disk CartoonForge project format.
/// See docs/PROJECT_FORMAT.md for the full specification.
namespace cf::format {

/// Value of the "format" field in project.json.
inline const QString kFormatId = QStringLiteral("cartoonforge-project");

/// Version of project.json this build writes. Bump it (and add a migration
/// in ProjectManifest.cpp) whenever the manifest layout changes.
inline constexpr int kCurrentFormatVersion = 1;

/// Version of the project.db schema (stored in SQLite PRAGMA user_version).
inline constexpr int kCurrentSchemaVersion = 1;

inline const QString kManifestFile = QStringLiteral("project.json");
inline const QString kManifestBackupFile = QStringLiteral("project.json.bak");
inline const QString kDatabaseFile = QStringLiteral("project.db");
inline const QString kLockFile = QStringLiteral(".cartoonforge.lock");
inline const QString kAutosaveDir = QStringLiteral(".autosave");
inline const QString kBackupDir = QStringLiteral(".backup");
inline const QString kCacheDir = QStringLiteral(".cache");
inline const QString kDatabaseBackupFile = QStringLiteral("project.db.bak");

inline const QString kImportedAssetsDir = QStringLiteral("imported_assets");
inline const QString kCharactersDir = QStringLiteral("characters");
/// Autosaved copy of all characters (inside kAutosaveDir).
inline const QString kAutosaveCharactersFile = QStringLiteral("characters.json");
inline const QString kScenesDir = QStringLiteral("scenes");
/// Autosaved copy of all scenes (inside kAutosaveDir).
inline const QString kAutosaveScenesFile = QStringLiteral("scenes.json");

/// Content folders created inside every project.
inline const QStringList kStandardFolders = {
    kCharactersDir,               kScenesDir,          QStringLiteral("backgrounds"),
    QStringLiteral("animations"), QStringLiteral("audio"),           kImportedAssetsDir,
    QStringLiteral("renders"),
};

} // namespace cf::format
