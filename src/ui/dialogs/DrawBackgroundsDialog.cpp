#include "ui/dialogs/DrawBackgroundsDialog.h"

#include "core/story/StoryCheck.h"
#include "core/story/StoryParser.h"

#include <QComboBox>
#include <QDateTime>
#include <QDebug>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

namespace cf::ui {

namespace {

constexpr int kThumbHeight = 54;

QString sceneTitle(const story::StoryScene& s, int index)
{
    return s.title.isEmpty() ? QObject::tr("Scene %1").arg(index + 1)
                             : QObject::tr("Scene %1: %2").arg(index + 1).arg(s.title);
}

} // namespace

DrawBackgroundsDialog::DrawBackgroundsDialog(const QString& folder, const QString& modelId,
                                             const QList<story::StoryScene>& scenes, const style::VideoStyle& style,
                                             const QSizeF& videoSize, const QString& workFolder,
                                             ImportPicture importPicture, QWidget* parent)
    : DrawBackgroundsDialog(Kind::Backgrounds, folder, modelId, scenes, style, videoSize, workFolder,
                            std::move(importPicture), parent)
{
}

DrawBackgroundsDialog::DrawBackgroundsDialog(Kind kind, const QString& folder, const QString& modelId,
                                             const QList<story::StoryScene>& scenes, const style::VideoStyle& style,
                                             const QSizeF& videoSize, const QString& workFolder,
                                             ImportPicture importPicture, QWidget* parent)
    : QDialog(parent)
    , m_kind(kind)
    , m_folder(folder)
    , m_wantedModel(modelId)
    , m_scenes(scenes)
    , m_style(style)
    , m_videoSize(videoSize)
    , m_work(workFolder)
    , m_import(std::move(importPicture))
{
    const bool things = kind == Kind::Things;
    if (things) {
        for (const story::StoryScene& s : m_scenes) {
            for (const QString& t : story::thingsToShow(s)) {
                if (!m_things.contains(t))
                    m_things << t;
            }
        }
    }
    setWindowTitle(things ? tr("Draw Things") : tr("Draw Backgrounds"));
    setObjectName(things ? QStringLiteral("DrawThingsDialog") : QStringLiteral("DrawBackgroundsDialog"));
    resize(680, 600);

    auto* l = new QVBoxLayout(this);
    const QString styled = style.isEmpty() ? QString() : tr(" in the colours of your video style");
    auto* intro = new QLabel(
        things ? tr("An AI drawing model on this computer draws each ticked thing the story names (a biscuit "
                    "packet, a cup …) as a cartoon picture%1, cut out from its background. It is drawn once and "
                    "used in every scene that names it; characters can hold it. Things not drawn are simple "
                    "coloured shapes. Drawing takes from a few seconds to a few minutes a picture.")
                     .arg(styled)
               : tr("An AI drawing model on this computer draws a new background picture for each ticked scene: "
                    "the place the scene is in, as an empty cartoon background%1. Characters are added on top when "
                    "the scenes are built. Drawing takes from a few seconds to a few minutes a picture, depending "
                    "on the computer.")
                     .arg(style.isEmpty() ? QString() : tr(" in the colours and light of your video style")),
        this);
    intro->setWordWrap(true);
    l->addWidget(intro);

    auto* form = new QFormLayout;
    auto* folderRow = new QHBoxLayout;
    m_folderEdit = new QLineEdit(m_folder, this);
    m_folderEdit->setObjectName(QStringLiteral("DrawingFolder"));
    connect(m_folderEdit, &QLineEdit::editingFinished, this, [this] { setFolder(m_folderEdit->text()); });
    folderRow->addWidget(m_folderEdit, 1);
    auto* browse = new QPushButton(tr("Choose…"), this);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Drawing Folder"), m_folder);
        if (!dir.isEmpty())
            setFolder(dir);
    });
    folderRow->addWidget(browse);
    form->addRow(tr("Drawing folder"), folderRow);
    m_model = new QComboBox(this);
    m_model->setObjectName(QStringLiteral("DrawingModel"));
    connect(m_model, &QComboBox::currentIndexChanged, this, [this] {
        refreshTools();
        refreshScenes();
    });
    form->addRow(tr("Model"), m_model);
    m_tools = new QLabel(this);
    m_tools->setObjectName(QStringLiteral("DrawingTools"));
    m_tools->setWordWrap(true);
    m_tools->setTextFormat(Qt::RichText);
    m_tools->setOpenExternalLinks(false);
    form->addRow(QString(), m_tools);
    l->addLayout(form);

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("DrawScenes"));
    m_list->setIconSize(QSize(kThumbHeight * 16 / 9, kThumbHeight));
    connect(m_list, &QListWidget::itemChanged, this, [this] { refreshButtons(); });
    l->addWidget(m_list, 1);

    m_progress = new QProgressBar(this);
    m_progress->setObjectName(QStringLiteral("DrawProgress"));
    m_progress->setRange(0, 100);
    m_progress->setValue(0);
    m_progress->setVisible(false);
    l->addWidget(m_progress);
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("DrawStatus"));
    m_status->setWordWrap(true);
    l->addWidget(m_status);

    auto* actions = new QHBoxLayout;
    m_draw = new QPushButton(tr("Draw"), this);
    m_draw->setObjectName(QStringLiteral("DrawStart"));
    m_draw->setProperty("primary", true);
    connect(m_draw, &QPushButton::clicked, this, &DrawBackgroundsDialog::startDrawing);
    actions->addWidget(m_draw);
    m_stop = new QPushButton(tr("Stop"), this);
    m_stop->setObjectName(QStringLiteral("DrawStop"));
    connect(m_stop, &QPushButton::clicked, this, &DrawBackgroundsDialog::stop);
    actions->addWidget(m_stop);
    m_simple = new QPushButton(things ? tr("Use Simple Shapes") : tr("Use Simple Backgrounds"), this);
    m_simple->setObjectName(QStringLiteral("DrawSimple"));
    m_simple->setToolTip(things ? tr("The ticked things go back to simple coloured shapes.")
                                : tr("The ticked scenes go back to the app's own shapes."));
    connect(m_simple, &QPushButton::clicked, this, &DrawBackgroundsDialog::useSimpleBackgrounds);
    actions->addWidget(m_simple);
    actions->addStretch();
    l->addLayout(actions);

    auto* box = new QDialogButtonBox(this);
    m_use = box->addButton(things ? tr("Use Pictures") : tr("Use Backgrounds"), QDialogButtonBox::AcceptRole);
    m_use->setObjectName(QStringLiteral("DrawUse"));
    box->addButton(QDialogButtonBox::Cancel);
    connect(box, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &DrawBackgroundsDialog::reject);
    l->addWidget(box);

    setFolder(folder);
}

