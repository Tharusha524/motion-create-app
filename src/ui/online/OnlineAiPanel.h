#pragma once

#include "core/online/Gemini.h"

#include <QGroupBox>
#include <QPointer>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;

namespace cf {
class AppSettings;
}

namespace cf::ui {

/// Settings → Online AI (TD-053): turns the optional Gemini helper on,
/// keeps the user's API key (encrypted for this Windows user) and the
/// model names, and tests the key with one small request.
class OnlineAiPanel : public QGroupBox {
    Q_OBJECT

public:
    explicit OnlineAiPanel(AppSettings& settings, QWidget* parent = nullptr);

    void reload();
    /// Stores the key typed in the box; false when it cannot be stored.
    bool saveKey();
    void forgetKey();
    /// Sends one tiny text request with the stored key.
    bool testKey();
    bool isTesting() const { return m_job != nullptr; }
    QString status() const;

signals:
    void testFinished(bool ok);

private:
    void refresh();

    AppSettings& m_settings;
    QCheckBox* m_enabled = nullptr;
    QLineEdit* m_key = nullptr;
    QPushButton* m_save = nullptr;
    QPushButton* m_forget = nullptr;
    QPushButton* m_test = nullptr;
    QLineEdit* m_imageModel = nullptr;
    QLineEdit* m_textModel = nullptr;
    QLabel* m_status = nullptr;
    QPointer<online::GeminiJob> m_job;
    bool m_loading = false;
};

} // namespace cf::ui
