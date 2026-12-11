#pragma once

#include <QDialog>

class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;

namespace cf::ui {

class VoiceService;

/// Asks for a line and a voice to speak it with, and lets the user listen
/// first (Audio Studio → Speak).
class SpeakDialog : public QDialog {
    Q_OBJECT

public:
    SpeakDialog(VoiceService& voices, const QString& text, const QString& voiceId, QWidget* parent = nullptr);

    QString text() const;
    QString voiceId() const;

private:
    void listen();
    void updateOk();

    VoiceService& m_voices;
    QPlainTextEdit* m_text = nullptr;
    QComboBox* m_voice = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_ok = nullptr;
};

} // namespace cf::ui
