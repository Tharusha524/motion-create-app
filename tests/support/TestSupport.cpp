#include "support/TestSupport.h"

#include <QDir>
#include <QFile>
#include <QImage>

namespace cf::test {

std::unique_ptr<QTemporaryDir> makeTempDir()
{
    QDir().mkpath(QStringLiteral(CF_TEST_TMP_DIR));
    auto dir = std::make_unique<QTemporaryDir>(QStringLiteral(CF_TEST_TMP_DIR "/cf-XXXXXX"));
    return dir;
}

QString writePng(const QString& dir, const QString& fileName, int width, int height, QColor color)
{
    QImage image(width, height, QImage::Format_ARGB32);
    image.fill(color);
    const QString path = QDir(dir).filePath(fileName);
    image.save(path, "PNG");
    return path;
}

QString writeFile(const QString& dir, const QString& fileName, const QByteArray& bytes)
{
    const QString path = QDir(dir).filePath(fileName);
    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
        file.write(bytes);
    return path;
}

} // namespace cf::test
