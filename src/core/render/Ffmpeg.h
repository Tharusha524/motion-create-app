#pragma once

#include "core/util/Result.h"

#include <QString>
#include <QStringList>

#include <atomic>

/// FFmpeg is used as a separate program (ffmpeg.exe), never linked, so the
/// application stays independent of its licence options and a broken or
/// missing FFmpeg only affects export (TD-019).
namespace cf::ffmpeg {

/// Where ffmpeg.exe is looked for, in order: the configured path, the
/// CF_FFMPEG environment variable, <app>/ffmpeg/ffmpeg.exe, <app>/ffmpeg.exe.
QStringList candidatePaths(const QString& configured = {});

/// First candidate that exists, or empty.
QString find(const QString& configured = {});

/// "ffmpeg version …" line of the program, or an error.
Result<QString> version(const QString& ffmpegPath);

/// Runs ffmpeg with args and returns its standard output. Fails with the
/// last lines of its error output when it exits with an error.
Result<QByteArray> run(const QString& ffmpegPath, const QStringList& args, const std::atomic_bool* cancel = nullptr,
                       int timeoutMs = 10 * 60 * 1000);

/// The names of the encoders a program has ("h264_mf", "aac" …), read
/// once per program file and kept (empty when it cannot be run).
QStringList encoders(const QString& ffmpegPath);

/// Last non-empty lines of a log (for error messages).
QString tail(const QByteArray& log, int lines = 4);

} // namespace cf::ffmpeg
