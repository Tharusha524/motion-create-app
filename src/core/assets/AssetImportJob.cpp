#include "core/assets/AssetImportJob.h"

#include "core/assets/AssetManager.h"

#include <QFileInfo>
#include <QPointer>
#include <QThread>

namespace cf {

AssetImportJob::AssetImportJob(AssetManager& assets, QString projectRoot, QStringList files, QObject* parent)
    : QObject(parent)
    , m_assets(assets)
    , m_root(std::move(projectRoot))
    , m_files(std::move(files))
{
}

AssetImportJob::~AssetImportJob()
{
    m_cancel = true;
    if (m_thread) {
        m_thread->wait();
        m_thread.reset();
    }
}

void AssetImportJob::start()
{
    if (m_running || m_thread)
        return;
    m_running = true;
    m_cancel = false;
    m_thread.reset(QThread::create([this] { runWorker(); }));
    m_thread->setObjectName(QStringLiteral("AssetImport"));
    m_thread->start(QThread::LowPriority);
}

void AssetImportJob::cancel() { m_cancel = true; }

void AssetImportJob::runWorker()
{
    // Runs on the worker thread: only file work and queued calls back to the
    // job's own (main) thread. Queued calls are dropped if the job is deleted.
    qint64 totalBytes = 0;
    for (const QString& f : m_files)
        totalBytes += std::max<qint64>(QFileInfo(f).size(), 0);
    totalBytes = std::max<qint64>(totalBytes, 1);

    qint64 doneBefore = 0;
    int lastPercent = -1;
    for (int i = 0; i < m_files.size(); ++i) {
        if (m_cancel)
            break;
        const QString path = m_files.at(i);
        const QString name = QFileInfo(path).fileName();
        auto report = [&](qint64 bytesInFile) {
            const int percent = int(std::min<qint64>(100, (doneBefore + bytesInFile) * 100 / totalBytes));
            if (percent == lastPercent)
                return;
            lastPercent = percent;
            QMetaObject::invokeMethod(this, [this, i, name, percent] { emit progress(i, name, percent); },
                                      Qt::QueuedConnection);
        };
        report(0);
        auto prepared = AssetManager::prepareImport(m_root, path, &m_cancel, report);
        doneBefore += std::max<qint64>(QFileInfo(path).size(), 0);
        if (prepared.ok()) {
            const PreparedImport p = prepared.value();
            QMetaObject::invokeMethod(this, [this, i, p] { commitPrepared(i, p); }, Qt::QueuedConnection);
        } else if (!m_cancel) {
            const QString error = prepared.error();
            QMetaObject::invokeMethod(this, [this, error] { m_summary.errors << error; }, Qt::QueuedConnection);
        }
    }
    QMetaObject::invokeMethod(this, [this] { finish(); }, Qt::QueuedConnection);
}

void AssetImportJob::commitPrepared(int index, const PreparedImport& prepared)
{
    Q_UNUSED(index);
    auto result = m_assets.commitImport(prepared);
    if (result.ok()) {
        m_summary.results << result.value();
        emit fileImported(result.value());
    } else {
        m_summary.errors << QStringLiteral("%1: %2").arg(QFileInfo(prepared.sourcePath).fileName(), result.error());
    }
}

void AssetImportJob::finish()
{
    if (m_thread) {
        m_thread->wait();
        m_thread.reset();
    }
    m_running = false;
    m_summary.cancelled = m_cancel.load();
    emit finished(m_summary);
}

} // namespace cf
