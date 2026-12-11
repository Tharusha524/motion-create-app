#pragma once

#include <QGroupBox>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QTableWidget;

namespace cf::ui {

class VoiceService;

/// The voice manager (Settings → Voices): every installed voice with its
/// size, memory and licence; the default voice and speed; where voice
/// models and ONNX Runtime are; and a box to try a voice.
class VoicesPanel : public QGroupBox {
    Q_OBJECT

public:
    explicit VoicesPanel(VoiceService& voices, QWidget* parent = nullptr);

    /// Speaks the try-out text with the selected voice (or the default).
    bool listen();

private:
    void refresh();
    void refreshStatus();

    VoiceService& m_voices;
    QTableWidget* m_table = nullptr;
    QComboBox* m_default = nullptr;
    QDoubleSpinBox* m_speed = nullptr;
    QLineEdit* m_tryText = nullptr;
    QLineEdit* m_modelsDir = nullptr;
    QLineEdit* m_runtime = nullptr;
    QLabel* m_status = nullptr;
};

} // namespace cf::ui
