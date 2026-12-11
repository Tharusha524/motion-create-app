#include "core/speech/WindowsVoices.h"

#include <algorithm>
#include <cmath>

#ifdef Q_OS_WIN
#include <windows.h>
#include <sapi.h>
#include <wrl/client.h>
#endif

namespace cf::speech {

int sapiRate(double speed)
{
    if (!std::isfinite(speed) || speed <= 0)
        return 0;
    return std::clamp(int(std::lround(10.0 * std::log(speed) / std::log(3.0))), -10, 10);
}

#ifdef Q_OS_WIN

namespace {

using Microsoft::WRL::ComPtr;

const wchar_t* const kCategories[] = {
    L"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech_OneCore\\Voices",
    L"HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech\\Voices",
};

/// COM for the calling thread. A thread that already uses COM in another
/// mode (the UI thread) is fine as it is.
class ComScope {
public:
    ComScope() : m_hr(CoInitializeEx(nullptr, COINIT_MULTITHREADED)) {}
    ~ComScope()
    {
        if (SUCCEEDED(m_hr))
            CoUninitialize();
    }
    bool usable() const { return SUCCEEDED(m_hr) || m_hr == RPC_E_CHANGED_MODE; }

private:
    HRESULT m_hr;
};

QString takeString(wchar_t* s)
{
    if (!s)
        return {};
    QString out = QString::fromWCharArray(s);
    CoTaskMemFree(s);
    return out;
}

QString attribute(ISpDataKey* attrs, const wchar_t* name)
{
    wchar_t* value = nullptr;
    if (!attrs || FAILED(attrs->GetStringValue(name, &value)))
        return {};
    return takeString(value);
}

/// "409;9" → "en-US".
QString languageTag(const QString& lcids)
{
    bool ok = false;
    const LCID lcid = LCID(lcids.section(QLatin1Char(';'), 0, 0).trimmed().toUInt(&ok, 16));
    if (!ok)
        return {};
    wchar_t name[LOCALE_NAME_MAX_LENGTH] = {};
    if (LCIDToLocaleName(lcid, name, LOCALE_NAME_MAX_LENGTH, 0) == 0)
        return {};
    return QString::fromWCharArray(name);
}

QString hrText(HRESULT hr) { return QStringLiteral("0x%1").arg(quint32(hr), 8, 16, QLatin1Char('0')); }

} // namespace

WindowsVoices::WindowsVoices() { list(); }
WindowsVoices::~WindowsVoices() = default;

QString WindowsVoices::unavailableReason() const
{
    return m_voices.isEmpty() ? QStringLiteral("No Windows voices are installed. Add some in Windows Settings → "
                                               "Time & language → Speech.")
                              : QString();
}

void WindowsVoices::refresh() { list(); }

QList<Voice> WindowsVoices::voices() const { return m_voices; }

void WindowsVoices::list()
{
    m_voices.clear();
    ComScope com;
    if (!com.usable())
        return;
    QStringList names;
    for (const wchar_t* category : kCategories) {
        ComPtr<ISpObjectTokenCategory> cat;
        if (FAILED(CoCreateInstance(CLSID_SpObjectTokenCategory, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&cat))) ||
            FAILED(cat->SetId(category, FALSE)))
            continue;
        ComPtr<IEnumSpObjectTokens> tokens;
        if (FAILED(cat->EnumTokens(nullptr, nullptr, &tokens)) || !tokens)
            continue;
        ULONG count = 0;
        tokens->GetCount(&count);
        for (ULONG i = 0; i < count; ++i) {
            ComPtr<ISpObjectToken> token;
            if (FAILED(tokens->Item(i, &token)))
                continue;
            wchar_t* idText = nullptr;
            if (FAILED(token->GetId(&idText)))
                continue;
            const QString key = takeString(idText);
            ComPtr<ISpDataKey> attrs;
            token->OpenKey(L"Attributes", &attrs);
            Voice v;
            v.id = QStringLiteral("windows:") + key;
            v.name = attribute(attrs.Get(), L"Name");
            if (v.name.isEmpty()) {
                wchar_t* desc = nullptr;
                if (SUCCEEDED(token->GetStringValue(nullptr, &desc)))
                    v.name = takeString(desc);
            }
            if (v.name.isEmpty())
                v.name = key.section(QLatin1Char('\\'), -1);
            if (names.contains(v.name))
                continue; // the same voice listed in both places
            names << v.name;
            v.language = languageTag(attribute(attrs.Get(), L"Language"));
            v.gender = attribute(attrs.Get(), L"Gender");
            v.engine = id();
            v.engineName = name();
            v.licence = QStringLiteral("Part of Windows");
            v.version = attribute(attrs.Get(), L"Version");
            v.memoryBytes = 40LL * 1024 * 1024;
            v.location = key;
            m_voices << v;
        }
    }
}

