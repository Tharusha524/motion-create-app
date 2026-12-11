#include "ui/dialogs/SpeakDialog.h"

#include "core/speech/Speech.h"
#include "ui/Icons.h"
#include "ui/audio/VoiceService.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace cf::ui {

SpeakDialog::SpeakDialog(VoiceService& voices, const QString& text, const QString& voiceId, QWidget* parent)
    : QDialog(parent), m_voices(voices)
{
    setObjectName(QStringLiteral("SpeakDialog"));
    setWindowTitle(tr("Speak a Line"));
    resize(480, 260);
    auto* l = new QVBoxLayout(this);
    auto* form = new QFormLayout;
    l->addLayout(form);

    m_text = new QPlainTextEdit(text, this);
    m_text->setObjectName(QStringLiteral("SpeakText"));
    m_text->setPlaceholderText(tr("What should be said?"));
    m_text->setTabChangesFocus(true);
    connect(m_text, &QPlainTextEdit::textChanged, this, &SpeakDialog::updateOk);
    form->addRow(tr("Line"), m_text);

    auto* voiceRow = new QHBoxLayout;
    m_voice = new QComboBox(this);
    m_voice->setObjectName(QStringLiteral("SpeakVoice"));
    fillVoiceCombo(m_voice, voices.voices(), voiceId.isEmpty() ? voices.defaultVoice() : voiceId);
    auto* listenButton = new QPushButton(loadIcon(QStringLiteral("audio")), tr("Listen"), this);
    listenButton->setObjectName(QStringLiteral("SpeakListen"));
    connect(listenButton, &QPushButton::clicked, this, &SpeakDialog::listen);
    voiceRow->addWidget(m_voice, 1);
    voiceRow->addWidget(listenButton);
    form->addRow(tr("Voice"), voiceRow);

    m_status = new QLabel(tr("Brackets are not spoken: \"(whispers) Over here!\" says \"Over here!\"."), this);
    m_status->setObjectName(QStringLiteral("Muted"));
    m_status->setWordWrap(true);
    l->addWidget(m_status);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    m_ok->setText(tr("Speak"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    l->addWidget(buttons);
    connect(this, &QDialog::finished, &m_voices, &VoiceService::stopPreview);
    updateOk();
}

QString SpeakDialog::text() const { return m_text->toPlainText().trimmed(); }

QString SpeakDialog::voiceId() const { return m_voice->currentData().toString(); }

void SpeakDialog::listen()
{
    if (auto st = m_voices.preview(voiceId(), text()); !st.ok())
        m_status->setText(st.error());
}

void SpeakDialog::updateOk()
{
    const QString clean = speech::cleanSpeechText(text());
    m_ok->setEnabled(!clean.isEmpty() && clean.size() <= speech::kMaxSpeechText && m_voice->count() > 0);
}

} // namespace cf::ui