DrawBackgroundsDialog::~DrawBackgroundsDialog()
{
    if (m_job) {
        m_job->disconnect(this);
        delete m_job; // stops the program
    }
    if (m_gemini) {
        m_gemini->disconnect(this);
        delete m_gemini; // stops the request
    }
}

namespace {
const QString kGeminiId = QStringLiteral("gemini");
} // namespace

void DrawBackgroundsDialog::setOnline(const online::GeminiSettings& settings)
{
    m_online = settings;
    setFolder(m_folder);
}

bool DrawBackgroundsDialog::usingGemini() const { return m_model->currentData().toString() == kGeminiId; }

draw::DrawingModel DrawBackgroundsDialog::currentModel() const
{
    if (usingGemini()) {
        draw::DrawingModel online;
        online.side = 1024; // Gemini draws about 1K pictures
        return online;
    }
    const int i = m_model->currentIndex();
    return i >= 0 && i < m_models.size() ? m_models.at(i) : draw::DrawingModel{};
}

void DrawBackgroundsDialog::setFolder(const QString& folder)
{
    m_folder = folder.trimmed();
    if (m_folderEdit->text() != m_folder)
        m_folderEdit->setText(m_folder);
    m_models = draw::findDrawingModels(m_folder);
    m_engine = draw::findDrawingEngine(m_folder);
    const QString wanted = m_model->count() > 0 ? modelId() : m_wantedModel;
    {
        const QSignalBlocker block(m_model);
        m_model->clear();
        for (const draw::DrawingModel& m : m_models)
            m_model->addItem(m.name, m.id);
        // Last, so the local models keep their places (TD-053).
        if (m_online.usable())
            m_model->addItem(tr("Gemini online (%1)").arg(m_online.imageModel), kGeminiId);
        const int i = m_model->findData(wanted);
        m_model->setCurrentIndex(i >= 0 ? i : 0);
    }
    refreshTools();
    refreshScenes();
}

