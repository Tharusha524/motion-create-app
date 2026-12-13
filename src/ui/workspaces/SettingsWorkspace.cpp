#include "ui/workspaces/SettingsWorkspace.h"

#include "ui/online/OnlineAiPanel.h"

#include "core/settings/AppSettings.h"
#include "core/render/Ffmpeg.h"
#include "ui/audio/RecognitionPanel.h"
#include "ui/story/StoryWriterPanel.h"
#include "ui/audio/VoicesPanel.h"
#include "ui/Icons.h"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QVBoxLayout>

namespace cf::ui {

SettingsWorkspace::SettingsWorkspace(AppSettings& settings, VoiceService* voices, QWidget* parent,
                                     StoryWriterService* writer)
    : Workspace(QStringLiteral("settings"), tr("Settings"), loadIcon(QStringLiteral("settings")), parent)
    , m_settings(settings)
{
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* content = new QWidget(scroll);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(40, 32, 40, 32);
    layout->setSpacing(16);

    auto* title = new QLabel(tr("Settings"), content);
    title->setObjectName(QStringLiteral("Heading"));
    layout->addWidget(title);
    auto* subtitle = new QLabel(tr("Changes are applied and saved immediately."), content);
    subtitle->setObjectName(QStringLiteral("Muted"));
    layout->addWidget(subtitle);

    // --- Appearance ------------------------------------------------------
    auto* appearance = new QGroupBox(tr("Appearance"), content);
    auto* appearanceForm = new QFormLayout(appearance);
    appearanceForm->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    m_theme = new QComboBox(appearance);
    m_theme->setMinimumWidth(200);
    m_theme->addItem(tr("Dark"), int(ThemeId::Dark));
    m_theme->addItem(tr("Light"), int(ThemeId::Light));
    connect(m_theme, &QComboBox::currentIndexChanged, this, [this] {
        if (!m_loading)
            m_settings.setTheme(ThemeId(m_theme->currentData().toInt()));
    });
    appearanceForm->addRow(tr("Theme"), m_theme);

    m_level = new QComboBox(appearance);
    m_level->setMinimumWidth(200);
    m_level->addItem(tr("Beginner"), int(InterfaceLevel::Beginner));
    m_level->addItem(tr("Advanced"), int(InterfaceLevel::Advanced));
    m_level->setToolTip(tr("Advanced shows technical details such as memory use and file hashes. More advanced "
                           "tools (rigging, detailed keyframes) will appear here as they are built."));
    connect(m_level, &QComboBox::currentIndexChanged, this, [this] {
        if (!m_loading)
            m_settings.setInterfaceLevel(InterfaceLevel(m_level->currentData().toInt()));
    });
    appearanceForm->addRow(tr("Interface level"), m_level);
    layout->addWidget(appearance);

    // --- Projects --------------------------------------------------------
    auto* projects = new QGroupBox(tr("Projects"), content);
    auto* projectsForm = new QFormLayout(projects);

    m_autosave = new QSpinBox(projects);
    m_autosave->setMaximumWidth(140);
    m_autosave->setRange(0, AppSettings::kMaxAutosaveMinutes);
    m_autosave->setSuffix(tr(" min"));
    m_autosave->setSpecialValueText(tr("Off"));
    m_autosave->setToolTip(tr("How often unsaved changes are written to a recovery copy inside the project "
                              "(.autosave folder). Your own saves are never overwritten."));
    connect(m_autosave, &QSpinBox::valueChanged, this, [this](int value) {
        if (!m_loading)
            m_settings.setAutosaveIntervalMinutes(value);
    });
    projectsForm->addRow(tr("Autosave every"), m_autosave);

    auto* dirRow = new QHBoxLayout();
    m_projectsDir = new QLineEdit(projects);
    m_projectsDir->setReadOnly(true);
    auto* browse = new QPushButton(tr("Browse…"), projects);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Default Projects Folder"),
                                                              m_settings.defaultProjectsDirectory());
        if (!dir.isEmpty()) {
            m_settings.setDefaultProjectsDirectory(dir);
            loadFromSettings();
        }
    });
    auto* reset = new QPushButton(tr("Reset"), projects);
    reset->setToolTip(tr("Use %1").arg(QDir::toNativeSeparators(AppSettings::builtInProjectsDirectory())));
    connect(reset, &QPushButton::clicked, this, [this] {
        m_settings.setDefaultProjectsDirectory(QString());
        loadFromSettings();
    });
    dirRow->addWidget(m_projectsDir, 1);
    dirRow->addWidget(browse);
    dirRow->addWidget(reset);
    projectsForm->addRow(tr("Default folder"), dirRow);

    auto* videoRow = new QHBoxLayout();
    m_width = new QSpinBox(projects);
    m_width->setRange(kMinVideoDimension, kMaxVideoDimension);
    m_width->setSingleStep(2);
    m_height = new QSpinBox(projects);
    m_height->setRange(kMinVideoDimension, kMaxVideoDimension);
    m_height->setSingleStep(2);
    m_fps = new QSpinBox(projects);
    m_fps->setRange(kMinFps, kMaxFps);
    m_fps->setSuffix(tr(" fps"));
    for (QSpinBox* box : {m_width, m_height, m_fps})
        connect(box, &QSpinBox::editingFinished, this, &SettingsWorkspace::saveDefaultVideo);
    videoRow->addWidget(m_width);
    videoRow->addWidget(new QLabel(QStringLiteral("×"), projects));
    videoRow->addWidget(m_height);
    videoRow->addSpacing(8);
    videoRow->addWidget(m_fps);
    videoRow->addStretch();
    projectsForm->addRow(tr("New project video"), videoRow);
    m_videoError = new QLabel(projects);
    m_videoError->setObjectName(QStringLiteral("ErrorText"));
    m_videoError->setWordWrap(true);
    m_videoError->hide();
    projectsForm->addRow(QString(), m_videoError);
    layout->addWidget(projects);

    // --- Export ----------------------------------------------------------
    auto* exportGroup = new QGroupBox(tr("Export"), content);
    auto* exportForm = new QFormLayout(exportGroup);
    auto* ffRow = new QHBoxLayout();
    m_ffmpegPath = new QLineEdit(exportGroup);
    m_ffmpegPath->setObjectName(QStringLiteral("FfmpegPath"));
    m_ffmpegPath->setPlaceholderText(tr("Automatic (next to the application)"));
    m_ffmpegPath->setToolTip(tr("ffmpeg.exe is needed for MP4 and GIF export and for some sound formats. "
                                "Use an LGPL build of FFmpeg."));
    connect(m_ffmpegPath, &QLineEdit::editingFinished, this, [this] {
        if (m_loading)
            return;
        m_settings.setFfmpegPath(m_ffmpegPath->text());
        refreshFfmpegStatus();
    });
    auto* ffBrowse = new QPushButton(tr("Browse…"), exportGroup);
    connect(ffBrowse, &QPushButton::clicked, this, [this] {
        const QString file = QFileDialog::getOpenFileName(this, tr("Find ffmpeg.exe"), m_ffmpegPath->text(),
                                                          tr("FFmpeg (ffmpeg.exe);;Programs (*.exe)"));
        if (!file.isEmpty()) {
            m_ffmpegPath->setText(QDir::toNativeSeparators(file));
            m_settings.setFfmpegPath(file);
            refreshFfmpegStatus();
        }
    });
    auto* ffAuto = new QPushButton(tr("Automatic"), exportGroup);
    connect(ffAuto, &QPushButton::clicked, this, [this] {
        m_ffmpegPath->clear();
        m_settings.setFfmpegPath(QString());
        refreshFfmpegStatus();
    });
    ffRow->addWidget(m_ffmpegPath, 1);
    ffRow->addWidget(ffBrowse);
    ffRow->addWidget(ffAuto);
    exportForm->addRow(tr("FFmpeg"), ffRow);
    m_ffmpegStatus = new QLabel(exportGroup);
    m_ffmpegStatus->setObjectName(QStringLiteral("FfmpegStatus"));
    m_ffmpegStatus->setWordWrap(true);
    exportForm->addRow(QString(), m_ffmpegStatus);
    layout->addWidget(exportGroup);

    if (voices) {
        layout->addWidget(new VoicesPanel(*voices, content));
        layout->addWidget(new RecognitionPanel(*voices, content));
    }
    if (writer)
        layout->addWidget(new StoryWriterPanel(*writer, content));
    m_online = new OnlineAiPanel(m_settings, content);
    layout->addWidget(m_online);

    // --- Privacy ---------------------------------------------------------
    auto* privacy = new QGroupBox(tr("Privacy"), content);
    auto* privacyLayout = new QVBoxLayout(privacy);
    auto* privacyText = new QLabel(tr("CartoonForge Studio works offline. It does not collect usage data, has no "
                                      "telemetry and never uploads your projects, stories or assets. Only when you "
                                      "turn on Online AI and ask it to draw or answer are the words of that request "
                                      "sent to Google."),
                                   privacy);
    privacyText->setWordWrap(true);
    privacyLayout->addWidget(privacyText);
    m_settingsFile = new QLabel(privacy);
    m_settingsFile->setObjectName(QStringLiteral("Muted"));
    m_settingsFile->setWordWrap(true);
    m_settingsFile->setTextInteractionFlags(Qt::TextSelectableByMouse);
    privacyLayout->addWidget(m_settingsFile);
    layout->addWidget(privacy);

    layout->addStretch();
    scroll->setWidget(content);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(scroll);

    loadFromSettings();
}

