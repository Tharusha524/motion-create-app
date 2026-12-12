#include "core/story/StoryWriter.h"

#include "core/story/Story.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <algorithm>

namespace cf::story {

namespace {

constexpr qint64 kMinModelBytes = 50LL * 1024 * 1024;

QString licenceFromFolder(const QDir& dir)
{
    for (const QString& name : {QStringLiteral("LICENSE"), QStringLiteral("LICENSE.txt"),
                                QStringLiteral("LICENSE.md"), QStringLiteral("LICENCE")}) {
        QFile f(dir.filePath(name));
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QString head = QString::fromUtf8(f.read(4096));
        if (head.contains(QLatin1String("Apache License")))
            return QStringLiteral("Apache-2.0");
        if (head.contains(QLatin1String("MIT License")) || head.startsWith(QLatin1String("MIT")))
            return QStringLiteral("MIT");
        return QStringLiteral("See the LICENSE file");
    }
    return {};
}

bool isGguf(const QFileInfo& f)
{
    if (f.size() < kMinModelBytes || f.fileName().startsWith(QLatin1String("mmproj"), Qt::CaseInsensitive))
        return false;
    QFile file(f.absoluteFilePath());
    return file.open(QIODevice::ReadOnly) && file.read(4) == "GGUF";
}

void addModels(const QDir& root, const QDir& dir, QList<LanguageModel>& out)
{
    QJsonObject info;
    QFile json(dir.filePath(QStringLiteral("model.json")));
    if (json.size() < 1024 * 1024 && json.open(QIODevice::ReadOnly))
        info = QJsonDocument::fromJson(json.readAll()).object();
    const QFileInfoList files = dir.entryInfoList({QStringLiteral("*.gguf")}, QDir::Files, QDir::Name);
    int count = 0;
    for (const QFileInfo& f : files)
        count += isGguf(f) ? 1 : 0;
    for (const QFileInfo& f : files) {
        if (!isGguf(f))
            continue;
        LanguageModel m;
        m.id = QStringLiteral("gguf:") + root.relativeFilePath(f.absoluteFilePath());
        // A name in model.json only describes the folder's model when it is alone.
        m.name = (count == 1 ? info.value(QStringLiteral("name")).toString() : QString()).left(80);
        if (m.name.isEmpty())
            m.name = f.completeBaseName();
        m.file = f.absoluteFilePath();
        m.licence = info.value(QStringLiteral("licence")).toString(info.value(QStringLiteral("license")).toString());
        if (m.licence.isEmpty())
            m.licence = licenceFromFolder(dir);
        if (m.licence.isEmpty())
            m.licence = QStringLiteral("Not stated — check before sharing");
        m.sizeBytes = f.size();
        m.memoryBytes = m.sizeBytes + 1024LL * 1024 * 1024; // weights + working memory
        out << m;
    }
}

} // namespace

QList<LanguageModel> findLanguageModels(const QString& dir)
{
    QList<LanguageModel> models;
    if (dir.isEmpty())
        return models;
    const QDir root(dir);
    if (!root.exists())
        return models;
    addModels(root, root, models);
    for (const QString& sub : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
        addModels(root, QDir(root.filePath(sub)), models);
    return models;
}

QString writerInputProblem(WriterMode mode, const QString& text)
{
    if (text.trimmed().isEmpty())
        return mode == WriterMode::Script ? QObject::tr("Write or paste a story first.")
                                          : QObject::tr("Write an idea first, for example: a cat who wants to fly.");
    if (text.size() > kMaxWriterInput)
        return QObject::tr("The text is too long for the AI writer (%1 characters, at most %2). Split it into "
                           "parts.")
            .arg(text.size())
            .arg(kMaxWriterInput);
    return {};
}

WriterRequest writerRequest(WriterMode mode, const QString& text, const QStringList& knownCharacters, quint32 seed)
{
    const QStringList settings = storySettings();
    WriterRequest r;
    r.seed = seed;
    r.system = QStringLiteral(
                   "You turn stories into scripts for a simple 2D cartoon maker. Write ONLY the script, using "
                   "exactly these kinds of lines:\n"
                   "Scene 1: <short title>\n"
                   "Setting: <%1>\n"
                   "Characters: <names, separated by commas>\n"
                   "<Name>: <what the character says>\n"
                   "<Name> (<feeling>): <what the character says>\n"
                   "<Name> <verb> <rest of the sentence>.\n"
                   "Narrator: <what the narrator tells>\n"
                   "Rules:\n"
                   "- The cartoon can animate these verbs: walks, runs, jumps, sits, stands up, falls, waves, "
                   "dances, talks, cries, laughs, waits. Use them for actions when they fit.\n"
                   "- Feelings: happy, sad, angry, surprised, scared, confused, sleeping.\n"
                   "- The light can change during a scene: \"The sun rises.\", \"The sun sets.\", \"Night falls.\", "
                   "\"<Name> turns off the light.\", \"<Name> turns on the light.\"\n"
                   "- Begin every action with the character's name, never with he, she or they.\n"
                   "- One sentence per line. Keep spoken lines short (under 20 words).\n"
                   "- Write headings and actions in English. Spoken lines stay in the language of the story.\n"
                   "- No markdown, no lists, no notes and no explanations.")
                   .arg(settings.join(QStringLiteral(", ")));
    const QString input = text.trimmed().left(kMaxWriterInput);
    if (mode == WriterMode::Script) {
        r.user = QStringLiteral("Turn this story into a script with 1 to 8 scenes. Keep its characters, events and "
                                "spoken words.\n\nStory:\n") +
                 input;
        r.maxTokens = 2000;
        r.temperature = 0.3;
    } else {
        r.user = QStringLiteral("Write a short, original, family-friendly cartoon story as a script with 2 to 4 "
                                "scenes and 2 or 3 characters, about:\n") +
                 input;
        QStringList names;
        for (const QString& n : knownCharacters) {
            if (!n.trimmed().isEmpty() && names.size() < 20)
                names << n.trimmed().left(kMaxNameLength);
        }
        if (!names.isEmpty())
            r.user += QStringLiteral("\n\nYou may use these characters: %1.").arg(names.join(QStringLiteral(", ")));
        r.maxTokens = 1200;
        r.temperature = 0.8;
    }
    return r;
}

QString cleanScript(const QString& output)
{
    QString s = output;
    s.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    s.remove(QRegularExpression(QStringLiteral("<think>.*?</think>"),
                                QRegularExpression::DotMatchesEverythingOption));
    s.remove(QRegularExpression(QStringLiteral("^.*</think>"), QRegularExpression::DotMatchesEverythingOption));
    s.remove(QRegularExpression(QStringLiteral("<think>.*$"), QRegularExpression::DotMatchesEverythingOption));

    static const QRegularExpression bullet(QStringLiteral("^(?:[-*•]|\\d+[.)])\\s+"));
    static const QRegularExpression narration(QStringLiteral("^(?:narration|narrative)\\s*:"),
                                              QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression opening(QStringLiteral("^(?:here is|here's|sure)\\b"),
                                            QRegularExpression::CaseInsensitiveOption);
    QStringList lines;
    bool blank = false;
    for (QString line : s.split(QLatin1Char('\n'))) {
        line = line.trimmed();
        if (line.startsWith(QLatin1String("```")))
            continue;
        line.remove(QStringLiteral("**"));
        line.remove(QRegularExpression(QStringLiteral("^#+\\s*(?=scene\\b)"), QRegularExpression::CaseInsensitiveOption));
        line.remove(bullet);
        line.replace(narration, QStringLiteral("Narrator:"));
        line = line.trimmed();
        if (lines.isEmpty() && opening.match(line).hasMatch() && line.endsWith(QLatin1Char(':')))
            continue;
        if (line.isEmpty()) {
            blank = !lines.isEmpty();
            continue;
        }
        if (blank)
            lines << QString();
        blank = false;
        lines << line;
    }
    return lines.join(QLatin1Char('\n'));
}

QString findStoryWriterHelper()
{
    const QString file = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("cf_llm.exe"));
    return QFileInfo(file).isFile() ? file : QString();
}

// --------------------------------------------------------------------------

StoryWriterJob::StoryWriterJob(QString helper, QString modelFile, WriterRequest request, QObject* parent)
    : QObject(parent), m_helper(std::move(helper)), m_model(std::move(modelFile)), m_request(std::move(request))
{
}

StoryWriterJob::~StoryWriterJob()
{
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(5000);
    }
}

bool StoryWriterJob::isRunning() const { return m_process && m_process->state() != QProcess::NotRunning; }

void StoryWriterJob::start()
{
    if (m_process)
        return;
    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &StoryWriterJob::readOutput);
    connect(m_process, &QProcess::readyReadStandardError, this, &StoryWriterJob::readErrors);
    connect(m_process, &QProcess::finished, this, &StoryWriterJob::done);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            done(-1, QProcess::CrashExit);
    });
    emit stageChanged(WriterStage::Starting, 0);
    m_process->setWorkingDirectory(QFileInfo(m_helper).absolutePath());
    m_process->start(m_helper, {QStringLiteral("--model"), QDir::toNativeSeparators(m_model), QStringLiteral("--ctx"),
                                QString::number(kWriterContext), QStringLiteral("--max-tokens"),
                                QString::number(m_request.maxTokens), QStringLiteral("--temp"),
                                QString::number(m_request.temperature), QStringLiteral("--seed"),
                                QString::number(m_request.seed)});
    const QJsonObject request{{QStringLiteral("system"), m_request.system}, {QStringLiteral("user"), m_request.user}};
    m_process->write(QJsonDocument(request).toJson(QJsonDocument::Compact));
    m_process->closeWriteChannel();
}

