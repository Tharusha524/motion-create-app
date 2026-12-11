#include "core/character/CharacterLibrary.h"
#include "core/project/Project.h"
#include "core/project/ProjectFormat.h"
#include "support/TestSupport.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QUndoStack>

#include <gtest/gtest.h>

using namespace cf;
using namespace cf::character;

namespace {
const VideoSettings kVideo{1280, 720, 24};
}

TEST(ProjectUndo, MetadataEditsAreUndoableAndTrackDirty)
{
    auto tmp = test::makeTempDir();
    auto created = Project::create(tmp->path(), QStringLiteral("Film"), kVideo);
    ASSERT_TRUE(created.ok());
    Project& p = *created.value();
    QSignalSpy dirty(&p, &Project::dirtyChanged);

    p.setName(QStringLiteral("Film 2"));
    ASSERT_TRUE(p.setVideoSettings({1920, 1080, 30}).ok());
    EXPECT_TRUE(p.isDirty());
    EXPECT_EQ(dirty.count(), 1);

    p.undoStack()->undo();
    EXPECT_EQ(p.manifest().video, kVideo);
    p.undoStack()->undo();
    EXPECT_EQ(p.name(), QStringLiteral("Film"));
    EXPECT_FALSE(p.isDirty());
    EXPECT_EQ(dirty.count(), 2);

    // No-op edits add no undo step.
    p.setName(QStringLiteral("Film"));
    p.setDescription(QString());
    EXPECT_EQ(p.undoStack()->index(), 0);
    EXPECT_FALSE(p.setVideoSettings({101, 100, 24}).ok());

    p.undoStack()->redo();
    EXPECT_EQ(p.name(), QStringLiteral("Film 2"));
    ASSERT_TRUE(p.save().ok());
    EXPECT_FALSE(p.isDirty());
    p.undoStack()->undo(); // undoing past the save makes it dirty again
    EXPECT_TRUE(p.isDirty());
}

TEST(ProjectUndo, CharactersAreAutosavedAndRecovered)
{
    auto tmp = test::makeTempDir();
    QString root;
    QString keptId;
    {
        auto created = Project::create(tmp->path(), QStringLiteral("Crashy"), kVideo);
        ASSERT_TRUE(created.ok());
        Project& p = *created.value();
        root = p.rootPath();
        auto kept = p.characters().add(makeCharacter(QStringLiteral("Saved")));
        ASSERT_TRUE(kept.ok());
        keptId = kept.value();
        ASSERT_TRUE(p.save().ok());

        Character edited = *p.characters().find(keptId);
        edited.design.hair = HairStyle::Spiky;
        ASSERT_TRUE(p.characters().update(edited, QStringLiteral("Hair")).ok());
        ASSERT_TRUE(p.characters().add(makeCharacter(QStringLiteral("Unsaved"))).ok());
        ASSERT_TRUE(p.writeAutosave().ok());
        // Crash: destroyed without saving.
    }

    auto reopened = Project::open(root);
    ASSERT_TRUE(reopened.ok());
    Project& p = *reopened.value();
    EXPECT_EQ(p.characters().count(), 1);
    EXPECT_EQ(p.characters().find(keptId)->design.hair, CharacterDesign{}.hair);
    ASSERT_TRUE(p.hasRecoverableAutosave());

    ASSERT_TRUE(p.recoverFromAutosave().ok());
    EXPECT_EQ(p.characters().count(), 2);
    EXPECT_EQ(p.characters().find(keptId)->design.hair, HairStyle::Spiky);
    EXPECT_TRUE(p.isDirty());
    EXPECT_EQ(p.undoStack()->count(), 0);

    ASSERT_TRUE(p.save().ok());
    EXPECT_FALSE(p.isDirty());
    reopened.value().reset();
    auto again = Project::open(root);
    ASSERT_TRUE(again.ok());
    EXPECT_EQ(again.value()->characters().count(), 2);
}

TEST(ProjectUndo, DamagedCharacterAutosaveDoesNotChangeAnything)
{
    auto tmp = test::makeTempDir();
    auto created = Project::create(tmp->path(), QStringLiteral("P"), kVideo);
    ASSERT_TRUE(created.ok());
    Project& p = *created.value();
    p.setName(QStringLiteral("P2"));
    ASSERT_TRUE(p.writeAutosave().ok());
    p.undoStack()->undo();
    test::writeFile(QDir(p.rootPath()).filePath(format::kAutosaveDir), format::kAutosaveCharactersFile, "broken");

    EXPECT_FALSE(p.recoverFromAutosave().ok());
    EXPECT_EQ(p.name(), QStringLiteral("P"));
}

TEST(ProjectUndo, SaveCopyAsIncludesUnsavedCharacters)
{
    auto tmp = test::makeTempDir();
    auto created = Project::create(tmp->path(), QStringLiteral("Orig"), kVideo);
    ASSERT_TRUE(created.ok());
    Project& p = *created.value();
    ASSERT_TRUE(p.characters().add(makeCharacter(QStringLiteral("Saved one"))).ok());
    ASSERT_TRUE(p.save().ok());
    test::writeFile(QDir(p.rootPath()).filePath(format::kCharactersDir), QStringLiteral("odd.json"), "{");
    ASSERT_TRUE(p.characters().add(makeCharacter(QStringLiteral("Unsaved one"))).ok());

    auto copy = p.saveCopyAs(tmp->path(), QStringLiteral("Copy"));
    ASSERT_TRUE(copy.ok()) << copy.error().toStdString();
    EXPECT_EQ(copy.value()->characters().count(), 2);
    EXPECT_TRUE(QFile::exists(QDir(copy.value()->rootPath()).filePath(QStringLiteral("characters/odd.json"))));
    EXPECT_FALSE(copy.value()->isDirty());
    // The original folder on disk still has only the saved character.
    EXPECT_EQ(QDir(QDir(p.rootPath()).filePath(format::kCharactersDir))
                  .entryList({QStringLiteral("*.json")}, QDir::Files)
                  .size(),
              2); // saved one + odd.json
}
