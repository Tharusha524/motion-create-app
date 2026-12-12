#include "core/story/StoryParser.h"
#include "core/story/StoryWriter.h"
#include "support/TestSupport.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QTest>

#include <gtest/gtest.h>

#include <iostream>
#include <optional>

using namespace cf;
using namespace cf::story;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }
std::string str(const QString& text) { return text.toStdString(); }

/// A file that looks like a GGUF model (magic + size).
void writeFakeGguf(const QString& path, qint64 size = 51LL * 1024 * 1024, const QByteArray& magic = "GGUF")
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    ASSERT_TRUE(f.open(QIODevice::WriteOnly));
    f.write(magic);
    ASSERT_TRUE(f.resize(size));
}

void writeText(const QString& path, const QByteArray& text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    ASSERT_TRUE(f.open(QIODevice::WriteOnly));
    f.write(text);
}

struct JobRun {
    std::optional<Result<QString>> result;
    QList<WriterStage> stages;
    int textSignals = 0;
    QString text; ///< Written so far
};

/// Runs a writer job to the end (or until stopAfterMs, then cancels).
JobRun runJob(StoryWriterJob& job, int stopAfterMs = -1, qint64 limitMs = 60000)
{
    JobRun run;
    QObject::connect(&job, &StoryWriterJob::stageChanged, [&](WriterStage st, int) { run.stages << st; });
    QObject::connect(&job, &StoryWriterJob::textChanged, [&](const QString& t) {
        ++run.textSignals;
        run.text = t;
    });
    QObject::connect(&job, &StoryWriterJob::finished, [&](const Result<QString>& r) { run.result = r; });
    job.start();
    QElapsedTimer clock;
    clock.start();
    while (!run.result && clock.elapsed() < limitMs) {
        QTest::qWait(10);
        if (stopAfterMs >= 0 && clock.elapsed() > stopAfterMs && job.isRunning())
            job.cancel();
    }
    EXPECT_TRUE(run.result.has_value())
        << "the job did not finish in " << limitMs / 1000 << " s; last stage "
        << (run.stages.isEmpty() ? -1 : int(run.stages.last())) << ", " << run.text.size()
        << " characters written, " << job.tokensPerSecond() << " tokens/s";
    return run;
}

} // namespace

TEST(StoryWriter, CleansWhatTheModelWrote)
{
    EXPECT_EQ(cleanScript(s("<think>\nplan\n</think>\n\nHere is the script:\n```\n**Scene 1: Park**\n"
                            "- Mia runs.\n1. Leo waits.\nNarration: Sunny.\n\n\n\nScene 2: Home\n```\n")),
              s("Scene 1: Park\nMia runs.\nLeo waits.\nNarrator: Sunny.\n\nScene 2: Home"));
    EXPECT_EQ(cleanScript(s("## Scene 3: Night\r\nMia: Hi!\r\n")), s("Scene 3: Night\nMia: Hi!"));
    // An unfinished thinking block is dropped; text after a lone end tag kept.
    EXPECT_EQ(cleanScript(s("Scene 1: A\n<think>half a thought")), s("Scene 1: A"));
    EXPECT_EQ(cleanScript(s("thoughts</think>\nScene 1: A")), s("Scene 1: A"));
    // "Here is" in the middle of a story is a normal sentence.
    EXPECT_EQ(cleanScript(s("Scene 1: A\nHere is the cake:")), s("Scene 1: A\nHere is the cake:"));
    EXPECT_TRUE(cleanScript(s("  \n```\n```\n")).isEmpty());
}

TEST(StoryWriter, RequestsAndInputChecks)
{
    EXPECT_FALSE(writerInputProblem(WriterMode::Script, s("  ")).isEmpty());
    EXPECT_TRUE(writerInputProblem(WriterMode::Idea, s("a cat who wants to fly")).isEmpty());
    EXPECT_FALSE(writerInputProblem(WriterMode::Script, QString(kMaxWriterInput + 1, QLatin1Char('a'))).isEmpty());

    const WriterRequest script = writerRequest(WriterMode::Script, s("  Mia lost her kite.  "), {s("Mia"), s("Leo")});
    for (const QString& setting : storySettings())
        EXPECT_TRUE(script.system.contains(setting)) << str(setting);
    EXPECT_TRUE(script.system.contains(s("walks, runs, jumps")));
    EXPECT_TRUE(script.system.contains(s("Narrator:")));
    EXPECT_TRUE(script.user.endsWith(s("Story:\nMia lost her kite.")));
    EXPECT_FALSE(script.user.contains(s("Leo"))); // the story keeps its own characters
    EXPECT_LT(script.temperature, 0.5);

    const WriterRequest idea = writerRequest(WriterMode::Idea, s("a windy day"), {s("Mia"), s(" "), s("Leo")}, 7);
    EXPECT_TRUE(idea.user.contains(s("a windy day")));
    EXPECT_TRUE(idea.user.contains(s("You may use these characters: Mia, Leo.")));
    EXPECT_GT(idea.temperature, 0.5);
    EXPECT_EQ(idea.seed, 7u);
    EXPECT_FALSE(writerRequest(WriterMode::Idea, s("x")).user.contains(s("You may use")));
}

