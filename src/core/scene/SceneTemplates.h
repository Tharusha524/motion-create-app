#pragma once

#include "core/scene/Scene.h"

#include <QList>
#include <QSizeF>
#include <QString>

namespace cf::scene {

/// Built-in starting scenes. They are made only of shape objects created in
/// code (no image files, no third-party art), so they stay fully editable.
struct SceneTemplate {
    QString id;
    QString name;
    QString description;
};

QList<SceneTemplate> sceneTemplates();

/// Builds the template for a video of videoSize. Unknown ids give a blank scene.
Scene makeSceneFromTemplate(const QString& templateId, const QString& sceneName, const QSizeF& videoSize);

} // namespace cf::scene
