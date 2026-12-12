#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>

#include <optional>

namespace cf {

/// Broad type of an imported file. Determines its folder inside
/// imported_assets/ and how it can be previewed.
enum class AssetCategory {
    Image,  ///< Raster image (PNG, JPEG, BMP, GIF)
    Vector, ///< SVG
    Audio,  ///< WAV, MP3, OGG, FLAC
    Video,  ///< MP4, MOV, WEBM, MKV
    Model,  ///< 3D model: glTF 2.0, kept as one .glb (Phase 8, TD-033)
};

QString toString(AssetCategory category);           ///< Stable id stored in the database.
QString displayName(AssetCategory category);        ///< Text shown in the UI.
std::optional<AssetCategory> categoryFromString(const QString& id);
QList<AssetCategory> allAssetCategories();

/// One row of the project's asset table.
struct AssetRecord {
    QString id;           ///< UUID without braces
    QString name;         ///< Display name (defaults to the original base name)
    AssetCategory category = AssetCategory::Image;
    QString relativePath; ///< Path inside the project, forward slashes
    QString sha256;       ///< Content hash used for duplicate detection
    qint64 sizeBytes = 0;
    QString sourcePath;   ///< Where the file was imported from (local only)
    QDateTime importedUtc;
    bool favorite = false;
    QStringList tags;
};

/// Filter for AssetManager::list(). Empty fields match everything.
struct AssetFilter {
    QString text; ///< Matches name or tags, case-insensitive
    std::optional<AssetCategory> category;
    bool favoritesOnly = false;
};

struct ImportResult {
    AssetRecord record;
    bool duplicate = false;           ///< Identical content was already in the library
    bool restoredMissingFile = false; ///< The duplicate's file was missing and was restored
};

} // namespace cf
