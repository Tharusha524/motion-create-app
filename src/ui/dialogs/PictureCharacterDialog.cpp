#include "ui/dialogs/PictureCharacterDialog.h"

#include "core/character/CharacterPictures.h"
#include "core/character/CharacterRig.h"
#include "core/draw/Drawing.h"

#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSplitter>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QDateTime>
#include <QVBoxLayout>

namespace cf::ui {

/// Shows one picture big on a checkerboard, with its face marks; a click
/// places the next mark.
class PicturePreview : public QWidget {
public:
    explicit PicturePreview(QWidget* parent)
        : QWidget(parent)
    {
        setObjectName(QStringLiteral("PicturePreview"));
        setMinimumSize(240, 220);
        setCursor(Qt::CrossCursor);
        setMouseTracking(true);
        setFocusPolicy(Qt::ClickFocus);
    }
    void setItem(const PictureCharacterDialog::Item* item)
    {
        m_item = item;
        update();
    }
    std::function<void(const QPointF&)> clicked;
    /// Brush mode (TD-048): a drag is a stroke (fractions of the picture);
    /// a right click picks a colour.
    bool brushing = false;
    double brushRadius = 10.0; ///< Screen pixels
    std::function<void(const QList<QPointF>&)> stroked;
    std::function<void(const QPointF&)> picked;
    /// When set and it draws, the picture is shown moving instead.
    std::function<bool(QPainter&, const QRectF&)> drawMoving;
    /// Points that can be dragged (TD-052): none, the joints or the face.
    enum class Drag { None, Joints, Face };
    Drag dragging = Drag::None;
    /// A point dragged to a new place (handle as in PictureCharacterDialog).
    std::function<void(int, const QPointF&)> moved;
    /// The arrow keys move the chosen point (preview pixels).
    std::function<void(int, const QPointF&)> nudged;

    /// The draggable point under pos (widget pixels), or -1.
    int handleAt(const QPointF& pos) const
    {
        if (!m_item || dragging == Drag::None || m_movingShown)
            return -1;
        const QRectF r = pictureRect();
        int best = -1;
        double bestDistance = 11.0; // pixels
        auto consider = [&](int handle, const QPointF& f) {
            if (f.x() < 0)
                return;
            const double d = QLineF(pos, QPointF(r.left() + f.x() * r.width(), r.top() + f.y() * r.height())).length();
            if (d < bestDistance) {
                bestDistance = d;
                best = handle;
            }
        };
        if (dragging == Drag::Joints) {
            for (int i = 0; i < m_item->joints.size(); ++i)
                consider(i, m_item->joints.at(i));
        } else {
            consider(PictureCharacterDialog::LeftEyeHandle, m_item->leftEye);
            consider(PictureCharacterDialog::RightEyeHandle, m_item->rightEye);
            consider(PictureCharacterDialog::MouthHandle, m_item->mouth);
        }
        return best;
    }

