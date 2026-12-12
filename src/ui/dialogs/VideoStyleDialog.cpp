#include "ui/dialogs/VideoStyleDialog.h"

#include "core/scene/Lighting.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace cf::ui {

namespace {

/// A row of colour squares.
QPixmap swatches(const QList<QColor>& colors)
{
    constexpr int kSize = 22, kGap = 4;
    if (colors.isEmpty())
        return {};
    QPixmap pm(int(colors.size()) * (kSize + kGap) - kGap, kSize);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i < colors.size(); ++i) {
        p.setPen(QPen(QColor(0, 0, 0, 90), 1));
        p.setBrush(colors.at(i));
        p.drawRoundedRect(QRectF(i * (kSize + kGap) + 0.5, 0.5, kSize - 1, kSize - 1), 4, 4);
    }
    return pm;
}

QString shapeName(const QSize& s)
{
    if (!s.isValid() || s.isEmpty())
        return {};
    const double r = double(s.width()) / s.height();
    const QString kind = r < 0.9 ? QObject::tr("vertical") : r > 1.1 ? QObject::tr("wide") : QObject::tr("square");
    return QObject::tr("%1 × %2 (%3)").arg(s.width()).arg(s.height()).arg(kind);
}

QString lightName(const QString& id)
{
    for (const scene::LightingPreset& p : scene::lightingPresets()) {
        if (p.id == id)
            return p.name;
    }
    return id;
}

} // namespace

VideoStyleDialog::VideoStyleDialog(const QString& ffmpegPath, const style::VideoStyle& current,
                                   const QSize& projectSize, QWidget* parent)
    : QDialog(parent)
    , m_ffmpeg(ffmpegPath)
    , m_projectSize(projectSize)
    , m_style(current)
{
    setWindowTitle(tr("Style from Video"));
    setObjectName(QStringLiteral("VideoStyleDialog"));
    resize(620, 560);

    auto* l = new QVBoxLayout(this);
    auto* intro = new QLabel(tr("Choose a cartoon you like. The app watches it on this computer and takes its "
                                "<b>style</b>: colours, the clothes, skin and hair colours of its characters, the "
                                "light, how long shots last and whether the camera moves. Your story is then built "
                                "in that style, with your own characters and places: nothing of the video itself "
                                "is copied."),
                             this);
    intro->setWordWrap(true);
    intro->setTextFormat(Qt::RichText);
    l->addWidget(intro);

    auto* fileRow = new QHBoxLayout;
    m_choose = new QPushButton(tr("Choose Video…"), this);
    m_choose->setObjectName(QStringLiteral("ChooseStyleVideo"));
    connect(m_choose, &QPushButton::clicked, this, &VideoStyleDialog::chooseFile);
    fileRow->addWidget(m_choose);
    m_file = new QLabel(this);
    m_file->setObjectName(QStringLiteral("StyleVideoFile"));
    m_file->setTextInteractionFlags(Qt::TextSelectableByMouse);
    fileRow->addWidget(m_file, 1);
    l->addLayout(fileRow);

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("StyleStatus"));
    m_status->setWordWrap(true);
    l->addWidget(m_status);

    m_results = new QWidget(this);
    auto* form = new QFormLayout(m_results);
    form->setContentsMargins(0, 8, 0, 8);
    auto addRow = [&](const QString& label, QLabel*& value, const char* name) {
        value = new QLabel(m_results);
        value->setObjectName(QString::fromLatin1(name));
        value->setWordWrap(true);
        form->addRow(label, value);
    };
    addRow(tr("Colours"), m_palette, "StylePalette");
    addRow(tr("Clothes"), m_clothes, "StyleClothes");
    addRow(tr("Skin and hair"), m_people, "StylePeople");
    addRow(tr("Look"), m_look, "StyleLook");
    addRow(tr("Light"), m_light, "StyleLight");
    addRow(tr("Shots"), m_shots, "StyleShots");
    addRow(tr("Camera"), m_camera, "StyleCamera");
    l->addWidget(m_results);

    m_shape = new QCheckBox(this);
    m_shape->setObjectName(QStringLiteral("StyleUseShape"));
    l->addWidget(m_shape);

    auto* note = new QLabel(tr("The style is used when you make the storyboard (moment lengths) and build scenes "
                               "(colours, light, camera). Scenes built before keep their look until you build "
                               "again."),
                            this);
    note->setWordWrap(true);
    note->setProperty("hint", true);
    l->addWidget(note);
    l->addStretch();

    auto* box = new QDialogButtonBox(this);
    m_use = box->addButton(tr("Use This Style"), QDialogButtonBox::AcceptRole);
    m_use->setObjectName(QStringLiteral("UseStyle"));
    m_use->setProperty("primary", true);
    box->addButton(QDialogButtonBox::Cancel);
    connect(box, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &VideoStyleDialog::reject);
    l->addWidget(box);

    m_tick = new QTimer(this);
    m_tick->setInterval(250);
    connect(m_tick, &QTimer::timeout, this, [this] {
        if (m_seconds)
            setStatus(tr("Watching the video… %1 s").arg(int(m_seconds->load())));
    });
    connect(&m_watcher, &QFutureWatcher<Result<style::VideoStyle>>::finished, this, &VideoStyleDialog::onFinished);

    if (m_ffmpeg.isEmpty())
        setStatus(tr("FFmpeg is needed to watch videos. Set its location in Settings."));
    else if (m_style.isEmpty())
        setStatus(tr("Choose a video to begin."));
    else
        setStatus(tr("This is the style in use. Choose another video to change it."));
    m_shape->setChecked(!m_style.isEmpty() && style::projectSizeFor(m_style) != m_projectSize);
    refresh();
}

