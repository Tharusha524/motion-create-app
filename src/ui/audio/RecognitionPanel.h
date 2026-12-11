#pragma once

#include <QGroupBox>

class QComboBox;
class QLabel;
class QLineEdit;
class QTableWidget;

namespace cf::ui {

class VoiceService;

/// Settings → Speech recognition (TD-026): the whisper models found, the
/// model and language to use, and where the models and whisper.cpp are.
/// Speech recognition writes down what is said in a clip, for subtitles.
class RecognitionPanel : public QGroupBox {
    Q_OBJECT

public:
    explicit RecognitionPanel(VoiceService& voices, QWidget* parent = nullptr);

private:
    void refresh();

    VoiceService& m_voices;
    QTableWidget* m_table = nullptr;
    QComboBox* m_model = nullptr;
    QComboBox* m_language = nullptr;
    QLineEdit* m_modelsDir = nullptr;
    QLineEdit* m_runtimeDir = nullptr;
    QLabel* m_status = nullptr;
};

} // namespace cf::ui