Result<Speech> WindowsVoices::speak(const Voice& voice, const QString& text, const SpeechOptions& options,
                                    const std::atomic_bool* cancel)
{
    using R = Result<Speech>;
    ComScope com;
    if (!com.usable())
        return R::failure(QStringLiteral("Windows speech could not start."));
    const QString key = voice.location;
    ComPtr<ISpObjectToken> token;
    HRESULT hr = CoCreateInstance(CLSID_SpObjectToken, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&token));
    if (SUCCEEDED(hr))
        hr = token->SetId(nullptr, reinterpret_cast<const wchar_t*>(key.utf16()), FALSE);
    if (FAILED(hr))
        return R::failure(QStringLiteral("The voice \"%1\" is no longer installed.").arg(voice.name));
    ComPtr<ISpVoice> sp;
    hr = CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&sp));
    if (SUCCEEDED(hr))
        hr = sp->SetVoice(token.Get());
    if (FAILED(hr))
        return R::failure(QStringLiteral("The voice \"%1\" could not start (%2).").arg(voice.name, hrText(hr)));
    sp->SetRate(sapiRate(options.speed));

    constexpr int kRate = 22050;
    ComPtr<IStream> memory;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &memory)))
        return R::failure(QStringLiteral("Out of memory."));
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 1;
    format.nSamplesPerSec = kRate;
    format.wBitsPerSample = 16;
    format.nBlockAlign = 2;
    format.nAvgBytesPerSec = kRate * 2;
    ComPtr<ISpStream> stream;
    hr = CoCreateInstance(CLSID_SpStream, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&stream));
    if (SUCCEEDED(hr))
        hr = stream->SetBaseStream(memory.Get(), SPDFID_WaveFormatEx, &format);
    if (SUCCEEDED(hr))
        hr = sp->SetOutput(stream.Get(), TRUE);
    if (FAILED(hr))
        return R::failure(QStringLiteral("Windows speech could not start (%1).").arg(hrText(hr)));

    hr = sp->Speak(reinterpret_cast<const wchar_t*>(text.utf16()), SPF_ASYNC | SPF_IS_NOT_XML | SPF_PURGEBEFORESPEAK,
                   nullptr);
    if (FAILED(hr))
        return R::failure(QStringLiteral("The voice \"%1\" could not speak (%2).").arg(voice.name, hrText(hr)));
    while (sp->WaitUntilDone(100) == S_FALSE) {
        if (cancel && cancel->load()) {
            sp->Speak(nullptr, SPF_PURGEBEFORESPEAK, nullptr);
            return R::failure(QStringLiteral("Cancelled."));
        }
    }
    sp->SetOutput(nullptr, FALSE);
    stream->Close();

    STATSTG stat{};
    HGLOBAL global = nullptr;
    if (FAILED(memory->Stat(&stat, STATFLAG_NONAME)) || FAILED(GetHGlobalFromStream(memory.Get(), &global)))
        return R::failure(QStringLiteral("The voice made no sound."));
    const auto bytes = size_t(stat.cbSize.QuadPart);
    const auto* data = static_cast<const qint16*>(GlobalLock(global));
    if (!data)
        return R::failure(QStringLiteral("The voice made no sound."));
    Speech s;
    s.sampleRate = kRate;
    s.samples.resize(bytes / 2);
    for (size_t i = 0; i < s.samples.size(); ++i)
        s.samples[i] = float(data[i]) / 32768.0f;
    GlobalUnlock(global);
    return s;
}

#else

WindowsVoices::WindowsVoices() = default;
WindowsVoices::~WindowsVoices() = default;
QString WindowsVoices::unavailableReason() const { return QStringLiteral("Windows voices need Windows."); }
void WindowsVoices::refresh() {}
QList<Voice> WindowsVoices::voices() const { return {}; }
void WindowsVoices::list() {}
Result<Speech> WindowsVoices::speak(const Voice&, const QString&, const SpeechOptions&, const std::atomic_bool*)
{
    return Result<Speech>::failure(unavailableReason());
}

#endif

} // namespace cf::speech
