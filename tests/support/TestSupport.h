#pragma once

#include <QByteArray>
#include <QColor>
#include <QString>
#include <QTemporaryDir>

#include <memory>

namespace cf::test {

/// A temporary folder inside the build tree (not %TEMP%, which may be on a
/// nearly full system drive). Removed automatically.
std::unique_ptr<QTemporaryDir> makeTempDir();

/// Writes a PNG of the given size and colour; returns its path.
QString writePng(const QString& dir, const QString& fileName, int width, int height, QColor color);

/// Writes arbitrary bytes to dir/fileName; returns the path.
QString writeFile(const QString& dir, const QString& fileName, const QByteArray& bytes);

} // namespace cf::test
