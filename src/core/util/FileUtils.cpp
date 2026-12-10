#include "core/util/FileUtils.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QSaveFile>

namespace cf::fs {

namespace {

QString native(const QString& path) { return QDir::toNativeSeparators(path); }

Status copyDirImpl(const QString& src, const QString& dst, const QStringList& exclude, bool topLevel)
{
    if (auto st = ensureDir(dst); !st.ok())
        return st;

    const QFileInfoList entries = QDir(src).entryInfoList(
        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);

    for (const QFileInfo& entry : entries) {
        if (topLevel && exclude.contains(entry.fileName(), Qt::CaseInsensitive))
            continue;
        if (entry.isSymLink())
            continue; // never follow links out of the project

        const QString target = QDir(dst).filePath(entry.fileName());
        if (entry.isDir()) {
            if (auto st = copyDirImpl(entry.absoluteFilePath(), target, {}, false); !st.ok())
                return st;
        } else if (!QFile::copy(entry.absoluteFilePath(), target)) {
            return Status::failure(QStringLiteral("Could not copy \"%1\" to \"%2\".")
                                       .arg(native(entry.absoluteFilePath()), native(target)));
        }
    }
    return Status::success();
}

} // namespace

Status ensureDir(const QString& path)
{
    if (path.trimmed().isEmpty())
        return Status::failure(QStringLiteral("Cannot create a folder with an empty path."));

    const QFileInfo info(path);
    if (info.isDir())
        return Status::success();
    if (info.exists())
        return Status::failure(QStringLiteral("\"%1\" exists but is a file, not a folder.").arg(native(path)));
    if (!QDir().mkpath(path)) {
        return Status::failure(QStringLiteral("Could not create folder \"%1\". Check that the drive exists "
                                              "and that you have permission to write there.")
                                   .arg(native(path)));
    }
    return Status::success();
}

Status writeFileAtomic(const QString& path, const QByteArray& data)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return Status::failure(QStringLiteral("Could not open \"%1\" for writing: %2")
                                   .arg(native(path), file.errorString()));
    }
    if (file.write(data) != data.size()) {
        const QString reason = file.errorString();
        file.cancelWriting();
        return Status::failure(QStringLiteral("Could not write \"%1\": %2").arg(native(path), reason));
    }
    if (!file.commit()) {
        return Status::failure(QStringLiteral("Could not finish writing \"%1\": %2")
                                   .arg(native(path), file.errorString()));
    }
    return Status::success();
}

Result<QByteArray> readFile(const QString& path, qint64 maxBytes)
{
    QFile file(path);
    if (!file.exists())
        return Status::failure(QStringLiteral("File not found: \"%1\".").arg(native(path)));
    if (file.size() > maxBytes) {
        return Status::failure(QStringLiteral("\"%1\" is too large (%2; limit %3).")
                                   .arg(native(path), formatBytes(file.size()), formatBytes(maxBytes)));
    }
    if (!file.open(QIODevice::ReadOnly))
        return Status::failure(QStringLiteral("Could not open \"%1\": %2").arg(native(path), file.errorString()));

    QByteArray data = file.readAll();
    if (file.error() != QFileDevice::NoError)
        return Status::failure(QStringLiteral("Could not read \"%1\": %2").arg(native(path), file.errorString()));
    return data;
}

Result<QString> sha256OfFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return Status::failure(QStringLiteral("Could not open \"%1\": %2").arg(native(path), file.errorString()));

    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file))
        return Status::failure(QStringLiteral("Could not read \"%1\": %2").arg(native(path), file.errorString()));
    return QString::fromLatin1(hash.result().toHex());
}

Status copyDirectory(const QString& sourceDir, const QString& targetDir, const QStringList& excludeTopLevel)
{
    if (!QFileInfo(sourceDir).isDir())
        return Status::failure(QStringLiteral("Folder not found: \"%1\".").arg(native(sourceDir)));
    return copyDirImpl(sourceDir, targetDir, excludeTopLevel, true);
}

QString sanitizeFileName(const QString& name)
{
    static const QString forbidden = QStringLiteral("<>:\"/\\|?*");

    QString out;
    out.reserve(name.size());
    for (const QChar c : name) {
        if (c.unicode() < 32 || forbidden.contains(c))
            out += QLatin1Char('_');
        else
            out += c;
    }

    auto stripEnds = [](QString& s) {
        s = s.trimmed();
        while (s.endsWith(QLatin1Char('.')) || s.endsWith(QLatin1Char(' ')))
            s.chop(1);
    };

    stripEnds(out);
    if (out.size() > 100) {
        out.truncate(100);
        stripEnds(out);
    }

    static const QStringList reserved = [] {
        QStringList r{QStringLiteral("CON"), QStringLiteral("PRN"), QStringLiteral("AUX"), QStringLiteral("NUL")};
        for (int i = 1; i <= 9; ++i) {
            r << QStringLiteral("COM%1").arg(i) << QStringLiteral("LPT%1").arg(i);
        }
        return r;
    }();
    if (reserved.contains(out.section(QLatin1Char('.'), 0, 0), Qt::CaseInsensitive))
        out.prepend(QLatin1Char('_'));

    // A name made only of replacement characters carries no meaning.
    bool meaningful = false;
    for (const QChar c : out) {
        if (c != QLatin1Char('_') && !c.isSpace()) {
            meaningful = true;
            break;
        }
    }
    return meaningful ? out : QString();
}

bool isPathInside(const QString& root, const QString& path)
{
    QString r = QDir::cleanPath(QDir(root).absolutePath());
    const QString p = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    if (!r.endsWith(QLatin1Char('/')))
        r += QLatin1Char('/');
    return p.startsWith(r, Qt::CaseInsensitive) && p.size() > r.size();
}

QString formatBytes(qint64 bytes)
{
    return QLocale::system().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat);
}

} // namespace cf::fs
