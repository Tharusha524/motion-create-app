#pragma once

#include <QDialog>

class QLabel;
class QListWidget;

namespace cf {
class Project;
}

namespace cf::ui {

/// Lets the user choose one or more image/SVG assets of the open project,
/// or import new image files first.
class AssetPickerDialog : public QDialog {
    Q_OBJECT

public:
    AssetPickerDialog(Project& project, const QString& title, bool multiSelect, QWidget* parent = nullptr);

    QStringList selectedAssetIds() const;
    QListWidget* list() const { return m_list; }

    /// Imports files and selects them; returns errors (no dialogs).
    QStringList importAndSelect(const QStringList& files);

private:
    void reload(const QStringList& select = {});

    Project& m_project;
    QListWidget* m_list = nullptr;
    QLabel* m_empty = nullptr;
};

} // namespace cf::ui