TEST(StoryWriter, ModelsAreFound)
{
    auto dir = test::makeTempDir();
    const QDir root(dir->path());
    writeFakeGguf(root.filePath(s("tiny-chat.gguf")));
    writeFakeGguf(root.filePath(s("qwen/Qwen-4B-Q4.gguf")), 52LL * 1024 * 1024);
    writeText(root.filePath(s("qwen/LICENSE")), "                                 Apache License\n  Version 2.0");
    writeFakeGguf(root.filePath(s("named/model.gguf")));
    writeText(root.filePath(s("named/model.json")), R"json({"name": "Story Helper", "licence": "MIT"})json");
    // Left out: vision add-ons, small files, files that are not GGUF.
    writeFakeGguf(root.filePath(s("qwen/mmproj-Qwen-4B.gguf")));
    writeFakeGguf(root.filePath(s("small.gguf")), 1024);
    writeFakeGguf(root.filePath(s("other.gguf")), 51LL * 1024 * 1024, "ABCD");

    const QList<LanguageModel> models = findLanguageModels(root.path());
    ASSERT_EQ(models.size(), 3);
    EXPECT_EQ(models[0].name, s("tiny-chat"));
    EXPECT_EQ(models[0].id, s("gguf:tiny-chat.gguf"));
    EXPECT_EQ(models[0].licence, s("Not stated — check before sharing"));
    EXPECT_EQ(models[0].sizeBytes, 51LL * 1024 * 1024);
    EXPECT_GT(models[0].memoryBytes, models[0].sizeBytes);
    EXPECT_EQ(models[1].name, s("Story Helper"));
    EXPECT_EQ(models[1].licence, s("MIT"));
    EXPECT_EQ(models[2].name, s("Qwen-4B-Q4"));
    EXPECT_EQ(models[2].id, s("gguf:qwen/Qwen-4B-Q4.gguf"));
    EXPECT_EQ(models[2].licence, s("Apache-2.0"));
    EXPECT_TRUE(findLanguageModels(root.filePath(s("missing"))).isEmpty());
    EXPECT_TRUE(findLanguageModels({}).isEmpty());
}

TEST(StoryWriter, JobStreamsTheScriptFromTheHelper)
{
    const QString helper = QStringLiteral(CF_FAKE_LLM);
    ASSERT_TRUE(QFileInfo(helper).isFile());
    StoryWriterJob job(helper, s("C:/models/fake.gguf"), writerRequest(WriterMode::Script, s("Mia meets Leo.")));
    JobRun run = runJob(job);
    ASSERT_TRUE(run.result.has_value());
    ASSERT_TRUE(run.result->ok()) << str(run.result->error());
    const QString script = run.result->value();
    EXPECT_TRUE(script.startsWith(s("Scene 1: The Café\nSetting: room"))) << str(script); // é split in two
    EXPECT_TRUE(script.endsWith(s("Narrator: They played until dark.")));
    EXPECT_GT(run.textSignals, 1); // arrived in pieces
    EXPECT_TRUE(run.stages.contains(WriterStage::Loading));
    EXPECT_TRUE(run.stages.contains(WriterStage::Reading));
    EXPECT_TRUE(run.stages.contains(WriterStage::Writing));
    EXPECT_DOUBLE_EQ(job.tokensPerSecond(), 12.5);
    EXPECT_FALSE(job.isRunning());

    // The script reads as a storyboard.
    const ParseResult parsed = parseStory(script);
    ASSERT_EQ(parsed.board.scenes.size(), 2);
    EXPECT_EQ(parsed.board.scenes[0].setting, s("room"));
    EXPECT_EQ(parsed.board.scenes[1].setting, s("park"));
    EXPECT_EQ(parsed.board.cast.size(), 2);

    // Thinking and markdown are cleaned away.
    StoryWriterJob think(helper, s("m.gguf"), writerRequest(WriterMode::Script, s("THINK")));
    JobRun t = runJob(think);
    ASSERT_TRUE(t.result && t.result->ok());
    EXPECT_EQ(t.result->value(), s("Scene 1: The park\nMia runs.\nNarrator: It was sunny."));
}

