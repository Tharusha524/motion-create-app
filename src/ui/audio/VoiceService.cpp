#include "ui/audio/VoiceService.h"

#include "core/audio/AudioDevice.h"
#include "core/project/Project.h"
#include "core/project/ProjectFormat.h"
#include "core/settings/AppSettings.h"
#include "core/speech/VitsVoices.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QEventLoop>
#include <QProgressDialog>
#include <QSignalBlocker>
#include <QThread>

#include <optional>

namespace cf::ui {

VoiceService::VoiceService(AppSettings& settings, std::unique_ptr<speech::SpeechRegistry> registry,
                           std::unique_ptr<speech::SpeechRecognizer> recognizer, QObject* parent)
    : QObject(parent), m_settings(settings), m_registry(std::move(registry)), m_recognizer(std::move(recognizer))
{
    connect(&m_settings, &AppSettings::voiceSettingsChanged, this, &VoiceService::applySettings);
}

VoiceService::~VoiceService() = default;

std::unique_ptr<VoiceService> VoiceService::createDefault(AppSettings& settings, QObject* parent)
{
    return std::make_unique<VoiceService>(
        settings, speech::SpeechRegistry::createDefault(settings.voiceModelsDirectory(), settings.onnxRuntimePath()),
        std::make_unique<speech::WhisperRecognizer>(settings.recognitionModelsDirectory(), settings.whisperDirectory()),
        parent);
}

void VoiceService::applySettings()
{
    if (auto* models = dynamic_cast<speech::VitsVoices*>(m_registry->engine(QStringLiteral("vits")))) {
        models->setRuntimePath(m_settings.onnxRuntimePath());
        if (models->modelsDirectory() != m_settings.voiceModelsDirectory())
            models->setModelsDirectory(m_settings.voiceModelsDirectory());
    }
    if (auto* whisper = dynamic_cast<speech::WhisperRecognizer*>(m_recognizer.get())) {
        whisper->setRuntimeDirectory(m_settings.whisperDirectory());
        if (whisper->modelsDirectory() != m_settings.recognitionModelsDirectory())
            whisper->setModelsDirectory(m_settings.recognitionModelsDirectory());
    }
    refresh();
}

void VoiceService::refresh()
{
    m_registry->refresh();
    if (m_recognizer)
        m_recognizer->refresh();
    emit voicesChanged();
}

QList<speech::Voice> VoiceService::voices() const { return m_registry->voices(); }

QString VoiceService::defaultVoice() const
{
    const QString chosen = m_settings.defaultVoice();
    if (m_registry->voice(chosen))
        return chosen;
    const auto all = voices();
    return all.isEmpty() ? QString() : all.first().id;
}

speech::SpeechOptions VoiceService::options() const { return {m_settings.voiceSpeed()}; }

QMap<QString, QString> VoiceService::voicesFor(const Project& project, const QStringList& speakers) const
{
    return speech::storyVoices(project.story(), voices(), defaultVoice(), speakers);
}

Status VoiceService::preview(const QString& voiceId, const QString& text)
{
    stopPreview();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    auto spoken = m_registry->speak(voiceId, text, options());
    QApplication::restoreOverrideCursor();
    if (!spoken.ok())
        return Status::failure(spoken.error());
    auto buffer = std::make_shared<audio::AudioBuffer>(speech::toAudioBuffer(spoken.value()));
    audio::SceneAudio sound;
    audio::AudioTrack track = audio::makeTrack(QStringLiteral("Preview"));
    track.clips << audio::makeClip(QStringLiteral("preview"), QStringLiteral("Preview"), buffer->durationMs(), 0);
    sound.tracks << track;
    if (!m_player)
        m_player = std::make_unique<audio::AudioPlayer>(audio::defaultBackend());
    return m_player->play(sound, 24.0, 0, {{QStringLiteral("preview"), buffer}});
}

void VoiceService::stopPreview()
{
    if (m_player)
        m_player->stop();
}

speech::VoiceApplyResult VoiceService::makeVoices(QWidget* parent, Project& project,
                                                  const QList<speech::VoiceLine>& lines, const QString& undoText)
{
    if (lines.isEmpty())
        return {};
    const QString dir = QDir(project.rootPath()).filePath(format::kCacheDir + QStringLiteral("/voices"));
    speech::SpeechJob job(*m_registry, lines, dir, options());
    QProgressDialog progress(tr("Making voices…"), tr("Stop"), 0, int(lines.size()), parent);
    progress.setObjectName(QStringLiteral("VoiceProgress"));
    progress.setWindowTitle(tr("Make Voices"));
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(300);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    QEventLoop loop;
    connect(&job, &speech::SpeechJob::progress, &progress, [&progress](int done, int, const QString& text) {
        progress.setValue(done);
        progress.setLabelText(tr("Speaking: %1").arg(text.left(80)));
    });
    connect(&progress, &QProgressDialog::canceled, &job, &speech::SpeechJob::cancel);
    connect(&job, &speech::SpeechJob::finished, &loop, &QEventLoop::quit);
    job.start();
    loop.exec();
    progress.setValue(int(lines.size()));
    progress.hide();
    return speech::applySpokenLines(project, job.results(), undoText);
}

QString VoiceService::describe(const speech::VoiceApplyResult& r)
{
    QString text = r.made > 0 ? tr("Made %n voice line(s).", nullptr, r.made) : tr("No voice lines were made.");
    if (r.longer > 0)
        text += QLatin1Char(' ') +
                tr("%n line(s) needed more time than planned, so the rest of the scene moved later to make room.",
                   nullptr, r.longer);
    if (!r.errors.isEmpty())
        text += QLatin1Char(' ') + tr("Problems: %1").arg(r.errors.mid(0, 3).join(QStringLiteral(" ")));
    return text;
}

QList<speech::RecognitionModel> VoiceService::recognitionModels() const
{
    return m_recognizer ? m_recognizer->models() : QList<speech::RecognitionModel>();
}

QString VoiceService::recognitionModel() const
{
    const auto models = recognitionModels();
    const QString chosen = m_settings.recognitionModel();
    for (const speech::RecognitionModel& m : models) {
        if (m.id == chosen)
            return chosen;
    }
    return models.isEmpty() ? QString() : models.first().id;
}

QString VoiceService::recognitionUnavailable() const
{
    if (!m_recognizer)
        return tr("Speech recognition is not available.");
    return m_recognizer->unavailableReason();
}

Result<speech::Transcript> VoiceService::transcribe(QWidget* parent, const audio::AudioBuffer& sound, qint64 inMs,
                                                    qint64 lengthMs)
{
    using R = Result<speech::Transcript>;
    if (const QString why = recognitionUnavailable(); !why.isEmpty())
        return R::failure(why);
    const std::vector<float> mono = speech::toMono16k(sound, inMs, lengthMs);
    const QString model = recognitionModel();
    const QString language = m_settings.recognitionLanguage();
    std::atomic_bool cancel{false};
    std::optional<R> result;
    QProgressDialog progress(tr("Listening to the sound…"), tr("Stop"), 0, 0, parent);
    progress.setObjectName(QStringLiteral("TranscribeProgress"));
    progress.setWindowTitle(tr("Transcribe"));
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(300);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    QEventLoop loop;
    connect(&progress, &QProgressDialog::canceled, &loop, [&cancel] { cancel = true; });
    std::unique_ptr<QThread> worker(QThread::create([&] {
        result = m_recognizer->transcribe(model, mono, language, &cancel);
    }));
    connect(worker.get(), &QThread::finished, &loop, &QEventLoop::quit);
    worker->start(QThread::LowPriority);
    loop.exec();
    worker->wait();
    progress.hide();
    return result ? std::move(*result) : R::failure(tr("Speech recognition stopped."));
}

QString voiceLabel(const speech::Voice& voice)
{
    return voice.language.isEmpty() ? voice.name : QStringLiteral("%1 (%2)").arg(voice.name, voice.language);
}

void fillVoiceCombo(QComboBox* combo, const QList<speech::Voice>& voices, const QString& selected,
                    const QString& automatic)
{
    const QSignalBlocker block(combo);
    combo->clear();
    if (!automatic.isEmpty())
        combo->addItem(automatic, QString());
    for (const speech::Voice& v : voices) {
        combo->addItem(voiceLabel(v), v.id);
        combo->setItemData(combo->count() - 1, QStringLiteral("%1 · %2").arg(v.engineName, v.licence), Qt::ToolTipRole);
    }
    const int index = combo->findData(selected);
    combo->setCurrentIndex(index >= 0 ? index : 0);
}

} // namespace cf::ui
