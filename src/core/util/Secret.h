#pragma once

#include "core/util/Result.h"

#include <QByteArray>
#include <QString>

/// Secrets kept on this computer only (TD-053): an API key is stored
/// encrypted for the current Windows user (DPAPI), so the settings file
/// alone does not reveal it and it cannot be read by another user or on
/// another computer.
namespace cf::secret {

/// The text, encrypted for the current user, as base64 ("" for "").
Result<QString> protect(const QString& text);
/// The text back from protect(); fails when it was made by another user
/// or on another computer, or is damaged.
Result<QString> unprotect(const QString& stored);

} // namespace cf::secret