TEST(StoryWriter, JobReportsFailuresAndStops)
{
    const QString helper = QStringLiteral(CF_FAKE_LLM);
    {
        StoryWriterJob job(helper, s("m.gguf"), writerRequest(WriterMode::Script, s("FAIL please")));
        JobRun run = runJob(job);
        ASSERT_TRUE(run.result);
        EXPECT_FALSE(run.result->ok());
        EXPECT_EQ(run.result->error(), s("The test model refuses."));
    }
    {
        StoryWriterJob job(helper, s("m.gguf"), writerRequest(WriterMode::Script, s("CRASH now")));
        JobRun run = runJob(job);
        ASSERT_TRUE(run.result);
        EXPECT_FALSE(run.result->ok());
        EXPECT_TRUE(run.result->error().contains(s("stopped unexpectedly"))) << str(run.result->error());
    }
    {
        StoryWriterJob job(s("C:/no/such/cf_llm.exe"), s("m.gguf"), writerRequest(WriterMode::Idea, s("x")));
        JobRun run = runJob(job);
        ASSERT_TRUE(run.result);
        EXPECT_FALSE(run.result->ok());
        EXPECT_TRUE(run.result->error().contains(s("could not be started")));
    }
    {
        // Stop keeps what was written so far.
        StoryWriterJob job(helper, s("m.gguf"), writerRequest(WriterMode::Script, s("SLOW")));
        QElapsedTimer clock;
        clock.start();
        JobRun run = runJob(job, 400);
        ASSERT_TRUE(run.result);
        EXPECT_FALSE(run.result->ok());
        EXPECT_TRUE(job.wasCancelled());
        EXPECT_LT(clock.elapsed(), 5000);
        EXPECT_TRUE(job.text().startsWith(s("Scene 1: Slow")));
        EXPECT_FALSE(job.isRunning());
    }
    {
        // Destroying a running job stops the helper.
        auto job = std::make_unique<StoryWriterJob>(helper, s("m.gguf"), writerRequest(WriterMode::Script, s("SLOW")));
        job->start();
        QTest::qWait(100);
        EXPECT_TRUE(job->isRunning());
        job.reset();
    }
}

TEST(StoryWriter, RealModelWritesAScript)
{
    // Optional: CF_TEST_STORY_MODEL = a GGUF chat model; needs bin/cf_llm.exe.
    const QString model = qEnvironmentVariable("CF_TEST_STORY_MODEL");
    if (model.isEmpty())
        GTEST_SKIP() << "CF_TEST_STORY_MODEL is not set";
    const QString helper = findStoryWriterHelper();
    if (helper.isEmpty())
        GTEST_SKIP() << "cf_llm.exe was not built (CF_LLAMA_DIR)";
    const QString story =
        s("Sam got a red kite for his birthday. He took it to the park with Grandma on a windy afternoon. "
          "Sam ran across the grass and the kite went up high. Then the string snapped and the kite flew into a "
          "tree. Sam cried. Grandma stood up and said: \"I have an idea!\" She hooked the kite down with her "
          "umbrella. Sam jumped for joy.");
    StoryWriterJob job(helper, model, writerRequest(WriterMode::Script, story));
    QElapsedTimer clock;
    clock.start();
    // Reading a 3 GB model from a cold disk can take minutes, and a busy
    // laptop writes at 1-4 tokens/s.
    JobRun run = runJob(job, -1, 600000);
    ASSERT_TRUE(run.result.has_value());
    ASSERT_TRUE(run.result->ok()) << str(run.result->error());
    std::cout << "    " << clock.elapsed() << " ms, " << job.tokensPerSecond() << " tokens/s\n"
              << str(run.result->value()) << "\n";
    const ParseResult parsed = parseStory(run.result->value());
    ASSERT_FALSE(parsed.board.scenes.isEmpty());
    QStringList cast;
    for (const CastMember& m : parsed.board.cast)
        cast << m.name.toLower();
    EXPECT_TRUE(cast.contains(s("sam"))) << str(cast.join(s(", ")));
    EXPECT_TRUE(cast.contains(s("grandma"))) << str(cast.join(s(", ")));
    int motions = 0;
    for (const StoryScene& sc : parsed.board.scenes) {
        for (const StoryBeat& b : sc.beats)
            motions += !b.motion.isEmpty() && b.motion != s("talk") ? 1 : 0;
    }
    EXPECT_GE(motions, 2); // runs, cries, jumps…
}
