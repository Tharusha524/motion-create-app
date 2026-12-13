#include "core/util/Secret.h"

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <dpapi.h>
#endif

namespace cf::secret {

namespace {
// Ties the encrypted text to this use, so another program's DPAPI blob
// cannot be passed off as the key.
const char kEntropy[] = "CartoonForge Studio online key";
} // namespace

Result<QString> protect(const QString& text)
{
    if (text.isEmpty())
        return QString();
#ifdef _WIN32
    QByteArray plain = text.toUtf8();
    DATA_BLOB in{DWORD(plain.size()), reinterpret_cast<BYTE*>(plain.data())};
    DATA_BLOB entropy{DWORD(sizeof(kEntropy) - 1), reinterpret_cast<BYTE*>(const_cast<char*>(kEntropy))};
    DATA_BLOB out{};
    const BOOL ok = CryptProtectData(&in, L"CartoonForge", &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out);
    plain.fill('\0');
    if (!ok)
        return Status::failure(QStringLiteral("The key could not be stored safely (error %1).").arg(GetLastError()));
    const QByteArray sealed(reinterpret_cast<const char*>(out.pbData), int(out.cbData));
    LocalFree(out.pbData);
    return QString::fromLatin1(sealed.toBase64());
#else
    return Status::failure(QStringLiteral("Storing keys safely is not supported on this system."));
#endif
}

Result<QString> unprotect(const QString& stored)
{
    if (stored.isEmpty())
        return QString();
#ifdef _WIN32
    QByteArray sealed = QByteArray::fromBase64(stored.toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    if (sealed.isEmpty())
        return Status::failure(QStringLiteral("The stored key is damaged. Enter it again in Settings."));
    DATA_BLOB in{DWORD(sealed.size()), reinterpret_cast<BYTE*>(sealed.data())};
    DATA_BLOB entropy{DWORD(sizeof(kEntropy) - 1), reinterpret_cast<BYTE*>(const_cast<char*>(kEntropy))};
    DATA_BLOB out{};
    if (!CryptUnprotectData(&in, nullptr, &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out))
        return Status::failure(QStringLiteral("The stored key cannot be read here (another Windows user or "
                                              "computer). Enter it again in Settings."));
    QByteArray plain(reinterpret_cast<const char*>(out.pbData), int(out.cbData));
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    const QString text = QString::fromUtf8(plain);
    plain.fill('\0');
    return text;
#else
    return Status::failure(QStringLiteral("Storing keys safely is not supported on this system."));
#endif
}

} // namespace cf::secret