QString DrawBackgroundsDialog::modelId() const { return m_model->currentData().toString(); }

bool DrawBackgroundsDialog::canDraw() const
{
    if (usingGemini())
        return m_online.usable();
    return !m_engine.isEmpty() && m_model->currentIndex() >= 0 && m_model->currentIndex() < m_models.size();
}

void DrawBackgroundsDialog::refreshTools()
{
    QStringList lines;
    if (usingGemini()) {
        m_tools->setText(tr("<b>Gemini online</b> (%1): pictures in seconds. It needs the internet, may cost money "
                            "on your Google account, and the words describing each picture are sent to Google.")
                             .arg(m_online.imageModel.toHtmlEscaped()));
        refreshButtons();
        return;
    }
    if (m_engine.isEmpty())
        lines << tr("<b>Drawing program not found.</b> Put stable-diffusion.cpp's <i>sd-cli.exe</i> (with its DLL "
                    "files) in an <i>engine</i> folder inside the drawing folder.");
    if (m_models.isEmpty())
        lines << tr("<b>No drawing model found.</b> Put an image model (.gguf or .safetensors, for example SD-Turbo) "
                    "in a sub-folder of the drawing folder.");
    const int i = m_model->currentIndex();
    if (i >= 0 && i < m_models.size()) {
        const draw::DrawingModel& m = m_models.at(i);
        const QSize size = requestFor(0, m).size;
        lines << tr("Licence: %1 · %2 · pictures of %3 × %4, %n step(s)", nullptr, m.steps)
                     .arg(m.licence.toHtmlEscaped(), QLocale().formattedDataSize(m.sizeBytes))
                     .arg(size.width())
                     .arg(size.height());
    }
    m_tools->setText(lines.join(QStringLiteral("<br>")));
    refreshButtons();
}

QString DrawBackgroundsDialog::placeFor(const story::StoryScene& scene) const
{
    QString place = story::placeForText(scene.title);
    for (int i = 0; place.isEmpty() && i < scene.beats.size(); ++i)
        place = story::placeForText(scene.beats.at(i).text);
    return place;
}

QString DrawBackgroundsDialog::lightFor(const story::StoryScene& scene) const
{
    if (!scene.light.isEmpty())
        return scene.light;
    if (!m_style.isEmpty())
        return m_style.light;
    if (scene.setting == QLatin1String("night"))
        return QStringLiteral("night");
    if (scene.setting == QLatin1String("room"))
        return QStringLiteral("indoor");
    if (scene.setting == QLatin1String("park") || scene.setting == QLatin1String("beach"))
        return QStringLiteral("day");
    return {};
}

int DrawBackgroundsDialog::entryCount() const
{
    return m_kind == Kind::Things ? int(m_things.size()) : int(m_scenes.size());
}

QString DrawBackgroundsDialog::entryTitle(int index) const
{
    if (m_kind == Kind::Things)
        return m_things.value(index);
    return sceneTitle(m_scenes.at(index), index);
}

QString DrawBackgroundsDialog::pictureBefore(int index) const
{
    if (m_kind == Kind::Backgrounds)
        return m_scenes.at(index).picture;
    for (const story::StoryScene& s : m_scenes) {
        if (const QString id = story::thingPicture(s, m_things.value(index)); !id.isEmpty())
            return id;
    }
    return {};
}

