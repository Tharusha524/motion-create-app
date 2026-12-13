#pragma once

#include "core/render/ExportJob.h"

namespace cf {
class Project;
}

namespace cf::render {

/// Copies what an export needs from the open project (on the main thread).
///
/// Sounds are decoded now if they are not in the project's audio cache yet.
/// Anything that cannot be found (a deleted character, a missing image or
/// sound file) is listed in warnings; the export still runs and draws
/// placeholders or silence for it.
ExportInput makeExportInput(Project& project, const QStringList& sceneIds, const QString& ffmpegPath,
                            QStringList* warnings = nullptr);

/// Default output path inside the project's renders folder, e.g.
/// <project>/renders/My Film.mp4 (a free name is chosen if it exists or is
/// one of taken, such as the outputs of exports waiting in the queue).
QString defaultOutputPath(const Project& project, const QString& baseName, ExportFormat format,
                          const QStringList& taken = {});

/// Where the log of an export is written: <project>/renders/logs/<time> <name>.log
QString logPathFor(const Project& project, const QString& baseName);

} // namespace cf::render
