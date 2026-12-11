#pragma once

#include "core/speech/Speech.h"

namespace cf::speech {

/// The voices that come with Windows, through SAPI 5: the classic
/// "Desktop" voices and the newer OneCore voices (Settings → Time &
/// language → Speech adds more). Nothing to download or ship.
class WindowsVoices final : public SpeechEngine {
public:
    WindowsVoices();
    ~WindowsVoices() override;

    QString id() const override { return QStringLiteral("windows"); }
    QString name() const override { return QStringLiteral("Windows voices"); }
    QString unavailableReason() const override;
    void refresh() override;
    QList<Voice> voices() const override;
    Result<Speech> speak(const Voice& voice, const QString& text, const SpeechOptions& options,
                         const std::atomic_bool* cancel) override;

private:
    QList<Voice> m_voices;
    void list();
};

/// SAPI's rate (-10..10, where 10 is about three times as fast) for a speed.
int sapiRate(double speed);

} // namespace cf::speech
