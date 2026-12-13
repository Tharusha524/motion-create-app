#include "ui/online/OnlineAiPanel.h"

#include "core/settings/AppSettings.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace cf::ui {

OnlineAiPanel::OnlineAiPanel(AppSettings& settings, QWidget* parent)
    : QGroupBox(tr("Online AI (Gemini)"), parent)
    , m_settings(settings)
{
    setObjectName(QStringLiteral("OnlineAiPanel"));
    auto* l = new QVBoxLayout(this);
    auto* about = new QLabel(
        tr("Optional. Google's Gemini can draw backgrounds, things and character pictures in seconds, and suggest "
           "motions for verbs the app does not know. It <b>needs the internet</b>, <b>may cost money</b> on your "
           "Google account, and <b>sends the words of each request to Google</b> (Google's terms "
           "apply; pictures carry Google's invisible SynthID mark). Nothing is sent unless it is turned on and you "
           "ask for it. Get a key at %1.")
            .arg(online::kKeyPage),
        this);
    about->setWordWrap(true);
    about->setTextInteractionFlags(Qt::TextSelectableByMouse);
    l->addWidget(about);

    m_enabled = new QCheckBox(tr("Use Gemini online"), this);
    m_enabled->setObjectName(QStringLiteral("GeminiEnabled"));
    connect(m_enabled, &QCheckBox::toggled, this, [this](bool on) {
        if (m_loading)
            return;
        m_settings.setGeminiEnabled(on);
        refresh();
    });
    l->addWidget(m_enabled);

    auto* form = new QFormLayout;
    auto* keyRow = new QHBoxLayout;
    m_key = new QLineEdit(this);
    m_key->setObjectName(QStringLiteral("GeminiKey"));
    m_key->setEchoMode(QLineEdit::Password);
    m_key->setPlaceholderText(tr("Paste your Gemini API key"));
    connect(m_key, &QLineEdit::textChanged, this, [this] { refresh(); });
    connect(m_key, &QLineEdit::returnPressed, this, [this] { saveKey(); });
    keyRow->addWidget(m_key, 1);
    m_save = new QPushButton(tr("Save Key"), this);
    m_save->setObjectName(QStringLiteral("GeminiSaveKey"));
    connect(m_save, &QPushButton::clicked, this, [this] { saveKey(); });
    keyRow->addWidget(m_save);
    m_forget = new QPushButton(tr("Forget Key"), this);
    m_forget->setObjectName(QStringLiteral("GeminiForgetKey"));
    connect(m_forget, &QPushButton::clicked, this, [this] { forgetKey(); });
    keyRow->addWidget(m_forget);
    m_test = new QPushButton(tr("Test"), this);
    m_test->setObjectName(QStringLiteral("GeminiTest"));
    m_test->setToolTip(tr("Sends one tiny request (a few words) to check the key"));
    connect(m_test, &QPushButton::clicked, this, [this] { testKey(); });
    keyRow->addWidget(m_test);
    form->addRow(tr("API key"), keyRow);

    m_imageModel = new QLineEdit(this);
    m_imageModel->setObjectName(QStringLiteral("GeminiImageModel"));
    m_imageModel->setPlaceholderText(online::kDefaultImageModel);
    m_imageModel->setToolTip(tr("The Gemini model that draws (Google renames them now and then). Empty = %1, the "
                                "cheapest.")
                                 .arg(online::kDefaultImageModel));
    connect(m_imageModel, &QLineEdit::editingFinished, this, [this] {
        if (!m_loading)
            m_settings.setGeminiImageModel(m_imageModel->text());
    });
    form->addRow(tr("Picture model"), m_imageModel);
    m_textModel = new QLineEdit(this);
    m_textModel->setObjectName(QStringLiteral("GeminiTextModel"));
    m_textModel->setPlaceholderText(online::kDefaultTextModel);
    m_textModel->setToolTip(tr("The Gemini model for short answers. Empty = %1.").arg(online::kDefaultTextModel));
    connect(m_textModel, &QLineEdit::editingFinished, this, [this] {
        if (!m_loading)
            m_settings.setGeminiTextModel(m_textModel->text());
    });
    form->addRow(tr("Text model"), m_textModel);
    l->addLayout(form);

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("GeminiStatus"));
    m_status->setWordWrap(true);
    l->addWidget(m_status);
    reload();
}

void OnlineAiPanel::reload()
{
    m_loading = true;
    m_enabled->setChecked(m_settings.geminiEnabled());
    m_key->clear(); // the stored key is never shown again
    const QString image = m_settings.geminiImageModel(), text = m_settings.geminiTextModel();
    m_imageModel->setText(image == online::kDefaultImageModel ? QString() : image);
    m_textModel->setText(text == online::kDefaultTextModel ? QString() : text);
    m_loading = false;
    m_status->setText(m_settings.hasGeminiKey() ? tr("A key is stored (encrypted for this Windows user).")
                                                : tr("No key stored yet."));
    refresh();
}

void OnlineAiPanel::refresh()
{
    const bool on = m_enabled->isChecked();
    const bool stored = m_settings.hasGeminiKey();
    for (QWidget* w : std::initializer_list<QWidget*>{m_key, m_imageModel, m_textModel})
        w->setEnabled(on);
    m_save->setEnabled(on && !m_key->text().trimmed().isEmpty());
    m_forget->setEnabled(stored);
    m_test->setEnabled(on && stored && !isTesting());
}

bool OnlineAiPanel::saveKey()
{
    const QString key = m_key->text().trimmed();
    if (key.isEmpty())
        return false;
    if (auto st = m_settings.setGeminiKey(key); !st.ok()) {
        m_status->setText(st.error());
        return false;
    }
    m_key->clear();
    m_status->setText(tr("Key stored (encrypted for this Windows user). Click Test to check it."));
    refresh();
    return true;
}

void OnlineAiPanel::forgetKey()
{
    (void)m_settings.setGeminiKey(QString());
    m_status->setText(tr("The key was removed from this computer."));
    refresh();
}

bool OnlineAiPanel::testKey()
{
    if (isTesting())
        return false;
    const online::GeminiSettings s = m_settings.geminiSettings();
    if (!s.usable()) {
        m_status->setText(tr("Turn on \"Use Gemini online\" and store a key first."));
        return false;
    }
    m_job = new online::GeminiJob(s, online::GeminiJob::Kind::Text,
                                  online::textRequest(QStringLiteral("Reply with the single word OK.")), this);
    connect(m_job, &online::GeminiJob::finished, this, [this](const Status& result) {
        online::GeminiJob* job = m_job;
        m_job = nullptr;
        if (job)
            job->deleteLater();
        m_status->setText(result.ok() ? tr("The key works: Gemini answered.") : result.error());
        refresh();
        emit testFinished(result.ok());
    });
    m_status->setText(tr("Asking Gemini…"));
    m_job->start();
    refresh();
    return true;
}

QString OnlineAiPanel::status() const { return m_status->text(); }

} // namespace cf::ui
