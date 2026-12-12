#include "ui/tour/BuildTour.h"

#include "core/character/CharacterLibrary.h"
#include "core/project/Project.h"
#include "core/story/Story.h"
#include "core/scene/SceneAnimation.h"
#include "core/scene/SceneLibrary.h"
#include "ui/animation/TimelineWidget.h"
#include "ui/audio/AudioTimelineWidget.h"
#include "ui/scene/SceneCanvas.h"
#include "ui/character/CharacterEditorPanel.h"
#include "ui/tour/TourOverlay.h"
#include "ui/workspaces/AnimationStudioWorkspace.h"
#include "ui/workspaces/AudioStudioWorkspace.h"
#include "ui/workspaces/CharacterStudioWorkspace.h"
#include "ui/workspaces/SceneStudioWorkspace.h"
#include "ui/workspaces/StoryStudioWorkspace.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QListWidget>
#include <QPushButton>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>

#include <algorithm>
#include <memory>

namespace cf::ui {

namespace {

QString tr(const char* text, int n = -1) { return QCoreApplication::translate("BuildTour", text, nullptr, n); }

constexpr int kPayloadRole = Qt::UserRole + 2; // as in the Scene Studio palettes

struct TourCharacter {
    QString objectId;
    QString characterId;
    QString name;
    QPointF feet;
};

QString motionSummary(const story::StoryScene* board)
{
    if (!board)
        return {};
    QStringList parts;
    for (const story::StoryBeat& b : board->beats) {
        if (b.kind == story::BeatKind::Dialogue)
            parts << QStringLiteral("%1: “%2”").arg(b.character, b.text);
        else if (b.kind == story::BeatKind::Action)
            parts << b.text;
        if (parts.size() == 3)
            break;
    }
    if (board->beats.size() > parts.size())
        parts << QStringLiteral("…");
    return parts.join(QStringLiteral("  ·  "));
}

} // namespace

TourOverlay* startBuildTour(const BuildTourParts& parts, const QStringList& sceneIds,
                            const QStringList& newCharacterIds, double speed)
{
    if (!parts.window || !parts.project || sceneIds.isEmpty())
        return nullptr;
    auto* t = new TourOverlay(parts.window);
    t->setSpeed(speed);
    QObject::connect(t, &TourOverlay::finished, t, &QObject::deleteLater);

    const QPointer<CharacterStudioWorkspace> characters = parts.characters;
    const QPointer<SceneStudioWorkspace> scenes = parts.scenes;
    const QPointer<AnimationStudioWorkspace> animation = parts.animation;
    const QPointer<AudioStudioWorkspace> audio = parts.audio;
    const auto show = parts.showWorkspace;
    QListWidget* nav = parts.nav;

    // The workspace's entry in the navigation list.
    auto navTarget = [t, nav](const QString& workspaceId) {
        return t->pointIn(nav->viewport(), [nav, workspaceId] {
            for (int i = 0; i < nav->count(); ++i) {
                if (nav->item(i)->data(Qt::UserRole + 1).toString() == workspaceId)
                    return nav->visualItemRect(nav->item(i)).center();
            }
            return nav->viewport()->rect().center();
        });
    };

    const int count = int(sceneIds.size());
    t->caption(tr("Building your cartoon"), tr("%n scene(s) from the storyboard. Watch how they are put together.",
                                               count));
    if (auto* build = parts.story ? parts.story->findChild<QPushButton*>(QStringLiteral("BuildScenes")) : nullptr) {
        t->moveTo(t->centreOf(build), 500);
        t->click();
    }
    t->wait(700);

    // 0. New characters are made in the Character Studio, part by part.
    QList<character::Character> made;
    for (const QString& id : newCharacterIds) {
        const character::Character* c = parts.project->characters().find(id);
        if (c && c->kind == character::CharacterKind::Parts)
            made << *c;
    }
    if (characters && !made.isEmpty()) {
        auto hidden = std::make_shared<QSet<QString>>();
        for (const character::Character& c : made)
            hidden->insert(c.id);
        t->caption(tr("Making the characters"),
                   tr("%n new character(s) for the story, made in the Character Studio.", int(made.size())));
        t->moveTo(navTarget(QStringLiteral("character")));
        t->click([show, characters, hidden] {
            if (!characters)
                return;
            show(QStringLiteral("character"));
            characters->setTourHidden(*hidden);
        });
        t->wait(500);

        CharacterEditorPanel* editor = characters->editor();
        QTabWidget* tabs = editor->tabs();
        auto preview = std::make_shared<character::Character>();
        // Shows the look so far; `change` copies one part from the finished character.
        auto apply = [characters, preview](std::function<void(character::Character&)> change) {
            return [characters, preview, change] {
                change(*preview);
                if (characters)
                    characters->setTourPreview(*preview);
            };
        };
        auto openTab = [t, tabs](int index) {
            t->moveTo(t->pointIn(tabs->tabBar(), [tabs, index] { return tabs->tabBar()->tabRect(index).center(); }));
            t->click([tabs, index] { tabs->setCurrentIndex(index); });
            t->wait(250);
        };
        auto control = [editor](const char* name) {
            QWidget* w = editor->findChild<QWidget*>(QString::fromLatin1(name));
            return w ? w : editor;
        };
        QPushButton* newButton = characters->findChild<QPushButton*>(QStringLiteral("NewCharacterButton"));

        for (const character::Character& c : made) {
            const QString title = tr("New character: %1").arg(c.name);
            const character::CharacterDesign d = c.design;
            t->caption(title, tr("A new character starts with the plain look."));
            if (newButton)
                t->moveTo(t->centreOf(newButton));
            t->click([characters, hidden, preview, c] {
                if (!characters)
                    return;
                *preview = c;
                preview->design = character::CharacterDesign{};
                hidden->remove(c.id);
                characters->setTourPreview(*preview);
                characters->setTourHidden(*hidden);
                characters->selectCharacter(c.id);
            });
            t->wait(500);

            t->caption(title, tr("The body: head, shape and skin colour."));
            openTab(0);
            t->moveTo(t->centreOf(control("HeadCombo")));
            t->click(apply([d](character::Character& p) {
                p.design.head = d.head;
                p.design.body = d.body;
                p.design.legs = d.legs;
                p.design.hands = d.hands;
            }));
            t->moveTo(t->centreOf(control("SkinColor")));
            t->click(apply([d](character::Character& p) { p.design.skin = d.skin; }));
            t->wait(300);

            t->caption(title, tr("The face: eyes, eyebrows, nose and mouth."));
            openTab(1);
            t->moveTo(t->centreOf(control("EyesCombo")));
            t->click(apply([d](character::Character& p) {
                p.design.eyes = d.eyes;
                p.design.eyeColor = d.eyeColor;
                p.design.brows = d.brows;
                p.design.nose = d.nose;
                p.design.mouth = d.mouth;
            }));
            t->wait(300);

            t->caption(title, tr("Hair and clothes."));
            openTab(2);
            t->moveTo(t->centreOf(control("HairCombo")));
            t->click(apply([d](character::Character& p) {
                p.design.hair = d.hair;
                p.design.hairColor = d.hairColor;
            }));
            t->moveTo(t->centreOf(control("TopCombo")));
            t->click(apply([d](character::Character& p) {
                p.design.top = d.top;
                p.design.topColor = d.topColor;
                p.design.bottom = d.bottom;
                p.design.bottomColor = d.bottomColor;
                p.design.shoes = d.shoes;
                p.design.shoeColor = d.shoeColor;
                p.design.accessories = d.accessories;
                p.design.accessoryColor = d.accessoryColor;
            }));
            t->caption(title, tr("%1 is ready.").arg(c.name));
            t->wait(900);
        }
        t->run([characters, tabs] {
            if (!characters)
                return;
            characters->setTourPreview(std::nullopt);
            characters->setTourHidden({});
            tabs->setCurrentIndex(0);
        });
    }

    for (int i = 0; i < count; ++i) {
        const QString sid = sceneIds.at(i);
        const scene::Scene* built = parts.project->scenes().find(sid);
        if (!built)
            continue;
        const story::StoryScene* board = nullptr;
        for (const story::StoryScene& sc : parts.project->story().board.scenes) {
            if (sc.sceneId == sid)
                board = &sc;
        }
        const QString title = tr("Scene %1 of %2: %3").arg(i + 1).arg(count).arg(built->name);
        const scene::Scene first = scene::sceneAtFrame(*built, 0);
        QList<TourCharacter> cast;
        auto hidden = std::make_shared<QSet<QString>>();
        for (const scene::SceneObject& o : first.objects) {
            if (o.kind != scene::SceneObjectKind::Character)
                continue;
            cast << TourCharacter{o.id, o.refId, o.name, o.position};
            hidden->insert(o.id);
        }

        // 1. The background in the Scene Studio.
        t->caption(title, tr("Choosing the place: the background goes in first."));
        if (scenes) {
            t->moveTo(navTarget(QStringLiteral("scene")));
            t->click([show, scenes, sid, hidden] {
                if (!scenes)
                    return;
                show(QStringLiteral("scene"));
                scenes->selectScene(sid);
                scenes->setTourHidden(*hidden);
            });
            t->wait(700);
            QTabWidget* tabs = scenes->findChild<QTabWidget*>(QStringLiteral("AddPalette"));
            if (tabs && !cast.isEmpty()) {
                t->moveTo(t->pointIn(tabs->tabBar(), [tabs] { return tabs->tabBar()->tabRect(0).center(); }));
                t->click([tabs] { tabs->setCurrentIndex(0); });
            }
            // 2. Each character is dragged in.
            QListWidget* palette = scenes->characterPalette();
            for (const TourCharacter& c : cast) {
                t->caption(title, tr("Adding %1.").arg(c.name));
                t->moveTo(t->pointIn(palette->viewport(), [palette, id = c.characterId] {
                    for (int k = 0; k < palette->count(); ++k) {
                        if (palette->item(k)->data(kPayloadRole).toString() == QStringLiteral("character:") + id)
                            return palette->visualItemRect(palette->item(k)).center();
                    }
                    return palette->viewport()->rect().center();
                }));
                t->press();
                SceneCanvas* canvas = scenes->canvas();
                t->moveTo(t->pointIn(canvas, [canvas, feet = c.feet] { return canvas->mapFromScene(feet).toPoint(); }),
                          900);
                t->release([scenes, hidden, id = c.objectId] {
                    hidden->remove(id);
                    if (scenes)
                        scenes->setTourHidden(*hidden);
                });
                t->wait(350);
            }
            t->run([scenes] {
                if (scenes)
                    scenes->setTourHidden({});
            });
        }

        // 3. The motions in the Animation Studio, played.
        if (animation) {
            const QString motions = motionSummary(board);
            t->caption(title, motions.isEmpty() ? tr("Adding the motions.") : tr("Adding the motions: %1").arg(motions));
            t->moveTo(navTarget(QStringLiteral("animation")));
            t->click([show, animation, sid] {
                if (!animation)
                    return;
                show(QStringLiteral("animation"));
                animation->selectScene(sid);
                animation->setCurrentFrame(0);
            });
            t->wait(600);
            TimelineWidget* timeline = animation->timeline();
            t->moveTo(t->pointIn(timeline, [timeline] { return QPoint(timeline->width() / 6, timeline->height() / 2); }));
            t->moveTo(t->pointIn(timeline, [timeline] { return QPoint(timeline->width() * 2 / 3, timeline->height() / 2); }),
                      1100);
            if (auto* play = animation->findChild<QToolButton*>(QStringLiteral("PlayButton"))) {
                t->caption(title, tr("Playing the scene."));
                t->moveTo(t->centreOf(play));
                t->click([animation] {
                    if (animation)
                        animation->play();
                });
                const double seconds = board ? board->seconds() + 1.0 : 3.0;
                t->wait(int(std::clamp(seconds, 2.0, 6.0) * 1000));
                t->run([animation] {
                    if (animation)
                        animation->pause();
                });
            }
        }

        // 4. Voices and sound in the Audio Studio.
        int lines = 0;
        for (const audio::AudioTrack& track : built->audio.tracks)
            lines += int(track.clips.size());
        if (audio && lines > 0) {
            t->caption(title, tr("Voices and sound: %n line(s) on the sound tracks, with lip sync.", lines));
            t->moveTo(navTarget(QStringLiteral("audio")));
            t->click([show, audio, sid] {
                if (!audio)
                    return;
                show(QStringLiteral("audio"));
                audio->selectScene(sid);
            });
            t->wait(500);
            QWidget* tracks = audio->timeline();
            t->moveTo(t->pointIn(tracks, [tracks] { return QPoint(tracks->width() / 5, tracks->height() / 3); }));
            t->moveTo(t->pointIn(tracks, [tracks] { return QPoint(tracks->width() * 3 / 5, tracks->height() / 3); }),
                      1000);
            t->wait(400);
        }
    }

    // The end: back to the first scene, ready to play.
    t->caption(tr("Done!"), tr("Your cartoon is ready. Press Play to watch it, or export it in the Production Studio."));
    if (animation) {
        const QString first = sceneIds.first();
        t->moveTo(navTarget(QStringLiteral("animation")));
        t->click([show, animation, first] {
            if (!animation)
                return;
            show(QStringLiteral("animation"));
            animation->selectScene(first);
            animation->setCurrentFrame(0);
        });
    }
    t->wait(2500);
    t->start();
    return t;
}

} // namespace cf::ui
