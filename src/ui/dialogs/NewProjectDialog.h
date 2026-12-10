#pragma once

#include "core/project/ProjectManifest.h"

#include <QDialog>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QSpinBox;

namespace cf::ui {

/// Asks for a project name and location. In Create mode it also asks for
/// video settings and a description; in SaveAs mode only name + location.
class NewProjectDialog : public QDialog {
    Q_OBJECT

public:
    enum class Mode { Create, SaveAs };

    NewProjectDialog(Mode mode, const QString& defaultLocation, const VideoSettings& defaultVideo,
                     const QString& defaultName, QWidget* parent = nullptr);

    QString projectName() const;
    QString location() const;
    VideoSettings video() const;
    QString description() const;

    /// Folder that will be created (location + sanitized name).
    QString targetFolder() const;

    void accept() override;

private:
    void updatePreview();
    void applyPreset();

    Mode m_mode;
    QLineEdit* m_name = nullptr;
    QLineEdit* m_location = nullptr;
    QComboBox* m_preset = nullptr;
    QSpinBox* m_width = nullptr;
    QSpinBox* m_height = nullptr;
    QSpinBox* m_fps = nullptr;
    QPlainTextEdit* m_description = nullptr;
    QLabel* m_preview = nullptr;
    QLabel* m_error = nullptr;
};

} // namespace cf::ui
