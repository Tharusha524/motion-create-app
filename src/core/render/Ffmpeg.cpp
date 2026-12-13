#include "core/render/Ffmpeg.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QDateTime>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QProcess>
#include <QRegularExpression>

namespace cf::ffmpeg {

QStringList candidatePaths(const QString& configured)
{
    QStringList paths;
    if (!configured.trimmed().isEmpty())
        paths << configured.trimmed();
    const QString env = qEnvironmentVariable("CF_FFMPEG");
    if (!env.isEmpty())
        paths << env;
    const QString appDir = QCoreApplication::applicationDirPath();
    if (!appDir.isEmpty()) {
        paths << QDir(appDir).filePath(QStringLiteral("ffmpeg/ffmpeg.exe"));
        paths << QDir(appDir).filePath(QStringLiteral("ffmpeg.exe"));
    }
    return paths;
}

QString find(const QString& configured)
{
    for (const QString& p : candidatePaths(configured)) {
        const QFileInfo info(p);
        if (info.isFile() && info.isExecutable())
            return info.absoluteFilePath();
    }
    return {};
}

QStringList encoders(const QString& ffmpegPath)
{
    static QMutex mutex;
    static QHash<QString, QStringList> known;
    const QFileInfo info(ffmpegPath);
    if (!info.isFile())
        return {};
    const QString key = info.absoluteFilePath() + QLatin1Char('|') + QString::number(info.size()) + QLatin1Char('|') +
                        QString::number(info.lastModified().toMSecsSinceEpoch());
    {
        QMutexLocker lock(&mutex);
        if (auto it = known.constFind(key); it != known.constEnd())
            return *it;
    }
    QStringList names;
    auto out = run(ffmpegPath, {QStringLiteral("-hide_banner"), QStringLiteral("-encoders")}, nullptr, 20000);
    if (out.ok()) {
        // Lines like " V....D h264_mf   H264 via MediaFoundation".
        static const QRegularExpression line(QStringLiteral("^\\s*[VAS][A-Z.]{5}\\s+(\\S+)"));
        for (const QString& l : QString::fromUtf8(out.value()).split(QLatin1Char('\n'))) {
            const auto m = line.match(l);
            if (m.hasMatch() && m.captured(1) != QLatin1String("="))
                names << m.captured(1);
        }
    }
    QMutexLocker lock(&mutex);
    known.insert(key, names);
    return names;
}

QString tail(const QByteArray& log, int lines)
{
    QStringList all = QString::fromUtf8(log).split(QRegularExpression(QStringLiteral("[\r\n]+")), Qt::SkipEmptyParts);
    while (all.size() > lines)
        all.removeFirst();
    return all.join(QLatin1Char('\n')).trimmed();
}

Result<QByteArray> run(const QString& ffmpegPath, const QStringList& args, const std::atomic_bool* cancel,
                       int timeoutMs)
{
    if (ffmpegPath.isEmpty())
        return Status::failure(QStringLiteral("FFmpeg was not found. Set its location in Settings."));
    QProcess p;
    p.setProgram(ffmpegPath);
    p.setArguments(args);
    p.start();
    if (!p.waitForStarted(10000))
        return Status::failure(QStringLiteral("FFmpeg could not be started: %1").arg(p.errorString()));
    p.closeWriteChannel();
    QByteArray out;
    QByteArray err;
    QElapsedTimer clock;
    clock.start();
    while (p.state() != QProcess::NotRunning) {
        p.waitForReadyRead(100);
        out += p.readAllStandardOutput();
        err += p.readAllStandardError();
        if ((cancel && *cancel) || clock.elapsed() > timeoutMs) {
            p.kill();
            p.waitForFinished(5000);
            return Status::failure(cancel && *cancel ? QStringLiteral("Cancelled.")
                                                     : QStringLiteral("FFmpeg took too long and was stopped."));
        }
    }
    out += p.readAllStandardOutput();
    err += p.readAllStandardError();
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        const QString detail = tail(err);
        return Status::failure(QStringLiteral("FFmpeg failed (exit code %1)%2")
                                   .arg(p.exitCode())
                                   .arg(detail.isEmpty() ? QStringLiteral(".") : QStringLiteral(":\n") + detail));
    }
    return out;
}

Result<QString> version(const QString& ffmpegPath)
{
    auto out = run(ffmpegPath, {QStringLiteral("-hide_banner"), QStringLiteral("-version")}, nullptr, 15000);
    if (!out.ok())
        return out.status();
    const QString first = QString::fromUtf8(out.value()).section(QLatin1Char('\n'), 0, 0).trimmed();
    if (!first.startsWith(QStringLiteral("ffmpeg version")))
        return Status::failure(QStringLiteral("This program does not look like FFmpeg."));
    return first;
}

} // namespace cf::ffmpeg
