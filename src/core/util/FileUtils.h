#pragma once

#include "core/util/Result.h"

#include <QByteArray>
#include <QString>
#include <QStringList>

/// Small, well-tested file system helpers used by the project and asset code.
namespace cf::fs {

/// Creates the folder (and parents) if it does not exist.
Status ensureDir(const QString& path);

/// Writes data via a temporary file and an atomic rename, so a crash never
/// leaves a half-written file behind.
Status writeFileAtomic(const QString& path, const QByteArray& data);

/// Reads a whole file, refusing files larger than maxBytes.
Result<QByteArray> readFile(const QString& path, qint64 maxBytes = 64ll * 1024 * 1024);

/// Streams the file through SHA-256 and returns the lowercase hex digest.
Result<QString> sha256OfFile(const QString& path);

/// Recursively copies sourceDir into targetDir. Top-level entries whose names
/// are in excludeTopLevel are skipped. Symbolic links are not followed.
Status copyDirectory(const QString& sourceDir, const QString& targetDir,
                     const QStringList& excludeTopLevel = {});

/// Converts arbitrary text into a safe Windows file/folder name.
/// Returns an empty string if nothing usable remains.
QString sanitizeFileName(const QString& name);

/// True if path is strictly inside root (after resolving "." and "..").
bool isPathInside(const QString& root, const QString& path);

/// Human-readable size such as "3.4 MB".
QString formatBytes(qint64 bytes);

} // namespace cf::fs
