#include "core/project/Project.h"
#include "core/project/ProjectManager.h"
#include "core/settings/AppSettings.h"
#include "support/TestSupport.h"
#include "ui/MainWindow.h"
#include "ui/dialogs/StoryWriterDialog.h"
#include "ui/story/StoryWriterPanel.h"
#include "ui/story/StoryWriterService.h"
#include "ui/theme/ThemeManager.h"
#include "ui/workspaces/StoryStudioWorkspace.h"

#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTest>
#include <QUndoStack>

#include <gtest/gtest.h>

using namespace cf;
using namespace cf::ui;

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }
std::string str(const QString& text) { return text.toStdString(); }

struct WriterFixture {
    std::unique_ptr<QTemporaryDir> tmp = test::makeTempDir();
    std::unique_ptr<AppSettings> settings =
        AppSettings::createAt(QDir(tmp->path()).filePath(QStringLiteral("settings.ini")));
    ThemeManager theme;
    ProjectManager projects{*settings};
    std::unique_ptr<StoryWriterService> writer;
    std::unique_ptr<MainWindow> window;
    StoryStudioWorkspace* studio = nullptr;

    explicit WriterFixture(bool withModel = true)
    {
        const QString models = QDir(tmp->path()).filePath(s("models"));
        QDir().mkpath(models);
        if (withModel) {
            QFile f(QDir(models).filePath(s("Fake-Story-1B.gguf")));
            EXPECT_TRUE(f.open(QIODevice::WriteOnly));
            f.write("GGUF");
            EXPECT_TRUE(f.resize(51LL * 1024 * 1024));
        }
        settings->setStoryModelsDirectory(models);
        writer = std::make_unique<StoryWriterService>(*settings, QStringLiteral(CF_FAKE_LLM));
        theme.apply(settings->theme());
        window = std::make_unique<MainWindow>(projects, *settings, theme);
        window->resize(1440, 860);
        studio = qobject_cast<StoryStudioWorkspace*>(window->workspace(QStringLiteral("story")));
        studio->setStoryWriter(writer.get());
        EXPECT_TRUE(projects
                        .createProject(QDir(tmp->path()).filePath(QStringLiteral("projects")),
                                       QStringLiteral("Writer Test"), {640, 360, 24})
                        .ok());
        window->showWorkspace(QStringLiteral("story"));
        window->show();
        QCoreApplication::processEvents();
    }
    ~WriterFixture()
    {
        projects.closeProject();
        window.reset();
    }

    Project& project() { return *projects.current(); }

    static void waitUntilDone(StoryWriterDialog& d)
    {
        QElapsedTimer clock;
        clock.start();
        while (d.isWriting() && clock.elapsed() < 30000)
            QTest::qWait(10);
        EXPECT_FALSE(d.isWriting());
    }
};

} // namespace

TEST(StoryWriterUi, WritesAScriptAndMakesTheStoryboard)
{
    WriterFixture f;
    auto* button = f.studio->findChild<QPushButton*>(s("AiWriterButton"));
    ASSERT_NE(button, nullptr);
    EXPECT_TRUE(button->isVisible());
    const QString original = s("Mia meets Leo in a little café, and then they go to the park.");
    f.studio->setStoryText(original);

    StoryWriterDialog dialog(*f.writer, original, {s("Mia")}, f.studio);
    dialog.show();
    auto* use = dialog.findChild<QPushButton*>(s("WriterUse"));
    auto* write = dialog.findChild<QPushButton*>(s("WriterWrite"));
    auto* output = dialog.findChild<QPlainTextEdit*>(s("WriterOutput"));
    auto* model = dialog.findChild<QComboBox*>(s("WriterModel"));
    ASSERT_TRUE(use && write && output && model);
    EXPECT_EQ(dialog.mode(), story::WriterMode::Script); // there is a story
    EXPECT_EQ(model->count(), 1);
    EXPECT_TRUE(model->currentText().startsWith(s("Fake-Story-1B")));
    EXPECT_TRUE(write->isEnabled());
    EXPECT_FALSE(use->isEnabled());

    ASSERT_TRUE(dialog.write());
    EXPECT_TRUE(dialog.isWriting());
    EXPECT_FALSE(dialog.write()); // one at a time
    WriterFixture::waitUntilDone(dialog);
    EXPECT_TRUE(output->toPlainText().startsWith(s("Scene 1: The Café")));
    EXPECT_TRUE(dialog.status().startsWith(s("Done"))) << str(dialog.status());
    EXPECT_TRUE(use->isEnabled());
    EXPECT_EQ(write->text(), s("Write Again"));
    if (const QString shots = qEnvironmentVariable("CF_SCREENSHOT_DIR"); !shots.isEmpty()) {
        QDir().mkpath(shots);
        dialog.grab().save(QDir(shots).filePath(s("story-writer.png")));
    }

    // Using it replaces the story text and makes the storyboard.
    const int steps = f.project().undoStack()->index();
    ASSERT_TRUE(f.studio->useScript(dialog.script(), true));
    EXPECT_TRUE(f.project().story().text.startsWith(s("Scene 1: The Café")));
    EXPECT_EQ(f.studio->storyText(), f.project().story().text);
    ASSERT_NE(f.studio->storyboard(), nullptr);
    EXPECT_EQ(f.studio->storyboard()->scenes.size(), 2);
    EXPECT_EQ(f.project().undoStack()->index(), steps + 2);
    // Undo brings the user's own text back.
    f.project().undoStack()->undo();
    f.project().undoStack()->undo();
    EXPECT_EQ(f.project().story().text, original);
    QCoreApplication::processEvents();
    EXPECT_EQ(f.studio->storyText(), original);
}

