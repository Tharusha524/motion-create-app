#pragma once

#include "core/speech/Speech.h"
#include "core/speech/VoiceLines.h"

#include <QObject>

#include <memory>

class QComboBox;
class QWidget;

namespace cf {
class AppSettings;
class Project;
namespace audio {
class AudioPlayer;
}
} // namespace cf

namespace cf::ui {

/// The application's voices (text-to-speech), shared by the studios.
/// Follows the voice settings and tells the studios when voices change.
class VoiceService : public QObject {
    Q_OBJECT

public:
    VoiceService(AppSettings& settings, std::unique_ptr<speech::SpeechRegistry> registry, QObject* parent = nullptr);
    ~VoiceService() override;

    /// Windows voices and the voice models of the settings' folder.
    static std::unique_ptr<VoiceService> createDefault(AppSettings& settings, QObject* parent = nullptr);

    speech::SpeechRegistry& registry() { return *m_registry; }
    AppSettings& settings() { return m_settings; }
    QList<speech::Voice> voices() const;
    /// The settings' default voice if it is installed, else the first voice.
    QString defaultVoice() const;
    speech::SpeechOptions options() const;

    /// Who speaks with which voice in the project's story ("" = narrator).
    QMap<QString, QString> voicesFor(const Project& project, const QStringList& speakers = {}) const;

    /// Speaks text and plays it (to try a voice).
    Status preview(const QString& voiceId, const QString& text);
    void stopPreview();

    /// Looks for voices again.
    void refresh();

    /// Speaks the lines with a progress window and puts them in the scenes
    /// (one undo step). Cancelling keeps the lines spoken so far.
    speech::VoiceApplyResult makeVoices(QWidget* parent, Project& project, const QList<speech::VoiceLine>& lines,
                                        const QString& undoText);
    static QString describe(const speech::VoiceApplyResult& result);

signals:
    void voicesChanged();

private:
    void applySettings();

    AppSettings& m_settings;
    std::unique_ptr<speech::SpeechRegistry> m_registry;
    std::unique_ptr<audio::AudioPlayer> m_player;
};

/// "Microsoft Zira (en-US)".
QString voiceLabel(const speech::Voice& voice);
/// Fills a combo with voices (data = voice id). automatic adds a first item
/// with empty data, labelled automatic. Selects selected if present.
void fillVoiceCombo(QComboBox* combo, const QList<speech::Voice>& voices, const QString& selected,
                    const QString& automatic = {});

} // namespace cf::ui
