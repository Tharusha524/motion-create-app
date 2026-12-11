#pragma once

#include <QGroupBox>

class QComboBox;
class QLabel;
class QLineEdit;
class QTableWidget;

namespace cf::ui {

class StoryWriterService;

/// Settings → AI story writer (TD-027): the language models found (size,
/// memory, licence), the one to use and the models folder.
class StoryWriterPanel : public QGroupBox {
    Q_OBJECT

public:
    explicit StoryWriterPanel(StoryWriterService& writer, QWidget* parent = nullptr);

private:
    void refresh();

    StoryWriterService& m_writer;
    QTableWidget* m_table = nullptr;
    QComboBox* m_model = nullptr;
    QLineEdit* m_dir = nullptr;
    QLabel* m_status = nullptr;
};

} // namespace cf::ui