    /// Where the picture is drawn.
    QRectF pictureRect() const
    {
        if (!m_item || m_item->image.isNull())
            return {};
        QSizeF s = m_item->image.size();
        s.scale(QSizeF(size()) - QSizeF(16, 16), Qt::KeepAspectRatio);
        return QRectF(QPointF((width() - s.width()) / 2, (height() - s.height()) / 2), s);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        // Checkerboard: see-through parts show.
        const int cell = 10;
        for (int y = 0; y < height(); y += cell) {
            for (int x = 0; x < width(); x += cell)
                p.fillRect(x, y, cell, cell, ((x + y) / cell) % 2 ? QColor(225, 225, 225) : QColor(245, 245, 245));
        }
        if (!m_item)
            return;
        const QRectF r = pictureRect();
        m_movingShown = false;
        if (drawMoving) {
            // Room for raised arms: the picture a little smaller.
            const QRectF small(r.center().x() - r.width() * 0.36, r.bottom() - r.height() * 0.78, r.width() * 0.72,
                               r.height() * 0.72);
            if (drawMoving(p, small)) {
                m_movingShown = true;
                return;
            }
        }
        p.drawImage(r, m_item->image);
        // A point being dragged is drawn where it is going.
        const auto fractionOf = [&](const QPointF& w) {
            return QPointF((w.x() - r.left()) / r.width(), (w.y() - r.top()) / r.height());
        };
        QList<QPointF> j = m_item->joints;
        QPointF leftEye = m_item->leftEye, rightEye = m_item->rightEye, mouth = m_item->mouth;
        if (m_drag >= 0) {
            const QPointF f = fractionOf(m_dragPos);
            if (m_drag < j.size())
                j[m_drag] = f;
            else if (m_drag == PictureCharacterDialog::LeftEyeHandle)
                leftEye = f;
            else if (m_drag == PictureCharacterDialog::RightEyeHandle)
                rightEye = f;
            else if (m_drag == PictureCharacterDialog::MouthHandle)
                mouth = f;
        }
        const int lit = m_drag >= 0 ? m_drag : m_hoverHandle >= 0 ? m_hoverHandle : m_chosen;
        // Joints: dots joined into a stick figure.
        auto at = [&](int i) { return QPointF(r.left() + j[i].x() * r.width(), r.top() + j[i].y() * r.height()); };
        p.setPen(QPen(QColor(255, 140, 0), 2));
        const int bones[][2] = {{character::kNeck, character::kLeftShoulder}, {character::kNeck, character::kRightShoulder},
                                {character::kLeftShoulder, character::kLeftElbow}, {character::kLeftElbow, character::kLeftHand},
                                {character::kRightShoulder, character::kRightElbow}, {character::kRightElbow, character::kRightHand},
                                {character::kLeftHip, character::kLeftKnee}, {character::kLeftKnee, character::kLeftFoot},
                                {character::kRightHip, character::kRightKnee}, {character::kRightKnee, character::kRightFoot},
                                {character::kLeftHip, character::kRightHip}};
        for (const auto& b : bones) {
            if (b[0] < j.size() && b[1] < j.size())
                p.drawLine(at(b[0]), at(b[1]));
        }
        // The point under the mouse (or dragged): bigger, with its name.
        auto label = [&](const QPointF& at, const QString& text) {
            const QFontMetricsF fm(font());
            const double w = fm.horizontalAdvance(text) + 10, h = fm.height() + 4;
            // To the right of the point, or to the left near the right edge.
            const double x = at.x() + 12 + w <= width() ? at.x() + 12 : at.x() - 12 - w;
            const QRectF place(x, at.y() - h / 2, w, h);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(30, 30, 30, 200));
            p.drawRoundedRect(place, 3, 3);
            p.setPen(Qt::white);
            p.drawText(place, Qt::AlignCenter, text);
        };
        for (int i = 0; i < j.size(); ++i) {
            const bool on = i == lit && dragging == Drag::Joints;
            p.setPen(QPen(Qt::white, 2));
            p.setBrush(on ? QColor(255, 210, 0) : QColor(255, 140, 0));
            p.drawEllipse(at(i), on ? 8 : 5, on ? 8 : 5);
            if (on)
                label(at(i), character::rigJointName(i, m_item->facing));
        }
        auto mark = [&](const QPointF& f, const QColor& c, const QString& name, int handle) {
            if (f.x() < 0)
                return;
            const QPointF at(r.left() + f.x() * r.width(), r.top() + f.y() * r.height());
            const bool on = handle == lit && dragging == Drag::Face;
            p.setPen(QPen(Qt::white, 2));
            p.setBrush(on ? c.lighter(130) : c);
            p.drawEllipse(at, on ? 9 : 6, on ? 9 : 6);
            if (on) {
                label(at, name);
            } else {
                p.setPen(c.darker(150));
                p.drawText(at + QPointF(9, 4), name);
            }
        };
        mark(leftEye, QColor(40, 140, 255), tr("eye"), PictureCharacterDialog::LeftEyeHandle);
        mark(rightEye, QColor(40, 140, 255), tr("eye"), PictureCharacterDialog::RightEyeHandle);
        mark(mouth, QColor(235, 70, 90), tr("mouth"), PictureCharacterDialog::MouthHandle);
        if (brushing) {
            p.setBrush(Qt::NoBrush);
            if (m_stroke.size() > 1) {
                QPainterPath path(m_stroke.first());
                for (const QPointF& pt : m_stroke)
                    path.lineTo(pt);
                p.setPen(QPen(QColor(255, 140, 0, 110), brushRadius * 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.drawPath(path);
            }
            if (m_hover.x() >= 0) {
                p.setPen(QPen(Qt::black, 1));
                p.drawEllipse(m_hover, brushRadius, brushRadius);
                p.setPen(QPen(Qt::white, 1, Qt::DashLine));
                p.drawEllipse(m_hover, brushRadius, brushRadius);
            }
        }
    }
    QPointF fractionAt(const QPointF& pos) const
    {
        const QRectF r = pictureRect();
        return QPointF((pos.x() - r.left()) / r.width(), (pos.y() - r.top()) / r.height());
    }
    void mousePressEvent(QMouseEvent* event) override
    {
        const QRectF r = pictureRect();
        if (r.isEmpty())
            return;
        if (brushing) {
            if (event->button() == Qt::RightButton && r.contains(event->position()) && picked)
                picked(fractionAt(event->position()));
            else if (event->button() == Qt::LeftButton)
                m_stroke = {event->position()};
            update();
            return;
        }
        if (event->button() == Qt::LeftButton) {
            m_chosen = -1;
            if (const int h = handleAt(event->position()); h >= 0) {
                m_drag = h;
                m_chosen = h;
                m_dragPos = event->position();
                setCursor(Qt::ClosedHandCursor);
                update();
                return;
            }
        }
        if (event->button() != Qt::LeftButton || !r.contains(event->position()) || !clicked)
            return;
        clicked(fractionAt(event->position()));
    }
    void mouseMoveEvent(QMouseEvent* event) override
    {
        m_hover = event->position();
        if (m_drag >= 0) {
            // Kept on the picture.
            const QRectF r = pictureRect();
            m_dragPos = QPointF(std::clamp(event->position().x(), r.left(), r.right()),
                                std::clamp(event->position().y(), r.top(), r.bottom()));
            update();
            return;
        }
        if (const int h = handleAt(event->position()); h != m_hoverHandle) {
            m_hoverHandle = h;
            setCursor(h >= 0 ? Qt::OpenHandCursor : Qt::CrossCursor);
            update();
        }
        if (brushing && !m_stroke.isEmpty() && (event->buttons() & Qt::LeftButton) &&
            QLineF(m_stroke.last(), event->position()).length() >= 1.5)
            m_stroke << event->position();
        if (brushing)
            update();
    }
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (m_drag >= 0 && event->button() == Qt::LeftButton) {
            const int h = m_drag;
            const QPointF to = fractionAt(m_dragPos);
            m_drag = -1;
            setCursor(handleAt(event->position()) >= 0 ? Qt::OpenHandCursor : Qt::CrossCursor);
            if (moved)
                moved(h, to); // the dialog keeps it, or not
            update();
            return;
        }
        if (!brushing || event->button() != Qt::LeftButton || m_stroke.isEmpty())
            return;
        QList<QPointF> fractions;
        for (const QPointF& pt : std::as_const(m_stroke))
            fractions << fractionAt(pt);
        m_stroke.clear();
        if (stroked)
            stroked(fractions);
        update();
    }
    void keyPressEvent(QKeyEvent* event) override
    {
        const double step = (event->modifiers() & Qt::ShiftModifier) ? 10.0 : 1.0;
        QPointF d;
        switch (event->key()) {
        case Qt::Key_Left: d = {-step, 0}; break;
        case Qt::Key_Right: d = {step, 0}; break;
        case Qt::Key_Up: d = {0, -step}; break;
        case Qt::Key_Down: d = {0, step}; break;
        default: QWidget::keyPressEvent(event); return;
        }
        if (m_chosen < 0 || dragging == Drag::None || !nudged) {
            QWidget::keyPressEvent(event);
            return;
        }
        nudged(m_chosen, d);
        event->accept();
    }
    void leaveEvent(QEvent*) override
    {
        m_hover = QPointF(-1, -1);
        m_hoverHandle = -1;
        update();
    }

private:
    const PictureCharacterDialog::Item* m_item = nullptr;
    QList<QPointF> m_stroke; ///< Widget coordinates while dragging
    QPointF m_hover{-1, -1};
    int m_hoverHandle = -1; ///< Draggable point under the mouse
    int m_drag = -1;        ///< Point being dragged
    int m_chosen = -1;      ///< Point last pressed: the arrow keys move it
    QPointF m_dragPos;      ///< Where it is (widget pixels)
    mutable bool m_movingShown = false;
};

namespace {

QImage prepare(const QImage& image)
{
    return character::cropToContent(character::removeBackground(image));
}

QImage readImage(const QString& file)
{
    QImageReader reader(file);
    reader.setAutoTransform(true);
    return reader.read();
}

} // namespace

PictureCharacterDialog::PictureCharacterDialog(const QString& name, const QList<Item>& items, QWidget* parent)
    : QDialog(parent)
    , m_items(items)
{
    setWindowTitle(items.isEmpty() ? tr("New Picture Character") : tr("Character Pictures"));
    setObjectName(QStringLiteral("PictureCharacterDialog"));
    resize(980, 780);

    auto* l = new QVBoxLayout(this);
    auto* intro = new QLabel(
        tr("Add pictures of one character, drawn in any style (for example by an AI image maker): one picture per "
           "pose — standing, walking, running, sitting, waving — and, if you like, close-ups of its faces (happy, "
           "sad …). A sheet with many pictures is split for you, and plain backgrounds are removed. Tell the app "
           "what each picture is. Click the <b>eyes</b> and the <b>mouth</b> on a picture so the character can "
           "blink, talk and change faces."),
        this);
    intro->setWordWrap(true);
    intro->setTextFormat(Qt::RichText);
    l->addWidget(intro);

    auto* nameRow = new QFormLayout;
    m_name = new QLineEdit(name, this);
    m_name->setObjectName(QStringLiteral("PictureCharacterName"));
    m_name->setMaxLength(100);
    nameRow->addRow(tr("Name"), m_name);
    l->addLayout(nameRow);

    auto* split = new QSplitter(this);
    auto* left = new QWidget(split);
    auto* ll = new QVBoxLayout(left);
    ll->setContentsMargins(0, 0, 0, 0);
    auto* adds = new QHBoxLayout;
    auto* addFilesButton = new QPushButton(tr("Add Pictures…"), left);
    addFilesButton->setObjectName(QStringLiteral("AddPictureFiles"));
    connect(addFilesButton, &QPushButton::clicked, this, [this] {
        const QStringList files = QFileDialog::getOpenFileNames(
            this, tr("Add Pictures"), QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
            tr("Pictures (*.png *.jpg *.jpeg *.webp *.bmp)"));
        if (!files.isEmpty())
            addFiles(files);
    });
    adds->addWidget(addFilesButton);
    auto* addSheetButton = new QPushButton(tr("Add a Sheet…"), left);
    addSheetButton->setObjectName(QStringLiteral("AddPictureSheet"));
    addSheetButton->setToolTip(tr("One picture with many poses and faces: it is split into separate pictures"));
    connect(addSheetButton, &QPushButton::clicked, this, [this] {
        const QString file = QFileDialog::getOpenFileName(
            this, tr("Add a Sheet"), QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
            tr("Pictures (*.png *.jpg *.jpeg *.webp *.bmp)"));
        if (!file.isEmpty())
            addSheet(file);
    });
    adds->addWidget(addSheetButton);
    ll->addLayout(adds);
    // Gemini online (TD-053): shown when turned on in Settings.
    m_drawGemini = new QPushButton(tr("Draw with Gemini…"), left);
    m_drawGemini->setObjectName(QStringLiteral("DrawWithGemini"));
    m_drawGemini->setToolTip(tr("Describe the character: Gemini draws it full-body in a T-pose, ready for smooth "
                                "moves. Needs the internet; may cost money; the description is sent to Google."));
    m_drawGemini->hide();
    connect(m_drawGemini, &QPushButton::clicked, this, [this] {
        bool ok = false;
        const QString text = QInputDialog::getMultiLineText(
            this, tr("Draw with Gemini"),
            tr("Describe the character (who, age, clothes, colours, hair):"),
            tr("a cheerful 10-year-old girl with two black braids, yellow t-shirt, blue shorts, red sneakers"), &ok);
        if (ok && !text.trimmed().isEmpty())
            drawWithGemini(text);
    });
    ll->addWidget(m_drawGemini);
    m_list = new QListWidget(left);
    m_list->setObjectName(QStringLiteral("PictureList"));
    m_list->setIconSize(QSize(48, 64));
    connect(m_list, &QListWidget::currentRowChanged, this, [this] {
        if (!m_updating)
            refreshCurrent();
    });
    ll->addWidget(m_list, 1);
    m_remove = new QPushButton(tr("Remove Picture"), left);
    m_remove->setObjectName(QStringLiteral("RemovePicture"));
    connect(m_remove, &QPushButton::clicked, this, [this] { removeItem(current()); });
    ll->addWidget(m_remove);
    auto* sharpenRow = new QHBoxLayout;
    m_sharpen = new QPushButton(tr("Make Sharper"), left);
    m_sharpen->setObjectName(QStringLiteral("SharpenPicture"));
    connect(m_sharpen, &QPushButton::clicked, this, [this] { makeSharper({current()}); });
    sharpenRow->addWidget(m_sharpen);
    m_sharpenAll = new QPushButton(tr("Make All Small Sharper"), left);
    m_sharpenAll->setObjectName(QStringLiteral("SharpenSmallPictures"));
    connect(m_sharpenAll, &QPushButton::clicked, this, [this] { makeSharper(smallPictures()); });
    sharpenRow->addWidget(m_sharpenAll);
    ll->addLayout(sharpenRow);

    auto* right = new QWidget(split);
    auto* rl = new QVBoxLayout(right);
    rl->setContentsMargins(0, 0, 0, 0);
    m_preview = new PicturePreview(right);
    m_preview->clicked = [this](const QPointF& f) { clickAt(f); };
    m_preview->stroked = [this](const QList<QPointF>& f) { brushAt(f); };
    m_preview->picked = [this](const QPointF& f) { pickColourAt(f); };
    m_preview->moved = [this](int handle, const QPointF& f) { movePoint(handle, f); };
    m_preview->nudged = [this](int handle, const QPointF& d) { nudgePoint(handle, d); };
    rl->addWidget(m_preview, 1);
    auto* form = new QFormLayout;
    m_clickModeBox = new QComboBox(right);
    m_clickModeBox->setObjectName(QStringLiteral("PictureClickMode"));
    m_clickModeBox->addItem(tr("Mark the face (eyes and mouth)"));
    m_clickModeBox->addItem(tr("Mark the joints (for smooth moves)"));
    m_clickModeBox->addItem(tr("Erase background left inside"));
    m_clickModeBox->addItem(tr("Fix with a brush"));
    connect(m_clickModeBox, &QComboBox::currentIndexChanged, this,
            [this](int i) { setClickMode(ClickMode(std::clamp(i, 0, 3))); });
    form->addRow(tr("Click on the picture to"), m_clickModeBox);

    // The fix-up brush (TD-048)
    m_brushRow = new QWidget(right);
    auto* brushLayout = new QHBoxLayout(m_brushRow);
    brushLayout->setContentsMargins(0, 0, 0, 0);
    m_brushKind = new QComboBox(m_brushRow);
    m_brushKind->setObjectName(QStringLiteral("BrushKind"));
    m_brushKind->addItem(tr("Mend (fill from around)"), int(character::BrushMode::Mend));
    m_brushKind->addItem(tr("Paint a colour"), int(character::BrushMode::Paint));
    m_brushKind->addItem(tr("Erase"), int(character::BrushMode::Erase));
    m_brushKind->setToolTip(tr("Mend paints over lines, spots and leftovers with the colours around them"));
    brushLayout->addWidget(m_brushKind, 1);
    m_brushSize = new QDoubleSpinBox(m_brushRow);
    m_brushSize->setObjectName(QStringLiteral("BrushSize"));
    m_brushSize->setRange(1, 80);
    m_brushSize->setDecimals(0);
    m_brushSize->setSuffix(tr(" px"));
    m_brushSize->setValue(m_brushRadius);
    m_brushSize->setToolTip(tr("Brush size (as seen here)"));
    brushLayout->addWidget(m_brushSize);
    m_brushColourButton = new QPushButton(m_brushRow);
    m_brushColourButton->setObjectName(QStringLiteral("BrushColour"));
    m_brushColourButton->setToolTip(tr("Paint colour (right-click the picture to take a colour from it)"));
    m_brushColourButton->setFixedWidth(36);
    brushLayout->addWidget(m_brushColourButton);
    m_undoEdit = new QPushButton(tr("Undo"), m_brushRow);
    m_undoEdit->setToolTip(tr("Take back the last brush stroke, erase or moved point"));
    m_undoEdit->setObjectName(QStringLiteral("UndoPictureEdit"));
    connect(m_undoEdit, &QPushButton::clicked, this, [this] { undoPictureEdit(); });
    brushLayout->addWidget(m_undoEdit);
    auto brushChanged = [this] {
        if (!m_updating)
            setBrush(character::BrushMode(m_brushKind->currentData().toInt()), m_brushSize->value(), m_brushColour);
    };
    connect(m_brushKind, &QComboBox::currentIndexChanged, this, brushChanged);
    connect(m_brushSize, &QDoubleSpinBox::valueChanged, this, brushChanged);
    connect(m_brushColourButton, &QPushButton::clicked, this, [this] {
        const QColor c = QColorDialog::getColor(m_brushColour, this, tr("Paint Colour"));
        if (c.isValid())
            setBrush(character::BrushMode::Paint, m_brushRadius, c);
    });
    form->addRow(tr("Fix"), m_brushRow); // brush, and Undo for every fix
    m_brushForm = form;
    m_role = new QComboBox(right);
    m_role->setObjectName(QStringLiteral("PictureRole"));
    m_role->addItem(tr("Not used"), QString());
    for (const character::PictureRole& r : character::pictureRoles())
        m_role->addItem(r.name, r.id);
    connect(m_role, &QComboBox::currentIndexChanged, this, [this] {
        if (!m_updating)
            setRole(current(), m_role->currentData().toString());
    });
    form->addRow(tr("This picture is"), m_role);
    m_scale = new QDoubleSpinBox(right);
    m_scale->setObjectName(QStringLiteral("PictureScale"));
    m_scale->setRange(20, 300);
    m_scale->setDecimals(0);
    m_scale->setSuffix(QStringLiteral(" %"));
    m_scale->setSingleStep(5);
    connect(m_scale, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        if (!m_updating)
            setScale(current(), v / 100.0);
    });
    form->addRow(tr("Size"), m_scale);
    auto* marks = new QHBoxLayout;
    m_markHint = new QLabel(right);
    m_markHint->setTextFormat(Qt::RichText);
    m_markHint->setObjectName(QStringLiteral("PictureMarkHint"));
    m_markHint->setWordWrap(true);
    marks->addWidget(m_markHint, 1);
    m_clearMarks = new QPushButton(tr("Clear Face"), right);
    m_clearMarks->setObjectName(QStringLiteral("ClearPictureMarks"));
    connect(m_clearMarks, &QPushButton::clicked, this, [this] { clearMarks(current()); });
    marks->addWidget(m_clearMarks);
    m_clearJoints = new QPushButton(tr("Clear Joints"), right);
    m_clearJoints->setObjectName(QStringLiteral("ClearPictureJoints"));
    connect(m_clearJoints, &QPushButton::clicked, this, [this] { clearJoints(current()); });
    marks->addWidget(m_clearJoints);
    m_findJoints = new QPushButton(tr("Find Joints"), right);
    m_findJoints->setObjectName(QStringLiteral("FindTPoseJoints"));
    m_findJoints->setToolTip(tr("For a picture drawn in a T-pose (arms straight out to the sides, from the front): "
                                "finds all the joints by itself"));
    connect(m_findJoints, &QPushButton::clicked, this, [this] {
        if (!findJoints(current()))
            m_markHint->setText(tr("This picture does not look like a T-pose (arms straight out to the sides, from "
                                   "the front, plain background). Click the joints instead."));
    });
    marks->addWidget(m_findJoints);
    form->addRow(tr("Marks"), marks);
    m_facing = new QComboBox(right);
    m_facing->setObjectName(QStringLiteral("PictureFacing"));
    m_facing->addItem(tr("The front"), 0);
    m_facing->addItem(tr("The side, facing right"), 1);
    m_facing->addItem(tr("The side, facing left"), -1);
    connect(m_facing, &QComboBox::currentIndexChanged, this, [this] {
        if (!m_updating)
            setFacing(current(), m_facing->currentData().toInt());
    });
    form->addRow(tr("Drawn from"), m_facing);
    m_tryMove = new QComboBox(right);
    m_tryMove->setObjectName(QStringLiteral("PictureTryMove"));
    m_tryMove->addItem(tr("Standing still"));
    m_tryMove->addItem(tr("Walking"));
    m_tryMove->addItem(tr("Waving"));
    m_tryMove->addItem(tr("Both arms up"));
    m_tryMove->addItem(tr("Bending the knees"));
    m_tryMove->setToolTip(tr("Try the joints: the picture moves as it will in the video"));
    connect(m_tryMove, &QComboBox::currentIndexChanged, this,
            [this](int i) { setTryMove(TryMove(std::clamp(i, 0, 4))); });
    form->addRow(tr("Try a move"), m_tryMove);
    m_moveTimer = new QTimer(this);
    m_moveTimer->setInterval(40);
    connect(m_moveTimer, &QTimer::timeout, m_preview, qOverload<>(&QWidget::update));
    rl->addLayout(form);
    split->addWidget(left);
    split->addWidget(right);
    split->setStretchFactor(1, 1);
    split->setSizes({300, 600});
    l->addWidget(split, 1);
    m_body = split;

