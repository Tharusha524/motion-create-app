#pragma once

#include <QByteArray>
#include <QColor>
#include <QString>
#include <QTemporaryDir>

#include <memory>

/// Speed limits are checked only in optimized builds: a debug build is
/// many times slower, so there the time is measured but not judged.
/// Use like EXPECT_LT (a message can be streamed in).
#ifdef NDEBUG
#define CF_EXPECT_FASTER_THAN(ms, limit) EXPECT_LT(ms, limit)
#else
#define CF_EXPECT_FASTER_THAN(ms, limit) \
    switch (0)                          \
    case 0:                             \
    default:                            \
        if (::testing::internal::AlwaysTrue()) { \
            (void)(ms);                 \
        } else                          \
            EXPECT_LT(ms, limit)
#endif

namespace cf::test {

/// A temporary folder inside the build tree (not %TEMP%, which may be on a
/// nearly full system drive). Removed automatically.
std::unique_ptr<QTemporaryDir> makeTempDir();

/// Writes a PNG of the given size and colour; returns its path.
QString writePng(const QString& dir, const QString& fileName, int width, int height, QColor color);

/// Writes arbitrary bytes to dir/fileName; returns the path.
QString writeFile(const QString& dir, const QString& fileName, const QByteArray& bytes);

} // namespace cf::test
