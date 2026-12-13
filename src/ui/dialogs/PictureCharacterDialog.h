#pragma once

#include "core/character/CharacterPictures.h"
#include "core/online/Gemini.h"

#include <QDialog>
#include <QPointer>
#include <QImage>
#include <QList>
#include <QPointF>
#include <QString>

#include <memory>

class QComboBox;
class QTemporaryDir;
class QTimer;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace cf::draw {
class DrawJob;
}

namespace cf::ui {

class PicturePreview;

/// Makes or changes a picture character (TD-038): pictures from files or
/// split from one sheet, cut out of their background; each gets a use
/// (standing, walking, a face …) and, for the face to move, three clicks
/// on the eyes and the mouth.
class PictureCharacterDialog : public QDialog {
    Q_OBJECT

public:
    struct Item {
        QImage image;      ///< Cut out and cropped
        QString role;      ///< "" = not used
        QString assetId;   ///< Already in the project (when changing a character)
        QString source;    ///< File it came from (shown)
        QPointF leftEye{-1, -1};
        QPointF rightEye{-1, -1};
        QPointF mouth{-1, -1};
        double scale = 1.0;
        double offsetX = 0.0;
        double offsetY = 0.0;
        bool sharpened = false; ///< Made bigger and sharper here
        /// Joints for smooth bending (TD-040), in RigJoint order; fewer
        /// than all = not finished.
        QList<QPointF> joints;
        int facing = 0; ///< 0 front, 1 side facing right, -1 facing left

        bool hasFace() const { return leftEye.x() >= 0 && rightEye.x() >= 0 && mouth.x() >= 0; }
        bool isRigged() const;
    };

    /// What a click on the picture does.
    enum class ClickMode { Face, Joints, Erase, Brush };
    /// Moves shown on a rigged picture to try it.
    enum class TryMove { None, Walk, Wave, Cheer, Squat };

    /// Pictures smaller than this (height in pixels) look soft on a video.
    static constexpr int kSmallPicture = 500;

    explicit PictureCharacterDialog(const QString& name, const QList<Item>& items = {}, QWidget* parent = nullptr);
    ~PictureCharacterDialog() override;

    /// Where the drawing program and the upscaler model are (TD-039).
    void setDrawingFolder(const QString& folder);
    /// True when the AI upscaler can be used; else pictures are enlarged
    /// the simple way.
    bool canUpscaleWithAi() const;

    QString name() const;
    void setName(const QString& name);

    /// Adds one picture per file (background removed, cropped); the first
    /// pose picture becomes the standing one. Returns how many were added.
    int addFiles(const QStringList& files);
    /// Adds one picture (background cut away, cropped, T-pose joints found).
    void addImage(const QImage& image, const QString& source);

    /// Gemini online (TD-053): offered when usable.
    void setOnline(const online::GeminiSettings& settings);
    /// Asks Gemini for a full-body T-pose picture of the description; it is
    /// added when it comes. geminiFinished() says how it went.
    bool drawWithGemini(const QString& description);
    bool isAskingGemini() const { return m_gemini != nullptr; }
    QString geminiStatus() const;
    /// Splits a sheet of many pictures; each piece is added unused (the
    /// first becomes the standing picture when there is none).
    int addSheet(const QString& file);
    void removeItem(int index);

    int count() const { return int(m_items.size()); }
    Item item(int index) const { return m_items.value(index); }
    int current() const;
    void setCurrent(int index);
    void setRole(int index, const QString& role);
    void setScale(int index, double scale);
    /// Marks the face of the current picture: the next of left eye, right
    /// eye and mouth (fractions of the picture). A fourth click starts again.
    void markAt(const QPointF& fraction);
    void clearMarks(int index);

    void setClickMode(ClickMode mode);
    ClickMode clickMode() const { return m_clickMode; }
    /// A click on the current picture (fractions), as the click mode says.
    void clickAt(const QPointF& fraction);
    /// Marks the next joint of the current picture; after the last one a
    /// click starts again.
    void markJointAt(const QPointF& fraction);
    void clearJoints(int index);
    /// Finds the joints of a picture drawn in a T-pose (TD-046); false when
    /// it does not look like one.
    bool findJoints(int index);
    void setFacing(int index, int facing);
    /// Clears the background left at a place on the current picture.
    bool eraseAt(const QPointF& fraction);
    /// The fix-up brush (TD-048): what it does, its size (radius in screen
    /// pixels on the preview) and its paint colour.
    void setBrush(character::BrushMode mode, double screenRadius, const QColor& colour);
    character::BrushMode brushMode() const { return m_brushMode; }
    QColor brushColour() const { return m_brushColour; }
    /// A brush stroke on the current picture along points (fractions);
    /// radius is in picture pixels (< 0 = from the brush size).
    bool brushAt(const QList<QPointF>& fractions, double radius = -1);
    /// Takes the paint colour from the current picture.
    void pickColourAt(const QPointF& fraction);
    /// Undoes the last brush stroke, erase or moved point; false when there
    /// is none.
    bool undoPictureEdit();