void StoryWriterJob::cancel()
{
    if (!isRunning())
        return;
    m_cancelled = true;
    m_process->kill();
}

void StoryWriterJob::readOutput()
{
    const QString piece = m_decoder.decode(m_process->readAllStandardOutput());
    if (piece.isEmpty())
        return;
    const bool first = m_text.isEmpty();
    m_text += piece;
    if (first)
        emit stageChanged(WriterStage::Writing, 0);
    emit textChanged(m_text);
}

void StoryWriterJob::readErrors()
{
    m_errorBuffer += m_process->readAllStandardError();
    qsizetype end = 0;
    while ((end = m_errorBuffer.indexOf('\n')) >= 0) {
        const QString line = QString::fromUtf8(m_errorBuffer.left(end)).trimmed();
        m_errorBuffer.remove(0, end + 1);
        const QStringList parts = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (parts.isEmpty())
            continue;
        if (parts.first() == QLatin1String("loading") && parts.size() > 1)
            emit stageChanged(WriterStage::Loading, std::clamp(parts.at(1).toInt(), 0, 100));
        else if (parts.first() == QLatin1String("prompt"))
            emit stageChanged(WriterStage::Reading, 0);
        else if (parts.first() == QLatin1String("done") && parts.size() > 2)
            m_speed = parts.at(2).toDouble();
        else if (line.startsWith(QLatin1String("error:")))
            m_lastError = line.mid(6).trimmed();
    }
}

void StoryWriterJob::done(int exitCode, QProcess::ExitStatus status)
{
    if (m_finished)
        return;
    m_finished = true;
    if (m_process->bytesAvailable() > 0)
        readOutput();
    if (m_process->state() == QProcess::NotRunning)
        readErrors();
    using R = Result<QString>;
    if (m_cancelled) {
        emit finished(R::failure(tr("Stopped.")));
        return;
    }
    if (exitCode == -1 && status == QProcess::CrashExit && m_process->error() == QProcess::FailedToStart) {
        emit finished(R::failure(tr("The AI writer (cf_llm.exe) could not be started.")));
        return;
    }
    if (status == QProcess::CrashExit) {
        emit finished(R::failure(tr("The AI writer stopped unexpectedly. The model may be damaged or need more "
                                    "memory than is free.")));
        return;
    }
    if (exitCode != 0) {
        emit finished(R::failure(m_lastError.isEmpty() ? tr("The AI writer failed (code %1).").arg(exitCode)
                                                       : m_lastError));
        return;
    }
    const QString script = cleanScript(m_text);
    if (script.isEmpty()) {
        emit finished(R::failure(tr("The model wrote nothing. Try again or choose another model.")));
        return;
    }
    emit finished(script);
}

} // namespace cf::story