draw::DrawRequest DrawBackgroundsDialog::requestFor(int index, const draw::DrawingModel& model) const
{
    if (m_kind == Kind::Things)
        return draw::thingRequest(m_things.value(index), m_style, model.side);
    if (index < 0 || index >= m_scenes.size())
        return draw::backgroundRequest({}, {}, {}, m_style, m_videoSize, model.side);
    const story::StoryScene& s = m_scenes.at(index);
    return draw::backgroundRequest(placeFor(s), s.setting, lightFor(s), m_style, m_videoSize, model.side);
}

QString DrawBackgroundsDialog::noun(int n) const
{
    return m_kind == Kind::Things ? tr("%n thing(s)", nullptr, n) : tr("%n background(s)", nullptr, n);
}

QString DrawBackgroundsDialog::promptFor(int scene) const
{
    if (scene < 0 || scene >= entryCount())
        return {};
    return requestFor(scene, currentModel()).prompt;
}

QHash<QString, QString> DrawBackgroundsDialog::thingChanges() const
{
    QHash<QString, QString> out;
    if (m_kind != Kind::Things)
        return out;
    for (auto it = m_changes.cbegin(); it != m_changes.cend(); ++it)
        out.insert(m_things.value(it.key()), it.value());
    return out;
}

void DrawBackgroundsDialog::refreshScenes()
{
    QList<bool> checked;
    for (int i = 0; i < m_list->count(); ++i)
        checked << (m_list->item(i)->checkState() == Qt::Checked);
    const QSignalBlocker block(m_list);
    m_list->clear();
    const bool things = m_kind == Kind::Things;
    for (int i = 0; i < entryCount(); ++i) {
        const QString before = pictureBefore(i);
        const QString picture = m_changes.contains(i) ? m_changes.value(i) : before;
        QString state;
        if (i == m_current)
            state = tr("drawing…");
        else if (!picture.isEmpty())
            state = m_changes.contains(i) ? tr("new picture") : tr("drawn before");
        else
            state = things ? tr("simple shape") : tr("simple background");
        QString text;
        if (things) {
            text = tr("%1\n%2").arg(entryTitle(i), state);
        } else {
            const QString place = placeFor(m_scenes.at(i));
            text = tr("%1\n%2 · %3").arg(entryTitle(i), place.isEmpty() ? tr("place from its background") : place,
                                         state);
        }
        auto* item = new QListWidgetItem(text, m_list);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsSelectable);
        // Things drawn before start unticked; every scene starts ticked.
        const bool tick = i < checked.size() ? checked.at(i) : !(things && !before.isEmpty());
        item->setCheckState(tick ? Qt::Checked : Qt::Unchecked);
        item->setToolTip(tr("The model is asked for: %1").arg(promptFor(i)));
        if (m_previews.contains(i) && !m_changes.value(i).isEmpty())
            item->setIcon(QIcon(QPixmap::fromImage(m_previews.value(i).scaledToHeight(kThumbHeight,
                                                                                         Qt::SmoothTransformation))));
    }
    refreshButtons();
}

void DrawBackgroundsDialog::refreshButtons()
{
    int ticked = 0;
    for (int i = 0; i < m_list->count(); ++i)
        ticked += m_list->item(i)->checkState() == Qt::Checked ? 1 : 0;
    const bool busy = isDrawing();
    m_draw->setEnabled(!busy && canDraw() && ticked > 0);
    m_stop->setEnabled(busy);
    m_simple->setEnabled(!busy && ticked > 0);
    m_use->setEnabled(!busy && !m_changes.isEmpty());
    m_model->setEnabled(!busy);
    m_folderEdit->setEnabled(!busy);
    m_list->setEnabled(!busy);
}

void DrawBackgroundsDialog::setSceneChecked(int scene, bool checked)
{
    if (scene >= 0 && scene < m_list->count())
        m_list->item(scene)->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
}

