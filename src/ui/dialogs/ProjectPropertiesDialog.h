#pragma once

#include <QDialog>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QSpinBox;

namespace cf {
class Project;
}

namespace cf::ui {

/// Edits the open project's name, description and video settings.
/// Changes mark the project as modified; they are written on Save.
class ProjectPropertiesDialog : public QDialog {
    Q_OBJECT

public:
    explicit ProjectPropertiesDialog(Project& project, QWidget* parent = nullptr);
    void accept() override;

private:
    Project& m_project;
    QLineEdit* m_name = nullptr;
    QPlainTextEdit* m_description = nullptr;
    QSpinBox* m_width = nullptr;
    QSpinBox* m_height = nullptr;
    QSpinBox* m_fps = nullptr;
    QLabel* m_error = nullptr;
};

} // namespace cf::ui