    /// Points that can be dragged to fix them (TD-052): joints 0 … 12 (the
    /// rig's order), then the face marks.
    enum Handle { LeftEyeHandle = 100, RightEyeHandle, MouthHandle };
    /// Moves one joint or face mark of the current picture to fraction (of
    /// the picture), as one undo step; false when it has no such point.
    bool movePoint(int handle, const QPointF& fraction);
    /// Moves a point by (dx, dy) preview pixels (the arrow keys); nudges of
    /// the same point one after another are one undo step.
    bool nudgePoint(int handle, const QPointF& pixels);
    /// Where a point is (fraction of the picture), or (-1, -1).
    QPointF pointOf(int index, int handle) const;

    bool canUndoPictureEdit() const { return !m_pictureUndo.isEmpty(); }
    /// Shows the current (rigged) picture moving.
    void setTryMove(TryMove move);

    /// Makes the pictures 4× bigger and sharper (TD-039): with the AI
    /// upscaler one after another in the background, else at once the
    /// simple way. Face marks stay where they are. sharpeningFinished() is
    /// sent when all are done or stopped.
    void makeSharper(const QList<int>& indices);
    /// Used pictures that are small and not made sharper yet.
    QList<int> smallPictures() const;
    bool isSharpening() const;
    void stopSharpening();

    /// Pictures with a use, in list order.
    QList<Item> usedItems() const;
    /// Why it cannot be made yet ("" = it can).
    QString problem() const;
    QString hint() const;
    /// What a click on the picture does now, in words.
    QString clickHint() const;

    void accept() override;
    void reject() override;

signals:
    void sharpeningFinished();
    void geminiFinished(bool ok);

private:
    void sharpenNext();
    void sharpenDone(int index, const QImage& image);
    void endSharpening(const QString& message);
    void refreshList();
    void refreshCurrent();
    QString nextFreeRole() const;
    QString itemText(int index) const;

    QList<Item> m_items;
    bool m_updating = false;

    QLineEdit* m_name = nullptr;
    QListWidget* m_list = nullptr;
    PicturePreview* m_preview = nullptr;
    QComboBox* m_role = nullptr;
    QDoubleSpinBox* m_scale = nullptr;
    QLabel* m_markHint = nullptr;
    QPushButton* m_clearMarks = nullptr;
    QPushButton* m_clearJoints = nullptr;
    QPushButton* m_findJoints = nullptr;
    QComboBox* m_clickModeBox = nullptr;
    QComboBox* m_facing = nullptr;
    QComboBox* m_tryMove = nullptr;
    QTimer* m_moveTimer = nullptr;
    ClickMode m_clickMode = ClickMode::Face;
    TryMove m_move = TryMove::None;
    qint64 m_moveStart = 0;
    QPushButton* m_remove = nullptr;
    QLabel* m_hint = nullptr;
    QPushButton* m_ok = nullptr;

    QString m_folder;
    QString m_engine;
    QString m_upscaler;
    QWidget* m_body = nullptr;
    QPushButton* m_sharpen = nullptr;
    QPushButton* m_sharpenAll = nullptr;
    QPushButton* m_stopSharpen = nullptr;
    QLabel* m_sharpenStatus = nullptr;
    QComboBox* m_brushKind = nullptr;
    QDoubleSpinBox* m_brushSize = nullptr;
    QPushButton* m_brushColourButton = nullptr;
    QPushButton* m_undoEdit = nullptr;
    QWidget* m_brushRow = nullptr;
    QFormLayout* m_brushForm = nullptr;
    character::BrushMode m_brushMode = character::BrushMode::Mend;
    double m_brushRadius = 10.0;
    QColor m_brushColour{Qt::black};
    struct PictureUndo {
        int index;
        Item item; ///< As it was: picture, joints and face marks
    };
    QList<PictureUndo> m_pictureUndo;
    int m_nudging = -1; ///< Point nudged last (its undo step is still open)
    void rememberPicture(int index);
    QList<int> m_queue;
    int m_queueTotal = 0;
    int m_queueDone = 0;
    draw::DrawJob* m_job = nullptr;
    std::unique_ptr<QTemporaryDir> m_temp;
    online::GeminiSettings m_online;
    QPointer<online::GeminiJob> m_gemini;
    QPushButton* m_drawGemini = nullptr;
};

} // namespace cf::ui