bool DrawBackgroundsDialog::startDrawing()
{
    if (isDrawing() || !canDraw())
        return false;
    m_queue.clear();
    for (int i = 0; i < m_list->count(); ++i) {
        if (m_list->item(i)->checkState() == Qt::Checked)
            m_queue << i;
    }
    if (m_queue.isEmpty())
        return false;
    if (!QDir().mkpath(m_work)) {
        finish(tr("The folder for drawing (%1) could not be made.").arg(QDir::toNativeSeparators(m_work)), false);
        return false;
    }
    m_done = 0;
    m_failed = 0;
    m_progress->setVisible(true);
    drawNext();
    return true;
}

void DrawBackgroundsDialog::drawNext()
{
    const int total = m_done + m_failed + int(m_queue.size()) + (m_tries > 0 ? 1 : 0);
    if (m_tries == 0 && m_queue.isEmpty()) {
        m_current = -1;
        if (m_failed == 0)
            finish(tr("%1 drawn. Click %2, then Build Scenes to see them.")
                       .arg(noun(m_done), m_use->text().remove(QLatin1Char('&'))),
                   true);
        else
            finish(tr("%1 of %2 drawn; %3").arg(m_done).arg(noun(total)).arg(m_status->text()), m_done > 0);
        return;
    }
    if (m_tries == 0)
        m_current = m_queue.takeFirst();
    const draw::DrawingModel model = currentModel();
    draw::DrawRequest request = requestFor(m_current, model);
    request.seed = (request.seed + quint32(m_tries) * 7919u) & 0x7fffffff; // another try: another picture
    const QString out = QDir(m_work).filePath(
        QStringLiteral("%1-%2.png").arg(m_kind == Kind::Things ? QStringLiteral("thing") : QStringLiteral("scene"))
            .arg(m_current + 1));
    if (usingGemini()) {
        // The same words, sent to Gemini (TD-053); what to leave out is said
        // in words, as Gemini has no separate negative prompt.
        QString prompt = request.prompt;
        if (!request.negative.isEmpty())
            prompt += QStringLiteral(". Do not show: %1.").arg(request.negative);
        m_gemini = new online::GeminiJob(m_online, online::GeminiJob::Kind::Image,
                                         online::imageRequest(prompt, request.size), this);
        connect(m_gemini, &online::GeminiJob::finished, this, [this, out](const Status& result) {
            online::GeminiJob* job = m_gemini;
            m_gemini = nullptr;
            const bool cancelled = job && job->wasCancelled();
            Status st = result;
            if (st.ok() && job && !job->image().save(out, "PNG"))
                st = Status::failure(tr("The picture could not be saved."));
            if (job)
                job->deleteLater();
            handlePicture(st, out, cancelled, {});
        });
        m_status->setText(tr("Gemini is drawing %1 (%2 of %3)…")
                              .arg(entryTitle(m_current))
                              .arg(m_done + m_failed + 1)
                              .arg(total));
        m_progress->setValue(int(100.0 * (m_done + m_failed) / std::max(1, total)));
        refreshScenes();
        m_gemini->start();
        return;
    }
    m_job = new draw::DrawJob(m_engine, model, request, out, this);
    connect(m_job, &draw::DrawJob::progress, this, [this, total](int step, int steps) {
        const double part = steps > 0 ? double(step) / steps : 0.0;
        m_progress->setValue(int(100.0 * (m_done + m_failed + part) / std::max(1, total)));
    });
    connect(m_job, &draw::DrawJob::finished, this, &DrawBackgroundsDialog::pictureDone);
    m_status->setText(tr("Drawing %1 (%2 of %3)… The first picture also loads the model.")
                          .arg(entryTitle(m_current))
                          .arg(m_done + m_failed + 1)
                          .arg(total));
    m_progress->setValue(int(100.0 * (m_done + m_failed) / std::max(1, total)));
    refreshScenes();
    m_job->start();
}

void DrawBackgroundsDialog::pictureDone(const Status& result)
{
    draw::DrawJob* job = m_job;
    m_job = nullptr;
    const bool cancelled = job && job->wasCancelled();
    const QString file = job ? job->outputFile() : QString();
    const QStringList lines = job ? job->lastLines() : QStringList();
    if (job)
        job->deleteLater();
    handlePicture(result, file, cancelled, lines);
}

