#pragma once

#include "core/character/CharacterRenderer.h"
#include "ui/dialogs/PictureCharacterDialog.h"
#include "ui/workspaces/Workspace.h"

#include <QHash>
#include <QIcon>
#include <QPointer>
#include <QSet>

#include <optional>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QStackedWidget;

namespace cf {
class AppSettings;
}

namespace cf::ui {

class CharacterCanvas;
class CharacterEditorPanel;

/// Character Studio: the project's character library and editor.
///
/// Every change is an undoable step on the project's undo stack and is
/// written to disk on Save.
class CharacterStudioWorkspace : public Workspace {
    Q_OBJECT

public:
    explicit CharacterStudioWorkspace(QWidget* parent = nullptr);

    void setProject(Project* project) override;
    /// Where the drawing program and upscaler are (for sharper pictures).
    void setSettings(AppSettings* settings) { m_settings = settings; }

    QString currentCharacterId() const;
    void selectCharacter(const QString& id);
    int visibleCharacterCount() const;

    /// Creates a character from parts with a default look and selects it.
    QString createPartsCharacter(const QString& name = {});
    /// Creates an image-based character with one layer per asset.
    QString createImageCharacter(const QStringList& assetIds, const QString& name = {});
    /// Adds image layers to the current (image-based) character.
    bool addLayers(const QStringList& assetIds);
    /// Picture characters (TD-038): makes one from prepared pictures (they
    /// are added to the assets) and selects it.
    QString createPictureCharacter(const QString& name, const QList<PictureCharacterDialog::Item>& items);
    /// Replaces the pictures of the current picture character (one undo step).
    bool setPictures(const QList<PictureCharacterDialog::Item>& items);
    /// The pictures of the current picture character, ready for the dialog.
    QList<PictureCharacterDialog::Item> currentPictures() const;
    void openNewPictureCharacter();
    void openEditPictures();

    /// Build tour (TD-034): characters left out of the list while the tour
    /// shows them being made. View only.
    void setTourHidden(const QSet<QString>& characterIds);
    /// Build tour: shows this look for the character with the same id
    /// instead of the saved one (list picture, canvas and editor). View only;
    /// nullopt shows the saved character again.
    void setTourPreview(const std::optional<character::Character>& preview);

    CharacterEditorPanel* editor() const { return m_editor; }
    CharacterCanvas* canvas() const { return m_canvas; }
    QListWidget* characterList() const { return m_list; }
    QLineEdit* nameEdit() const { return m_name; }

signals:
    void statusMessage(const QString& text);

private:
    QWidget* buildLibraryPanel(QWidget* parent);
    QWidget* buildCenter(QWidget* parent);

    void reloadList();
    void refreshCurrent();
    void updateThumbnail(const QString& id);
    void applyEdit(const character::Character& after, const QString& undoText, int mergeKey);
    void showPreviewExpression(const QString& id);
    character::ImageResolver resolver() const;
    const character::Character* current() const;

    void onNewFromImages();
    void onDuplicate();
    void onDelete();
    void onImport();
    void onExport();
    void onAddLayers();

    QPointer<Project> m_project;
    AppSettings* m_settings = nullptr;
    QString m_currentId;
    QString m_previewExpressionId;
    bool m_updating = false;
    QHash<QString, QIcon> m_thumbnails; ///< key: id + modified time
    QSet<QString> m_tourHidden;
    std::optional<character::Character> m_tourPreview;

    QStackedWidget* m_stack = nullptr;
    QLineEdit* m_search = nullptr;
    QComboBox* m_categoryFilter = nullptr;
    QListWidget* m_list = nullptr;
    QLabel* m_countLabel = nullptr;
    QPushButton* m_duplicate = nullptr;
    QPushButton* m_delete = nullptr;
    QPushButton* m_export = nullptr;
    QPushButton* m_editPictures = nullptr;

    QLineEdit* m_name = nullptr;
    QComboBox* m_category = nullptr;
    QComboBox* m_previewExpression = nullptr;
    QComboBox* m_previewPose = nullptr;
    QLabel* m_missingImages = nullptr;
    CharacterCanvas* m_canvas = nullptr;
    CharacterEditorPanel* m_editor = nullptr;
};

} // namespace cf::ui