TEST(StoryWriterUi, IdeasFailuresAndStop)
{
    WriterFixture f;
    StoryWriterDialog dialog(*f.writer, QString(), {}, f.studio);
    dialog.show();
    EXPECT_EQ(dialog.mode(), story::WriterMode::Idea); // no story yet
    auto* output = dialog.findChild<QPlainTextEdit*>(s("WriterOutput"));
    auto* use = dialog.findChild<QPushButton*>(s("WriterUse"));

    EXPECT_FALSE(dialog.write()); // no idea yet
    EXPECT_TRUE(dialog.status().contains(s("idea")));

    dialog.setIdea(s("FAIL"));
    ASSERT_TRUE(dialog.write());
    WriterFixture::waitUntilDone(dialog);
    EXPECT_EQ(dialog.status(), s("The test model refuses."));
    EXPECT_FALSE(use->isEnabled());

    // Stop keeps what was written.
    dialog.setIdea(s("SLOW"));
    ASSERT_TRUE(dialog.write());
    QTest::qWait(400);
    EXPECT_TRUE(dialog.isWriting());
    EXPECT_TRUE(dialog.status().startsWith(s("Writing"))) << str(dialog.status());
    dialog.stop();
    WriterFixture::waitUntilDone(dialog);
    EXPECT_TRUE(dialog.status().startsWith(s("Stopped"))) << str(dialog.status());
    EXPECT_TRUE(output->toPlainText().startsWith(s("Scene 1: Slow")));
    EXPECT_TRUE(use->isEnabled());

    // Closing while writing stops the helper.
    ASSERT_TRUE(dialog.write());
    QTest::qWait(100);
    dialog.reject();
    EXPECT_FALSE(dialog.isWriting());
}

TEST(StoryWriterUi, NothingToWriteWith)
{
    WriterFixture f(false);
    StoryWriterDialog dialog(*f.writer, s("A story."), {}, f.studio);
    EXPECT_FALSE(dialog.findChild<QPushButton*>(s("WriterWrite"))->isEnabled());
    EXPECT_TRUE(dialog.status().contains(s("No language models"))) << str(dialog.status());
    EXPECT_FALSE(dialog.write());

    StoryWriterService missing(*f.settings, s("C:/no/such/cf_llm.exe"));
    EXPECT_TRUE(missing.unavailableReason().contains(s("cf_llm.exe")));
    EXPECT_EQ(missing.makeJob(story::WriterMode::Script, s("x"), {}), nullptr);
    EXPECT_FALSE(f.studio->useScript(s("   "), false));
}

TEST(StoryWriterUi, SettingsPanel)
{
    WriterFixture f;
    StoryWriterPanel panel(*f.writer);
    auto* table = panel.findChild<QTableWidget*>(s("StoryModelTable"));
    auto* model = panel.findChild<QComboBox*>(s("StoryModel"));
    auto* status = panel.findChild<QLabel*>(s("StoryWriterStatus"));
    ASSERT_TRUE(table && model && status);
    ASSERT_EQ(table->rowCount(), 1);
    EXPECT_EQ(table->item(0, 0)->text(), s("Fake-Story-1B"));
    EXPECT_EQ(table->item(0, 3)->text(), s("Not stated — check before sharing"));
    EXPECT_TRUE(status->text().contains(s("1 model")));

    // A second model appears after Look Again and can be chosen.
    QFile second(QDir(f.settings->storyModelsDirectory()).filePath(s("Another-2B.gguf")));
    ASSERT_TRUE(second.open(QIODevice::WriteOnly));
    second.write("GGUF");
    ASSERT_TRUE(second.resize(51LL * 1024 * 1024));
    second.close();
    panel.findChild<QPushButton*>(s("StoryModelsRefresh"))->click();
    ASSERT_EQ(table->rowCount(), 2);
    // It sorts first, but the model in use stays the same.
    EXPECT_EQ(f.writer->model()->name, s("Fake-Story-1B"));
    EXPECT_EQ(model->currentText(), s("Fake-Story-1B"));
    model->setCurrentIndex(model->findText(s("Another-2B")));
    EXPECT_EQ(f.settings->storyModel(), s("gguf:Another-2B.gguf"));
    EXPECT_EQ(f.writer->model()->name, s("Another-2B"));

    // The main window's Settings shows the panel.
    f.window->showWorkspace(QStringLiteral("settings"));
    QCoreApplication::processEvents();
    EXPECT_NE(f.window->workspace(QStringLiteral("settings"))->findChild<StoryWriterPanel*>(), nullptr);
}
