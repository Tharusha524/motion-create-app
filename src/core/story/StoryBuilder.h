#pragma once

#include "core/character/Character.h"
#include "core/scene/Scene.h"
#include "core/story/Story.h"

#include <QSizeF>

#include <functional>

namespace cf {
class Project;
}

namespace cf::story {

/// What the builder needs to know about the project.
struct BuildContext {
    QSizeF videoSize{1920, 1080};
    double fps = 24;
    std::function<const character::Character*(const QString& id)> findCharacter;
    std::function<const scene::Scene*(const QString& id)> findScene;
    QStringList sceneNames; ///< Names already taken by scenes of the project
    /// Style from a video (TD-036): colours of new characters and scenes,
    /// the light of scenes that do not ask for one, and a still camera.
    style::VideoStyle style;
    /// Pixel size of a project picture (asset id); empty when it is missing.
    /// Scenes with an AI-drawn background use it (TD-037).
    std::function<QSize(const QString& assetId)> pictureSize;
};

BuildContext buildContext(const Project& project);

/// Everything "Build Scenes" will do, worked out without changing anything.
struct BuildPlan {
    Storyboard board; ///< Cast and scene ids filled in
    QList<character::Character> newCharacters;
    QList<scene::Scene> newScenes;
    QList<scene::Scene> replacedScenes; ///< Scenes built earlier, made again with the same ids
    QStringList warnings;
};

/// Problems to show next to the storyboard before building.
QStringList storyWarnings(const Storyboard& board,
                          const std::function<const character::Character*(const QString&)>& findCharacter);

/// A new character for a story name: a parts character whose look is
/// chosen from the name, so the same name always gives the same look. With
/// a style, its colours come from the style.
character::Character makeStoryCharacter(const QString& name, const style::VideoStyle& style = {});

/// Works out the plan. Storyboard scenes whose built scene still exists
/// replace it (same id); the others become new scenes.
Result<BuildPlan> planBuild(const Storyboard& board, const BuildContext& context);

/// Applies a plan as one undo step: adds the new characters and scenes,
/// replaces the rebuilt scenes and stores the updated storyboard.
Status applyBuild(Project& project, const BuildPlan& plan);

} // namespace cf::story