VideoStyleDialog::~VideoStyleDialog()
{
    if (m_cancel)
        *m_cancel = true;
    m_watcher.waitForFinished();
}

bool VideoStyleDialog::study(const QString& file)
{
    if (isStudying())
        return false;
    if (m_ffmpeg.isEmpty()) {
        setStatus(tr("FFmpeg is needed to watch videos. Set its location in Settings."));
        return false;
    }
    if (!QFileInfo(file).isFile()) {
        setStatus(tr("The video file was not found."));
        return false;
    }
    m_file->setText(QFileInfo(file).fileName());
    m_cancel = std::make_shared<std::atomic_bool>(false);
    m_seconds = std::make_shared<std::atomic<double>>(0.0);
    auto cancel = m_cancel;
    auto seconds = m_seconds;
    const QString ff = m_ffmpeg;
    m_watcher.setFuture(QtConcurrent::run([file, ff, cancel, seconds] {
        return style::analyzeVideo(file, ff, cancel.get(), [seconds](double s) { *seconds = s; });
    }));
    setStatus(tr("Watching the video…"));
    m_tick->start();
    refresh();
    return true;
}

bool VideoStyleDialog::isStudying() const { return m_watcher.isRunning(); }

bool VideoStyleDialog::useVideoShape() const
{
    return !m_style.isEmpty() && style::projectSizeFor(m_style) != m_projectSize && m_shape->isChecked();
}

void VideoStyleDialog::setUseVideoShape(bool use) { m_shape->setChecked(use); }

QString VideoStyleDialog::status() const { return m_status->text(); }

void VideoStyleDialog::reject()
{
    if (m_cancel)
        *m_cancel = true;
    m_watcher.waitForFinished();
    QDialog::reject();
}

void VideoStyleDialog::chooseFile()
{
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Choose a Cartoon Video"), QStandardPaths::writableLocation(QStandardPaths::MoviesLocation),
        tr("Videos (*.mp4 *.m4v *.mov *.mkv *.webm *.avi *.wmv *.gif);;All files (*)"));
    if (!file.isEmpty())
        study(file);
}

void VideoStyleDialog::onFinished()
{
    m_tick->stop();
    const Result<style::VideoStyle> r = m_watcher.result();
    if (!r.ok()) {
        setStatus(r.error());
        refresh();
        emit studied(false);
        return;
    }
    if (r.value().isEmpty()) {
        setStatus(tr("Nothing could be learned from this video. Try another one."));
        refresh();
        emit studied(false);
        return;
    }
    m_style = r.value();
    m_shape->setChecked(style::projectSizeFor(m_style) != m_projectSize);
    setStatus(tr("Done. This is what the app saw. Click Use This Style to use it for your story."));
    refresh();
    emit studied(true);
}

void VideoStyleDialog::refresh()
{
    const bool busy = isStudying();
    const bool have = !m_style.isEmpty();
    m_choose->setEnabled(!busy && !m_ffmpeg.isEmpty());
    m_use->setEnabled(!busy && have);
    m_results->setVisible(have);
    if (have && m_file->text().isEmpty())
        m_file->setText(m_style.source);

    const QSize shape = style::projectSizeFor(m_style);
    m_shape->setVisible(have && shape != m_projectSize);
    m_shape->setText(tr("Make the project's video this shape too: %1").arg(shapeName(shape)));
    if (!have)
        return;

    m_palette->setPixmap(swatches(m_style.palette));
    if (m_style.characterColors.isEmpty())
        m_clothes->setText(tr("Not found (the app's own colours are used)"));
    else
        m_clothes->setPixmap(swatches(m_style.characterColors));
    QList<QColor> people;
    if (m_style.skin.isValid())
        people << m_style.skin;
    if (m_style.hair.isValid())
        people << m_style.hair;
    if (people.isEmpty())
        m_people->setText(tr("Not found (the app's own colours are used)"));
    else
        m_people->setPixmap(swatches(people));
    m_look->setText(m_style.moodWords().join(QStringLiteral(", ")));
    m_light->setText(tr("Mostly %1").arg(lightName(m_style.light).toLower()));
    const QString pace = m_style.pace() == QLatin1String("fast")   ? tr("fast cuts")
                         : m_style.pace() == QLatin1String("slow") ? tr("slow shots")
                                                                    : tr("normal pace");
    m_shots->setText(tr("%n shot(s), about %1 s each (%2) in %3 s of video", nullptr, int(m_style.shots.size()))
                         .arg(m_style.averageShotSeconds(), 0, 'f', 1)
                         .arg(pace)
                         .arg(int(std::lround(m_style.seconds))));
    m_camera->setText(m_style.stillCamera ? tr("Mostly still: scenes keep the camera still")
                                          : tr("Moves: scenes get gentle camera moves"));
}

void VideoStyleDialog::setStatus(const QString& text) { m_status->setText(text); }

} // namespace cf::ui