    auto* statusRow = new QHBoxLayout;
    m_sharpenStatus = new QLabel(this);
    m_sharpenStatus->setObjectName(QStringLiteral("SharpenStatus"));
    m_sharpenStatus->setWordWrap(true);
    m_sharpenStatus->hide();
    statusRow->addWidget(m_sharpenStatus, 1);
    m_stopSharpen = new QPushButton(tr("Stop"), this);
    m_stopSharpen->setObjectName(QStringLiteral("StopSharpening"));
    m_stopSharpen->hide();
    connect(m_stopSharpen, &QPushButton::clicked, this, &PictureCharacterDialog::stopSharpening);
    statusRow->addWidget(m_stopSharpen);
    l->addLayout(statusRow);

    m_hint = new QLabel(this);
    m_hint->setObjectName(QStringLiteral("PictureCharacterHint"));
    m_hint->setWordWrap(true);
    l->addWidget(m_hint);

    auto* box = new QDialogButtonBox(this);
    m_ok = box->addButton(items.isEmpty() ? tr("Make Character") : tr("Save Pictures"), QDialogButtonBox::AcceptRole);
    m_ok->setObjectName(QStringLiteral("PictureCharacterOk"));
    m_ok->setProperty("primary", true);
    box->addButton(QDialogButtonBox::Cancel);
    connect(box, &QDialogButtonBox::accepted, this, &PictureCharacterDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    l->addWidget(box);

    refreshList();
    setCurrent(0);
}

PictureCharacterDialog::~PictureCharacterDialog()
{
    // Stop the upscaler before its files are removed.
    delete m_job;
    m_job = nullptr;
}

void PictureCharacterDialog::setDrawingFolder(const QString& folder)
{
    m_folder = folder;
    m_engine = draw::findDrawingEngine(folder);
    m_upscaler = draw::findUpscaler(folder);
    refreshList();
    refreshCurrent();
}

bool PictureCharacterDialog::canUpscaleWithAi() const { return !m_engine.isEmpty() && !m_upscaler.isEmpty(); }

QList<int> PictureCharacterDialog::smallPictures() const
{
    QList<int> out;
    for (int i = 0; i < m_items.size(); ++i) {
        const Item& item = m_items.at(i);
        if (!item.role.isEmpty() && !item.sharpened && draw::worthUpscaling(item.image))
            out << i;
    }
    return out;
}

bool PictureCharacterDialog::isSharpening() const { return m_job != nullptr; }

void PictureCharacterDialog::makeSharper(const QList<int>& indices)
{
    if (isSharpening())
        return;
    QList<int> todo;
    for (int i : indices) {
        if (i >= 0 && i < m_items.size() && !m_items.at(i).sharpened && draw::worthUpscaling(m_items.at(i).image) &&
            !todo.contains(i))
            todo << i;
    }
    m_queueTotal = int(todo.size());
    m_queueDone = 0;
    if (todo.isEmpty()) {
        endSharpening({});
        return;
    }
    if (!canUpscaleWithAi()) {
        for (int i : todo)
            sharpenDone(i, draw::simpleUpscale(m_items.at(i).image));
        endSharpening(tr("Made %n picture(s) bigger the simple way. For real AI sharpening, put an upscaler model "
                         "(for example RealESRGAN_x4plus_anime_6B.pth) in the \"upscale\" folder of the drawing "
                         "folder (%1).",
                         nullptr, m_queueTotal)
                          .arg(QDir::toNativeSeparators(m_folder)));
        return;
    }
    m_temp = std::make_unique<QTemporaryDir>();
    if (!m_temp->isValid()) {
        endSharpening(tr("No place for the upscaler's files."));
        return;
    }
    m_queue = todo;
    m_body->setEnabled(false);
    m_ok->setEnabled(false);
    m_stopSharpen->show();
    m_sharpenStatus->show();
    sharpenNext();
}

void PictureCharacterDialog::sharpenNext()
{
    if (m_queue.isEmpty()) {
        endSharpening(tr("Made %n picture(s) bigger and sharper.", nullptr, m_queueDone));
        return;
    }
    const int index = m_queue.first();
    m_sharpenStatus->setText(tr("Making picture %1 of %2 sharper (up to a minute each) …")
                                 .arg(m_queueDone + 1)
                                 .arg(m_queueTotal));
    const QString input = m_temp->filePath(QStringLiteral("in-%1.png").arg(index));
    const QString output = m_temp->filePath(QStringLiteral("out-%1.png").arg(index));
    if (!draw::upscaleInput(m_items.at(index).image).save(input, "PNG")) {
        endSharpening(tr("The picture could not be saved for the upscaler."));
        return;
    }
    m_job = new draw::DrawJob(m_engine, draw::upscaleArguments(m_upscaler, input, output), output, this);
    connect(m_job, &draw::DrawJob::finished, this, [this, index](const Status& result) {
        draw::DrawJob* job = m_job;
        m_job = nullptr;
        job->deleteLater();
        if (!result.ok()) {
            endSharpening(job->wasCancelled()
                              ? tr("Stopped. %n picture(s) were made sharper.", nullptr, m_queueDone)
                              : tr("The upscaler failed: %1").arg(result.error()));
            return;
        }
        sharpenDone(index, draw::withAlphaOf(QImage(job->outputFile()), m_items.at(index).image));
        ++m_queueDone;
        m_queue.removeFirst();
        sharpenNext();
    });
    m_job->start();
}

void PictureCharacterDialog::sharpenDone(int index, const QImage& image)
{
    if (image.isNull() || index < 0 || index >= m_items.size())
        return;
    Item& item = m_items[index];
    item.image = image;
    item.assetId.clear(); // a new picture for the project
    item.sharpened = true;
    refreshList();
    refreshCurrent();
}

void PictureCharacterDialog::endSharpening(const QString& message)
{
    m_queue.clear();
    m_temp.reset();
    m_body->setEnabled(true);
    m_stopSharpen->hide();
    m_sharpenStatus->setText(message);
    m_sharpenStatus->setVisible(!message.isEmpty());
    refreshList();
    refreshCurrent();
    emit sharpeningFinished();
}

void PictureCharacterDialog::stopSharpening()
{
    if (m_job)
        m_job->cancel();
}

bool PictureCharacterDialog::Item::isRigged() const
{
    return joints.size() == character::kRigJointCount;
}

void PictureCharacterDialog::setClickMode(ClickMode mode)
{
    m_clickMode = mode;
    if (m_clickModeBox->currentIndex() != int(mode))
        m_clickModeBox->setCurrentIndex(int(mode));
    refreshCurrent();
}

void PictureCharacterDialog::clickAt(const QPointF& fraction)
{
    switch (m_clickMode) {
    case ClickMode::Face: markAt(fraction); break;
    case ClickMode::Joints: markJointAt(fraction); break;
    case ClickMode::Erase: eraseAt(fraction); break;
    case ClickMode::Brush: brushAt({fraction}); break;
    }
}

void PictureCharacterDialog::markJointAt(const QPointF& fraction)
{
    const int i = current();
    if (i < 0)
        return;
    Item& item = m_items[i];
    // All marked: a click away from them changes nothing (drag one to move
    // it, or Clear Joints to start again, TD-052).
    if (item.joints.size() >= character::kRigJointCount)
        return;
    item.joints << QPointF(std::clamp(fraction.x(), 0.0, 1.0), std::clamp(fraction.y(), 0.0, 1.0));
    refreshList();
    refreshCurrent();
}

void PictureCharacterDialog::clearJoints(int index)
{
    if (index < 0 || index >= m_items.size())
        return;
    m_items[index].joints.clear();
    refreshList();
    refreshCurrent();
}

bool PictureCharacterDialog::findJoints(int index)
{
    if (index < 0 || index >= m_items.size())
        return false;
    const QList<QPointF> joints = character::findTPoseJoints(m_items.at(index).image);
    if (joints.isEmpty())
        return false;
    m_items[index].joints = joints;
    m_items[index].facing = 0;
    refreshList();
    refreshCurrent();
    return true;
}

void PictureCharacterDialog::setFacing(int index, int facing)
{
    if (index < 0 || index >= m_items.size())
        return;
    m_items[index].facing = std::clamp(facing, -1, 1);
    refreshCurrent();
}

bool PictureCharacterDialog::eraseAt(const QPointF& fraction)
{
    const int i = current();
    if (i < 0)
        return false;
    Item& item = m_items[i];
    const QPoint at(int(fraction.x() * item.image.width()), int(fraction.y() * item.image.height()));
    const QImage erased = character::eraseArea(item.image, at);
    if (erased.cacheKey() == item.image.cacheKey())
        return false;
    rememberPicture(i);
    item.image = erased;
    item.assetId.clear(); // a new picture for the project
    refreshList();
    refreshCurrent();
    return true;
}

void PictureCharacterDialog::setBrush(character::BrushMode mode, double screenRadius, const QColor& colour)
{
    m_brushMode = mode;
    m_brushRadius = std::clamp(screenRadius, 1.0, 80.0);
    if (colour.isValid())
        m_brushColour = colour;
    refreshCurrent();
}

void PictureCharacterDialog::rememberPicture(int index)
{
    m_nudging = -1;
    m_pictureUndo << PictureUndo{index, m_items.at(index)};
    while (m_pictureUndo.size() > 30)
        m_pictureUndo.removeFirst();
}

bool PictureCharacterDialog::brushAt(const QList<QPointF>& fractions, double radius)
{
    const int i = current();
    if (i < 0 || fractions.isEmpty())
        return false;
    Item& item = m_items[i];
    if (item.image.isNull())
        return false;
    if (radius < 0) {
        // The brush size is as seen on the preview.
        const QRectF shown = m_preview->pictureRect();
        radius = shown.width() > 0 ? m_brushRadius * item.image.width() / shown.width() : m_brushRadius;
    }
    QList<QPointF> points;
    for (const QPointF& f : fractions)
        points << QPointF(f.x() * item.image.width(), f.y() * item.image.height());
    const QImage changed = character::brushStroke(item.image, points, radius, m_brushMode, m_brushColour);
    if (changed == item.image)
        return false;
    rememberPicture(i);
    item.image = changed;
    item.assetId.clear(); // a new picture for the project
    refreshList();
    refreshCurrent();
    return true;
}

void PictureCharacterDialog::pickColourAt(const QPointF& fraction)
{
    const int i = current();
    if (i < 0)
        return;
    const QImage& image = m_items.at(i).image;
    const QPoint at(std::clamp(int(fraction.x() * image.width()), 0, image.width() - 1),
                    std::clamp(int(fraction.y() * image.height()), 0, image.height() - 1));
    const QColor c = image.pixelColor(at);
    if (c.alpha() < 20)
        return;
    QColor solid = c;
    solid.setAlpha(255);
    setBrush(character::BrushMode::Paint, m_brushRadius, solid);
}

bool PictureCharacterDialog::undoPictureEdit()
{
    while (!m_pictureUndo.isEmpty()) {
        const PictureUndo u = m_pictureUndo.takeLast();
        if (u.index < 0 || u.index >= m_items.size() || m_items.at(u.index).image.size() != u.item.image.size())
            continue; // the picture was removed or changed size
        // Its use and size may have changed since: those stay.
        Item restored = u.item;
        restored.role = m_items.at(u.index).role;
        restored.scale = m_items.at(u.index).scale;
        m_items[u.index] = restored;
        refreshList();
        setCurrent(u.index);
        refreshCurrent();
        return true;
    }
    return false;
}

QPointF PictureCharacterDialog::pointOf(int index, int handle) const
{
    if (index < 0 || index >= m_items.size())
        return {-1, -1};
    const Item& item = m_items.at(index);
    switch (handle) {
    case LeftEyeHandle: return item.leftEye;
    case RightEyeHandle: return item.rightEye;
    case MouthHandle: return item.mouth;
    default: return handle >= 0 && handle < item.joints.size() ? item.joints.at(handle) : QPointF(-1, -1);
    }
}

bool PictureCharacterDialog::nudgePoint(int handle, const QPointF& pixels)
{
    const int i = current();
    const QPointF at = pointOf(i, handle);
    const QRectF shown = m_preview->pictureRect();
    if (at.x() < 0 || shown.isEmpty())
        return false;
    const bool chained = m_nudging == handle && !m_pictureUndo.isEmpty() && m_pictureUndo.last().index == i;
    const QList<PictureUndo> keep = m_pictureUndo;
    if (!movePoint(handle, at + QPointF(pixels.x() / shown.width(), pixels.y() / shown.height())))
        return false;
    if (chained)
        m_pictureUndo = keep; // the step before the first nudge stays
    m_nudging = handle;
    return true;
}

bool PictureCharacterDialog::movePoint(int handle, const QPointF& fraction)
{
    const int i = current();
    if (i < 0 || pointOf(i, handle).x() < 0)
        return false;
    const QPointF to(std::clamp(fraction.x(), 0.0, 1.0), std::clamp(fraction.y(), 0.0, 1.0));
    if (pointOf(i, handle) == to)
        return false;
    rememberPicture(i);
    Item& item = m_items[i];
    switch (handle) {
    case LeftEyeHandle: item.leftEye = to; break;
    case RightEyeHandle: item.rightEye = to; break;
    case MouthHandle: item.mouth = to; break;
    default: item.joints[handle] = to; break;
    }
    // Left is the one more to the left on the picture.
    if (item.hasFace() && item.leftEye.x() > item.rightEye.x())
        std::swap(item.leftEye, item.rightEye);
    refreshList();
    refreshCurrent();
    return true;
}

void PictureCharacterDialog::setTryMove(TryMove move)
{
    m_move = move;
    if (m_tryMove->currentIndex() != int(move))
        m_tryMove->setCurrentIndex(int(move));
    m_moveStart = QDateTime::currentMSecsSinceEpoch();
    refreshCurrent();
}

QString PictureCharacterDialog::name() const { return m_name->text().trimmed(); }
void PictureCharacterDialog::setName(const QString& name) { m_name->setText(name); }

QString PictureCharacterDialog::nextFreeRole() const
{
    for (const char* r : {"stand", "walk", "run", "sit", "wave", "walk2", "run2", "cheer"}) {
        const QString role = QString::fromLatin1(r);
        if (std::none_of(m_items.begin(), m_items.end(), [&](const Item& i) { return i.role == role; }))
            return role;
    }
    return {};
}

int PictureCharacterDialog::addFiles(const QStringList& files)
{
    int added = 0;
    QStringList failed;
    for (const QString& file : files) {
        const QImage image = readImage(file);
        if (image.isNull()) {
            failed << QFileInfo(file).fileName();
            continue;
        }
        Item item;
        item.image = prepare(image);
        item.source = QFileInfo(file).fileName();
        item.role = nextFreeRole();
        // A T-pose picture gets its joints at once (TD-046).
        item.joints = character::findTPoseJoints(item.image);
        m_items << item;
        ++added;
    }
    refreshList();
    if (added > 0)
        setCurrent(int(m_items.size()) - added);
    if (!failed.isEmpty() && isVisible())
        QMessageBox::warning(this, windowTitle(), tr("These pictures could not be read:\n%1").arg(failed.join(u'\n')));
    return added;
}

void PictureCharacterDialog::addImage(const QImage& image, const QString& source)
{
    if (image.isNull())
        return;
    Item item;
    item.image = prepare(image);
    item.source = source;
    item.role = nextFreeRole();
    item.joints = character::findTPoseJoints(item.image); // TD-046
    m_items << item;
    refreshList();
    setCurrent(int(m_items.size()) - 1);
}

void PictureCharacterDialog::setOnline(const online::GeminiSettings& settings)
{
    m_online = settings;
    m_drawGemini->setVisible(settings.usable());
}

QString PictureCharacterDialog::geminiStatus() const { return m_sharpenStatus->text(); }

bool PictureCharacterDialog::drawWithGemini(const QString& description)
{
    if (isAskingGemini() || !m_online.usable() || description.trimmed().isEmpty())
        return false;
    // Taller than wide: a standing figure with its arms out.
    m_gemini = new online::GeminiJob(m_online, online::GeminiJob::Kind::Image,
                                     online::imageRequest(online::characterPrompt(description), QSize(4, 5)), this);
    connect(m_gemini, &online::GeminiJob::finished, this, [this, description](const Status& result) {
        online::GeminiJob* job = m_gemini;
        m_gemini = nullptr;
        const QImage image = job ? job->image() : QImage();
        if (job)
            job->deleteLater();
        m_drawGemini->setEnabled(true);
        if (!result.ok() || image.isNull()) {
            m_sharpenStatus->setText(result.ok() ? tr("Gemini gave no picture.") : result.error());
            m_sharpenStatus->show();
            emit geminiFinished(false);
            return;
        }
        addImage(image, tr("Gemini: %1").arg(description.simplified().left(40)));
        const bool rigged = m_items.last().isRigged();
        m_sharpenStatus->setText(rigged ? tr("Gemini drew it, and its joints were found: try a move.")
                                        : tr("Gemini drew it. Its joints were not found by themselves: mark them, "
                                             "or ask again."));
        m_sharpenStatus->show();
        emit geminiFinished(true);
    });
    m_drawGemini->setEnabled(false);
    m_sharpenStatus->setText(tr("Gemini is drawing the character… (usually under a minute)"));
    m_sharpenStatus->show();
    m_gemini->start();
    return true;
}

int PictureCharacterDialog::addSheet(const QString& file)
{
    const QImage sheet = readImage(file);
    if (sheet.isNull())
        return 0;
    const QImage cut = character::removeBackground(sheet);
    const QList<QRect> pieces = character::findPictures(cut);
    const bool hasStand = std::any_of(m_items.begin(), m_items.end(),
                                      [](const Item& i) { return i.role == character::kStandRole; });
    const int first = int(m_items.size());
    for (int i = 0; i < pieces.size(); ++i) {
        Item item;
        item.image = character::cropToContent(cut.copy(pieces.at(i)));
        item.source = tr("%1, picture %2").arg(QFileInfo(file).fileName()).arg(i + 1);
        item.role = (i == 0 && !hasStand) ? character::kStandRole : QString();
        m_items << item;
    }
    refreshList();
    if (!pieces.isEmpty())
        setCurrent(first);
    return int(pieces.size());
}

void PictureCharacterDialog::removeItem(int index)
{
    if (index < 0 || index >= m_items.size())
        return;
    m_items.removeAt(index);
    refreshList();
    setCurrent(std::min(index, int(m_items.size()) - 1));
}

int PictureCharacterDialog::current() const { return m_list->currentRow(); }

void PictureCharacterDialog::setCurrent(int index)
{
    m_list->setCurrentRow(index);
    refreshCurrent();
}

void PictureCharacterDialog::setRole(int index, const QString& role)
{
    if (index < 0 || index >= m_items.size())
        return;
    // A use belongs to one picture: the one that had it becomes unused.
    if (!role.isEmpty()) {
        for (Item& other : m_items) {
            if (other.role == role)
                other.role.clear();
        }
    }
    m_items[index].role = role;
    refreshList();
    refreshCurrent();
}

void PictureCharacterDialog::setScale(int index, double scale)
{
    if (index < 0 || index >= m_items.size())
        return;
    m_items[index].scale = std::clamp(scale, 0.2, 3.0);
}

void PictureCharacterDialog::markAt(const QPointF& fraction)
{
    const int i = current();
    if (i < 0)
        return;
    Item& item = m_items[i];
    const QPointF f(std::clamp(fraction.x(), 0.0, 1.0), std::clamp(fraction.y(), 0.0, 1.0));
    if (item.hasFace())
        return; // drag a mark to move it, or Clear Marks to start again (TD-052)
    if (item.leftEye.x() < 0) {
        item.leftEye = f;
        item.rightEye = item.mouth = QPointF(-1, -1);
    } else if (item.rightEye.x() < 0) {
        item.rightEye = f;
    } else {
        item.mouth = f;
        // Left is the one more to the left on the picture.
        if (item.leftEye.x() > item.rightEye.x())
            std::swap(item.leftEye, item.rightEye);
    }
    refreshList();
    refreshCurrent();
}

void PictureCharacterDialog::clearMarks(int index)
{
    if (index < 0 || index >= m_items.size())
        return;
    m_items[index].leftEye = m_items[index].rightEye = m_items[index].mouth = QPointF(-1, -1);
    refreshCurrent();
}

QList<PictureCharacterDialog::Item> PictureCharacterDialog::usedItems() const
{
    QList<Item> out;
    for (const Item& i : m_items) {
        if (!i.role.isEmpty())
            out << i;
    }
    return out;
}

QString PictureCharacterDialog::problem() const
{
    if (name().isEmpty())
        return tr("Give the character a name.");
    if (std::none_of(m_items.begin(), m_items.end(), [](const Item& i) { return i.role == character::kStandRole; }))
        return tr("Choose the standing picture (the main one).");
    for (const Item& i : m_items) {
        if (!i.role.isEmpty() && (i.leftEye.x() >= 0) != i.hasFace())
            return tr("Finish the face marks of \"%1\": click both eyes, then the mouth.").arg(i.source);
        if (!i.role.isEmpty() && !i.joints.isEmpty() && !i.isRigged())
            return tr("Finish the joints of \"%1\" (%2 of %3 marked), or clear them.")
                .arg(i.source)
                .arg(i.joints.size())
                .arg(character::kRigJointCount);
    }
    return {};
}

QString PictureCharacterDialog::hint() const { return m_hint->text(); }

QString PictureCharacterDialog::clickHint() const { return m_markHint->text(); }

QString PictureCharacterDialog::itemText(int index) const
{
    const Item& i = m_items.at(index);
    QString text = i.role.isEmpty() ? tr("Not used") : character::pictureRoleName(i.role);
    if (i.hasFace())
        text += QStringLiteral(" · ") + tr("face marked");
    if (i.sharpened)
        text += QStringLiteral(" · ") + tr("sharper");
    if (i.isRigged())
        text += QStringLiteral(" · ") + tr("bends");
    text += QStringLiteral("\n") + i.source;
    return text;
}

void PictureCharacterDialog::refreshList()
{
    m_updating = true;
    const int row = m_list->currentRow();
    m_list->clear();
    for (int i = 0; i < m_items.size(); ++i) {
        const QImage& img = m_items.at(i).image;
        auto* it = new QListWidgetItem(itemText(i), m_list);
        if (!img.isNull())
            it->setIcon(QIcon(QPixmap::fromImage(img.scaled(48, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation))));
        if (m_items.at(i).role.isEmpty())
            it->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
    }
    m_list->setCurrentRow(std::min(row, int(m_items.size()) - 1));
    m_updating = false;

    QStringList notes;
    const QString p = problem();
    if (!p.isEmpty())
        notes << p;
    int small = 0;
    for (const Item& i : m_items)
        small += (!i.role.isEmpty() && !i.sharpened && !character::isFaceRole(i.role) &&
                  i.image.height() < kSmallPicture)
                     ? 1
                     : 0;
    if (small > 0)
        notes << tr("%n picture(s) are small (under %1 pixels tall) and will look soft in a video: click \"Make All "
                    "Small Sharper\", or use bigger pictures (1000 pixels or more).",
                    nullptr, small)
                     .arg(kSmallPicture);
    if (std::none_of(m_items.begin(), m_items.end(), [](const Item& i) { return i.hasFace(); }) && !m_items.isEmpty())
        notes << tr("Mark the eyes and mouth on the standing picture so the character can blink and talk.");
    m_hint->setText(notes.join(QStringLiteral("  ")));
    m_ok->setEnabled(p.isEmpty() && !isSharpening());
    const QString how = canUpscaleWithAi()
                            ? tr("4× bigger with the AI upscaler (up to a minute per picture)")
                            : tr("4× bigger the simple way (no AI upscaler in the drawing folder)");
    m_sharpen->setToolTip(tr("Makes this picture %1. The face marks stay.").arg(how));
    m_sharpenAll->setToolTip(tr("Makes every used picture under %1 pixels tall %2.").arg(draw::kSharpEnough).arg(how));
    m_sharpenAll->setEnabled(!isSharpening() && !smallPictures().isEmpty());
}

void PictureCharacterDialog::refreshCurrent()
{
    const int i = current();
    const Item* item = (i >= 0 && i < m_items.size()) ? &m_items.at(i) : nullptr;
    m_preview->setItem(item);
    m_updating = true;
    m_role->setEnabled(item != nullptr);
    m_scale->setEnabled(item != nullptr);
    m_clearMarks->setEnabled(item && item->leftEye.x() >= 0);
    m_remove->setEnabled(item != nullptr);
    m_sharpen->setEnabled(item && !item->sharpened && draw::worthUpscaling(item->image) && !isSharpening());
    m_clearJoints->setEnabled(item && !item->joints.isEmpty());
    m_findJoints->setEnabled(item != nullptr);
    m_facing->setEnabled(item != nullptr && !character::isFaceRole(item ? item->role : QString()));
    m_facing->setCurrentIndex(item ? std::max(0, m_facing->findData(item->facing)) : 0);
    m_tryMove->setEnabled(item && item->isRigged());
    // The fix-up brush.
    const bool brushing = m_clickMode == ClickMode::Brush;
    m_brushForm->setRowVisible(m_brushRow, brushing || !m_pictureUndo.isEmpty());
    m_brushKind->setEnabled(brushing && item);
    m_brushSize->setEnabled(brushing && item);
    m_brushColourButton->setEnabled(brushing && item);
    m_brushKind->setCurrentIndex(std::max(0, m_brushKind->findData(int(m_brushMode))));
    m_brushSize->setValue(m_brushRadius);
    m_brushColourButton->setStyleSheet(QStringLiteral("background-color: %1;").arg(m_brushColour.name()));
    m_undoEdit->setEnabled(!m_pictureUndo.isEmpty());
    m_preview->brushing = brushing && item;
    m_preview->dragging = !item                              ? PicturePreview::Drag::None
                          : m_clickMode == ClickMode::Joints ? PicturePreview::Drag::Joints
                          : m_clickMode == ClickMode::Face   ? PicturePreview::Drag::Face
                                                             : PicturePreview::Drag::None;
    m_preview->brushRadius = m_brushRadius;
    // The moving preview.
    if (item && item->isRigged() && m_move != TryMove::None) {
        const Item copy = *item;
        const TryMove move = m_move;
        const qint64 start = m_moveStart;
        m_preview->drawMoving = [copy, move, start](QPainter& p, const QRectF& rect) {
            character::CharacterPicture pic;
            pic.joints = copy.joints;
            pic.facing = copy.facing;
            const double t = (QDateTime::currentMSecsSinceEpoch() - start) / 1000.0;
            character::Pose pose;
            const double s = std::sin(t * 2 * 3.141592653589793);
            switch (move) {
            case TryMove::Walk: {
                const double l = std::max(0.0, s), r = std::max(0.0, -s);
                pose.leftHip = 14 * l;
                pose.leftKnee = -24 * l;
                pose.rightHip = 14 * r;
                pose.rightKnee = -24 * r;
                pose.leftShoulder = (r - l) * 12;
                pose.rightShoulder = (l - r) * 12;
                pose.bodyOffset = QPointF(0, -std::abs(s) * rect.height() * 0.012);
                break;
            }
            case TryMove::Wave:
                pose.rightShoulder = 150;
                pose.rightElbow = -15 + 25 * std::sin(t * 8);
                pose.headTilt = -4;
                break;
            case TryMove::Cheer:
                pose.leftShoulder = pose.rightShoulder = 150 + 12 * std::sin(t * 7);
                break;
            case TryMove::Squat:
                pose.bodyOffset = QPointF(0, rect.height() * 0.1 * (1 - std::cos(t * 2.5)) / 2);
                pose.leftShoulder = pose.rightShoulder = 20 * (1 - std::cos(t * 2.5)) / 2;
                break;
            case TryMove::None: break;
            }
            character::paintRigged(p, copy.image, pic, rect, pose, {});
            return true;
        };
        m_moveTimer->start();
    } else {
        m_preview->drawMoving = nullptr;
        m_moveTimer->stop();
    }
    m_preview->update();
    m_role->setCurrentIndex(item ? std::max(0, m_role->findData(item->role)) : 0);
    m_scale->setValue(item ? item->scale * 100.0 : 100.0);
    m_updating = false;
    if (!item) {
        m_markHint->setText(tr("Add pictures to start."));
    } else if (m_clickMode == ClickMode::Brush) {
        m_markHint->setText(tr("Drag over the picture to fix it. <b>Mend</b> covers lines, spots and leftovers with "
                               "the colours around them; right-click takes a colour for painting."));
    } else if (m_clickMode == ClickMode::Erase) {
        m_markHint->setText(tr("Click background that was left inside the picture (for example between an arm and "
                               "the body) to clear it."));
    } else if (m_clickMode == ClickMode::Joints) {
        if (item->isRigged())
            m_markHint->setText(tr("Joints marked: the picture bends smoothly. Try a move below. A joint in the "
                                   "wrong place? <b>Drag it</b> where it belongs (Clear Joints starts again)."));
        else
            m_markHint->setText(tr("Click the <b>%1</b> (%2 of %3).")
                                    .arg(character::rigJointName(int(item->joints.size()), item->facing))
                                    .arg(item->joints.size() + 1)
                                    .arg(character::kRigJointCount));
    } else if (item->hasFace())
        m_markHint->setText(tr("Face marked. A mark in the wrong place? <b>Drag it</b> where it belongs (Clear Face "
                               "starts again)."));
    else if (item->leftEye.x() < 0)
        m_markHint->setText(tr("Click the first eye on the picture."));
    else if (item->rightEye.x() < 0)
        m_markHint->setText(tr("Now click the other eye."));
    else
        m_markHint->setText(tr("Now click the middle of the mouth."));
}

void PictureCharacterDialog::accept()
{
    if (!problem().isEmpty() || isSharpening())
        return;
    QDialog::accept();
}

void PictureCharacterDialog::reject()
{
    stopSharpening();
    QDialog::reject();
}

} // namespace cf::ui
