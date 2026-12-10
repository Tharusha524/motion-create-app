#pragma once

#include <QLoggingCategory>
#include <QString>

Q_DECLARE_LOGGING_CATEGORY(lcProject)
Q_DECLARE_LOGGING_CATEGORY(lcAssets)
Q_DECLARE_LOGGING_CATEGORY(lcSettings)
Q_DECLARE_LOGGING_CATEGORY(lcUi)

namespace cf::logging {

/// Installs a message handler that appends every Qt log message to
/// <logDir>/cartoonforge.log (rotated at 2 MB) and still forwards it to the
/// debugger output. Returns the log file path, or an empty string on failure.
QString installFileLogger(const QString& logDir);

} // namespace cf::logging
