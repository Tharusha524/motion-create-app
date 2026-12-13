#include "core/render/ProjectExport.h"

#include "core/assets/AssetImageCache.h"
#include "core/assets/AssetModelCache.h"
#include "core/audio/AudioCache.h"
#include "core/character/CharacterLibrary.h"
#include "core/project/Project.h"
#include "core/scene/SceneLibrary.h"
#include "core/util/FileUtils.h"

#include <algorithm>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSet>

namespace cf::render {

ExportInput makeExportInput(Project& project, const QStringList& sceneIds, const QString& ffmpegPath,
                            QStringList* warnings)
{
    ExportInput in;
    in.title = project.name();
    in.projectFps = std::max(1, project.manifest().video.fps);
    in.videoSize = QSizeF(project.manifest().video.width, project.manifest().video.height);
    in.ffmpegPath = ffmpegPath;
    for (const character::Character& c : project.characters().characters())
        in.characters.insert(c.id, c);

    QSet<QString> reported;
    auto warn = [&](const QString& text) {
        if (warnings && !reported.contains(text)) {
            reported.insert(text);
            *warnings << text;
        }
    };

    for (const QString& id : sceneIds) {
        const scene::Scene* s = project.scenes().find(id);
        if (!s)
            continue;
        in.scenes << *s;
        for (const scene::SceneObject& o : s->objects) {
            if (o.kind == scene::SceneObjectKind::Character && !in.characters.contains(o.refId))
                warn(QObject::tr("Scene \"%1\": the character of \"%2\" no longer exists.").arg(s->name, o.name));
            if (o.kind == scene::SceneObjectKind::Image && !in.images.contains(o.refId)) {
                const QImage image = project.assetImages().image(o.refId);
                if (image.isNull())
                    warn(QObject::tr("Scene \"%1\": the image of \"%2\" is missing.").arg(s->name, o.name));
                else
                    in.images.insert(o.refId, image);
            }
            if (o.kind == scene::SceneObjectKind::Model && !in.models.contains(o.refId)) {
                if (auto model = project.assetModels().model(o.refId))
                    in.models.insert(o.refId, model);
                else
                    warn(QObject::tr("Scene \"%1\": the 3D model of \"%2\" cannot be shown (%3).")
                             .arg(s->name, o.name, project.assetModels().error(o.refId)));
            }
        }
        // Images used by image-based characters.
        for (const scene::SceneObject& o : s->objects) {
            const auto it = in.characters.constFind(o.refId);
            if (o.kind != scene::SceneObjectKind::Character || it == in.characters.constEnd())
                continue;
            for (const QString& assetId : it->imageAssetIds()) {
                if (!in.images.contains(assetId)) {
                    const QImage image = project.assetImages().image(assetId);
                    if (!image.isNull())
                        in.images.insert(assetId, image);
                }
            }
        }
        for (const audio::AudioTrack& t : s->audio.tracks) {
            for (const audio::AudioClip& c : t.clips) {
                if (c.muted || t.muted || c.isPlaceholder() || in.sounds.contains(c.assetId))
                    continue;
                auto sound = project.sounds().load(c.assetId);
                if (sound.ok())
                    in.sounds.insert(c.assetId, sound.value());
                else
                    warn(QObject::tr("Scene \"%1\": the sound \"%2\" cannot be played (%3).")
                             .arg(s->name, c.name, sound.error()));
            }
        }
    }
    return in;
}

QString defaultOutputPath(const Project& project, const QString& baseName, ExportFormat format,
                          const QStringList& taken)
{
    const QDir renders(QDir(project.rootPath()).filePath(QStringLiteral("renders")));
    const QString name = fs::sanitizeFileName(baseName.isEmpty() ? project.name() : baseName);
    const QString ext = fileExtension(format);
    auto candidate = [&](int n) {
        const QString stem = n <= 1 ? name : QStringLiteral("%1 (%2)").arg(name).arg(n);
        return renders.filePath(ext.isEmpty() ? stem + QStringLiteral(" frames") : stem + QLatin1Char('.') + ext);
    };
    for (int n = 1; n < 1000; ++n) {
        const QString path = candidate(n);
        const bool queued = std::any_of(taken.begin(), taken.end(), [&](const QString& t) {
            return QDir::cleanPath(QDir::fromNativeSeparators(t)).compare(path, Qt::CaseInsensitive) == 0;
        });
        if (!QFileInfo::exists(path) && !queued)
            return path;
    }
    return candidate(1000);
}

QString logPathFor(const Project& project, const QString& baseName)
{
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH-mm-ss"));
    return QDir(project.rootPath())
        .filePath(QStringLiteral("renders/logs/%1 %2.log").arg(stamp, fs::sanitizeFileName(baseName)));
}

} // namespace cf::render
