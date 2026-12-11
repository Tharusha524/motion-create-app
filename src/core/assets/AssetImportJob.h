#pragma once

#include "core/assets/AssetRecord.h"

#include <QList>
#include <QObject>
#include <QStringList>

#include <atomic>
#include <memory>

class QThread;

namespace cf {

class AssetManager;
struct PreparedImport;

struct AssetImportSummary {
    QList<ImportResult> results; ///< Imported or duplicate files, in order
    QStringList errors;          ///< One message per file that failed
    bool cancelled = false;
};

/// Imports files without blocking the window.
///
/// A single worker thread copies and hashes each file into the project's
/// staging folder (AssetManager::prepareImport). Each finished file is then
/// registered on the main thread (commitImport), so the database is only
/// used from the main thread and assets appear one by one.
///
/// Destroying the job cancels it and waits for the worker to stop.
class AssetImportJob : public QObject {
    Q_OBJECT

public:
    AssetImportJob(AssetManager& assets, QString projectRoot, QStringList files, QObject* parent = nullptr);
    ~AssetImportJob() override;

    void start();
    /// Stops after the current chunk; files already registered stay.
    void cancel();
    bool isRunning() const { return m_running; }
    int fileCount() const { return int(m_files.size()); }

signals:
    /// percent is 0..100 over all bytes of all files.
    void progress(int fileIndex, const QString& fileName, int percent);
    void fileImported(const cf::ImportResult& result);
    void finished(const cf::AssetImportSummary& summary);

private:
    void runWorker();
    void commitPrepared(int index, const PreparedImport& prepared);
    void finish();

    AssetManager& m_assets;
    QString m_root;
    QStringList m_files;
    std::unique_ptr<QThread> m_thread;
    std::atomic_bool m_cancel{false};
    bool m_running = false;
    AssetImportSummary m_summary;
};

} // namespace cf