void DrawBackgroundsDialog::handlePicture(const Status& result, const QString& file, bool cancelled,
                                          const QStringList& lines)
{
    if (cancelled) {
        m_queue.clear();
        m_current = -1;
        m_tries = 0;
        finish(tr("Stopped. Drawn before that: %1.").arg(noun(m_done)), m_done > 0);
        return;
    }
    if (!result.ok()) {
        ++m_failed;
        m_tries = 0;
        m_status->setText(result.error());
        qWarning().noquote() << "Drawing failed:" << result.error() << "\n" << lines.join(u'\n');
        drawNext();
        return;
    }
    // A thing is cut out from its plain background; when none is left (the
    // model drew a whole scene), it is drawn once more with another seed.
    QImage drawn(file);
    if (m_kind == Kind::Things) {
        drawn = draw::thingPicture(drawn);
        if (drawn.isNull()) {
            QFile::remove(file);
            if (++m_tries < 2) {
                drawNext();
                return;
            }
            m_tries = 0;
            ++m_failed;
            m_status->setText(tr("No clear %1 could be cut out of the drawings; it stays a simple shape.")
                                  .arg(entryTitle(m_current)));
            drawNext();
            return;
        }
    }
    m_tries = 0;
    // The picture takes the style's colours, then joins the project.
    const QImage fitted = draw::fitToStyle(drawn, m_style);
    const QString finished = QDir(m_work).filePath(
        QStringLiteral("%1-%2.png").arg(m_current + 1).arg(QDateTime::currentMSecsSinceEpoch()));
    Result<QString> asset = Status::failure(tr("The picture could not be saved."));
    if (!fitted.isNull() && fitted.save(finished))
        asset = m_import ? m_import(finished) : Result<QString>(Status::failure(tr("Pictures cannot be added.")));
    QFile::remove(file);
    QFile::remove(finished);
    if (!asset.ok()) {
        ++m_failed;
        m_status->setText(asset.error());
    } else {
        ++m_done;
        m_changes.insert(m_current, asset.value());
        m_previews.insert(m_current, fitted);
    }
    drawNext();
}

void DrawBackgroundsDialog::stop()
{
    if (m_job)
        m_job->cancel();
    if (m_gemini)
        m_gemini->cancel();
}

void DrawBackgroundsDialog::useSimpleBackgrounds()
{
    if (isDrawing())
        return;
    int n = 0;
    for (int i = 0; i < m_list->count(); ++i) {
        if (m_list->item(i)->checkState() != Qt::Checked)
            continue;
        const QString now = m_changes.contains(i) ? m_changes.value(i) : pictureBefore(i);
        if (now.isEmpty())
            continue;
        if (pictureBefore(i).isEmpty())
            m_changes.remove(i); // only drawn here: forget it
        else
            m_changes.insert(i, QString());
        ++n;
    }
    if (m_kind == Kind::Things)
        m_status->setText(n > 0 ? tr("%n thing(s) will be simple shapes. Click Use Pictures.", nullptr, n)
                                : tr("The ticked things are simple shapes already."));
    else
        m_status->setText(n > 0 ? tr("%n scene(s) will use the simple background. Click Use Backgrounds.", nullptr, n)
                                : tr("The ticked scenes already use the simple background."));
    refreshScenes();
}

void DrawBackgroundsDialog::finish(const QString& text, bool ok)
{
    m_status->setText(text);
    m_progress->setVisible(false);
    refreshScenes();
    emit drawingFinished(ok);
}

QString DrawBackgroundsDialog::status() const { return m_status->text(); }

void DrawBackgroundsDialog::reject()
{
    if (isDrawing()) {
        if (QMessageBox::question(this, windowTitle(), tr("Stop drawing and close?")) != QMessageBox::Yes)
            return;
        if (m_job) {
            m_job->disconnect(this);
            m_job->cancel();
            delete m_job;
        }
        if (m_gemini) {
            m_gemini->disconnect(this);
            m_gemini->cancel();
            delete m_gemini;
        }
    }
    QDialog::reject();
}

} // namespace cf::ui