void SettingsWorkspace::activated()
{
    loadFromSettings();
    m_online->reload();
}

void SettingsWorkspace::loadFromSettings()
{
    m_loading = true;
    m_theme->setCurrentIndex(m_theme->findData(int(m_settings.theme())));
    m_level->setCurrentIndex(m_level->findData(int(m_settings.interfaceLevel())));
    m_autosave->setValue(m_settings.autosaveIntervalMinutes());
    m_projectsDir->setText(QDir::toNativeSeparators(m_settings.defaultProjectsDirectory()));
    const VideoSettings video = m_settings.defaultVideoSettings();
    m_width->setValue(video.width);
    m_height->setValue(video.height);
    m_fps->setValue(video.fps);
    m_videoError->hide();
    m_settingsFile->setText(tr("Settings file: %1").arg(QDir::toNativeSeparators(m_settings.filePath())));
    m_ffmpegPath->setText(QDir::toNativeSeparators(m_settings.ffmpegPath()));
    m_loading = false;
    refreshFfmpegStatus();
}

void SettingsWorkspace::refreshFfmpegStatus()
{
    const QString found = ffmpeg::find(m_settings.ffmpegPath());
    if (found.isEmpty()) {
        m_ffmpegStatus->setText(m_settings.ffmpegPath().isEmpty()
                                    ? tr("FFmpeg was not found. MP4 and GIF export are not available; PNG and WAV "
                                         "export still work.")
                                    : tr("There is no ffmpeg.exe at that location."));
        return;
    }
    auto version = ffmpeg::version(found);
    m_ffmpegStatus->setText(version.ok() ? tr("Using %1\n%2").arg(QDir::toNativeSeparators(found), version.value())
                                         : version.error());
}

void SettingsWorkspace::saveDefaultVideo()
{
    if (m_loading)
        return;
    const VideoSettings video{m_width->value(), m_height->value(), m_fps->value()};
    if (auto st = validateVideoSettings(video); !st.ok()) {
        m_videoError->setText(st.error());
        m_videoError->show();
        return;
    }
    m_videoError->hide();
    m_settings.setDefaultVideoSettings(video);
}

} // namespace cf::ui
