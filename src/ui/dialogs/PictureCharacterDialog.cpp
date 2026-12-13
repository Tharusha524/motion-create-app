#include "ui/dialogs/PictureCharacterDialog.h"

#include "core/character/CharacterPictures.h"
#include "core/draw/Drawing.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSplitter>
#include <QStandardPaths>
#include <QTemporaryDir>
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
        setMinimumSize(260, 320);
        setCursor(Qt::CrossCursor);
    }
    void setItem(const PictureCharacterDialog::Item* item)
    {
        m_item = item;
        update();
    }
    std::function<void(const QPointF&)> clicked;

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
        p.drawImage(r, m_item->image);
        auto mark = [&](const QPointF& f, const QColor& c, const QString& label) {
            if (f.x() < 0)
                return;
            const QPointF at(r.left() + f.x() * r.width(), r.top() + f.y() * r.height());
            p.setPen(QPen(Qt::white, 2));
            p.setBrush(c);
            p.drawEllipse(at, 6, 6);
            p.setPen(c.darker(150));
            p.drawText(at + QPointF(9, 4), label);
        };
        mark(m_item->leftEye, QColor(40, 140, 255), tr("eye"));
        mark(m_item->rightEye, QColor(40, 140, 255), tr("eye"));
        mark(m_item->mouth, QColor(235, 70, 90), tr("mouth"));
    }
    void mousePressEvent(QMouseEvent* event) override
    {
        const QRectF r = pictureRect();
        if (event->button() != Qt::LeftButton || !r.contains(event->position()) || !clicked)
            return;
        clicked(QPointF((event->position().x() - r.left()) / r.width(), (event->position().y() - r.top()) / r.height()));
    }

private:
    const PictureCharacterDialog::Item* m_item = nullptr;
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
    resize(900, 640);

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
    m_preview->clicked = [this](const QPointF& f) { markAt(f); };
    rl->addWidget(m_preview, 1);
    auto* form = new QFormLayout;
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
    m_markHint->setObjectName(QStringLiteral("PictureMarkHint"));
    m_markHint->setWordWrap(true);
    marks->addWidget(m_markHint, 1);
    m_clearMarks = new QPushButton(tr("Clear Marks"), right);
    m_clearMarks->setObjectName(QStringLiteral("ClearPictureMarks"));
    connect(m_clearMarks, &QPushButton::clicked, this, [this] { clearMarks(current()); });
    marks->addWidget(m_clearMarks);
    form->addRow(tr("Face"), marks);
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
    if (item.leftEye.x() < 0 || item.hasFace()) {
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
    }
    return {};
}

QString PictureCharacterDialog::hint() const { return m_hint->text(); }

QString PictureCharacterDialog::itemText(int index) const
{
    const Item& i = m_items.at(index);
    QString text = i.role.isEmpty() ? tr("Not used") : character::pictureRoleName(i.role);
    if (i.hasFace())
        text += QStringLiteral(" · ") + tr("face marked");
    if (i.sharpened)
        text += QStringLiteral(" · ") + tr("sharper");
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
    m_role->setCurrentIndex(item ? std::max(0, m_role->findData(item->role)) : 0);
    m_scale->setValue(item ? item->scale * 100.0 : 100.0);
    m_updating = false;
    if (!item)
        m_markHint->setText(tr("Add pictures to start."));
    else if (item->hasFace())
        m_markHint->setText(tr("Face marked. Click again to mark it anew."));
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
