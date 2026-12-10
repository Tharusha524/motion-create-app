#include "core/util/Logging.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QTextStream>

Q_LOGGING_CATEGORY(lcProject, "cf.project")
Q_LOGGING_CATEGORY(lcAssets, "cf.assets")
Q_LOGGING_CATEGORY(lcSettings, "cf.settings")
Q_LOGGING_CATEGORY(lcUi, "cf.ui")

namespace cf::logging {

namespace {

constexpr qint64 kMaxLogBytes = 2 * 1024 * 1024;

QMutex g_mutex;
QFile* g_file = nullptr;
QtMessageHandler g_previous = nullptr;

const char* levelName(QtMsgType type)
{
    switch (type) {
    case QtDebugMsg: return "DEBUG";
    case QtInfoMsg: return "INFO ";
    case QtWarningMsg: return "WARN ";
    case QtCriticalMsg: return "ERROR";
    case QtFatalMsg: return "FATAL";
    }
    return "?????";
}

void handler(QtMsgType type, const QMessageLogContext& context, const QString& message)
{
    {
        QMutexLocker lock(&g_mutex);
        if (g_file && g_file->isOpen()) {
            QTextStream out(g_file);
            out << QDateTime::currentDateTime().toString(Qt::ISODateWithMs) << ' ' << levelName(type) << ' '
                << (context.category ? context.category : "default") << ": " << message << '\n';
            out.flush();
        }
    }
    if (g_previous)
        g_previous(type, context, message);
}

} // namespace

QString installFileLogger(const QString& logDir)
{
    if (!QDir().mkpath(logDir))
        return {};

    const QString path = QDir(logDir).filePath(QStringLiteral("cartoonforge.log"));
    if (QFileInfo::exists(path) && QFileInfo(path).size() > kMaxLogBytes) {
        const QString old = path + QStringLiteral(".1");
        QFile::remove(old);
        QFile::rename(path, old);
    }

    QMutexLocker lock(&g_mutex);
    auto* file = new QFile(path);
    if (!file->open(QIODevice::Append | QIODevice::Text)) {
        delete file;
        return {};
    }
    g_file = file; // intentionally lives for the whole process
    g_previous = qInstallMessageHandler(handler);
    return path;
}

} // namespace cf::logging
