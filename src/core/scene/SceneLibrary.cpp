#include "core/scene/SceneLibrary.h"

#include "core/document/DocumentCommands.h"
#include "core/util/Logging.h"

#include <QCollator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUndoStack>
#include <QUuid>

#include <algorithm>

namespace cf::scene {

namespace {

constexpr qint64 kMaxSceneFileBytes = 32LL * 1024 * 1024;
constexpr int kUpdateCommandIdBase = 0x53430000; // "SC"
const QString kSnapshotFormat = QStringLiteral("cartoonforge-scene-snapshot");

bool sameIgnoringTime(Scene a, Scene b)
{
    a.modifiedUtc = b.modifiedUtc;
    return a == b;
}

} // namespace

SceneLibrary::SceneLibrary(QString scenesDir, QUndoStack& undoStack, QObject* parent)
    : QObject(parent)
    , m_store(std::move(scenesDir), kMaxSceneFileBytes)
    , m_undo(undoStack)
{
}

QStringList SceneLibrary::loadFromDisk()
{
    QStringList warnings;
    m_scenes.clear();
    m_store.clearTracking();
    for (const DocumentFileStore::FileEntry& file : m_store.readAll()) {
        if (!file.error.isEmpty()) {
            warnings << QStringLiteral("scenes/%1 could not be read (%2). It was skipped and left unchanged.")
                            .arg(file.fileName, file.error);
            continue;
        }
        auto parsed = Scene::fromJsonBytes(file.bytes);
        if (!parsed.ok()) {
            warnings << QStringLiteral("scenes/%1 was skipped: %2 The file was left unchanged.")
                            .arg(file.fileName, parsed.error());
            continue;
        }
        if (m_store.isTracked(parsed.value().id)) {
            warnings << QStringLiteral("scenes/%1 was skipped because another file already has the same scene id.")
                            .arg(file.fileName);
            continue;
        }
        m_scenes << parsed.value();
        m_store.track(parsed.value().id, file.path, parsed.value().toJsonBytes());
    }
    sortScenes();
    for (const QString& w : warnings)
        qCWarning(lcProject).noquote() << w;
    emit libraryReset();
    return warnings;
}

int SceneLibrary::indexOf(const QString& id) const
{
    for (int i = 0; i < m_scenes.size(); ++i) {
        if (m_scenes.at(i).id == id)
            return i;
    }
    return -1;
}

const Scene* SceneLibrary::find(const QString& id) const
{
    const int i = indexOf(id);
    return i < 0 ? nullptr : &m_scenes.at(i);
}

void SceneLibrary::sortScenes()
{
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::stable_sort(m_scenes.begin(), m_scenes.end(), [&](const Scene& a, const Scene& b) {
        const int cmp = collator.compare(a.name, b.name);
        return cmp != 0 ? cmp < 0 : a.id < b.id;
    });
}

QString SceneLibrary::uniqueName(const QString& base) const
{
    const QString trimmed = base.trimmed().left(kMaxSceneNameLength - 5);
    auto taken = [&](const QString& n) {
        return std::any_of(m_scenes.begin(), m_scenes.end(),
                           [&](const Scene& s) { return s.name.compare(n, Qt::CaseInsensitive) == 0; });
    };
    if (!taken(trimmed))
        return trimmed;
    for (int i = 2; i < 100000; ++i) {
        const QString candidate = QStringLiteral("%1 %2").arg(trimmed).arg(i);
        if (!taken(candidate))
            return candidate;
    }
    return trimmed;
}

QStringList SceneLibrary::scenesUsingCharacter(const QString& characterId) const
{
    QStringList names;
    for (const Scene& s : m_scenes) {
        if (std::any_of(s.objects.begin(), s.objects.end(), [&](const SceneObject& o) {
                return o.kind == SceneObjectKind::Character && o.refId == characterId;
            }))
            names << s.name;
    }
    return names;
}

QStringList SceneLibrary::scenesUsingAsset(const QString& assetId) const
{
    QStringList names;
    for (const Scene& s : m_scenes) {
        if (std::any_of(s.objects.begin(), s.objects.end(), [&](const SceneObject& o) {
                return (o.kind == SceneObjectKind::Image || o.kind == SceneObjectKind::Model) && o.refId == assetId;
            }) || s.audio.usesAsset(assetId))
            names << s.name;
    }
    return names;
}

Result<QString> SceneLibrary::add(const Scene& scene, const QString& undoText)
{
    Scene s = scene;
    s.name = s.name.trimmed();
    if (QUuid::fromString(s.id).isNull() || contains(s.id))
        s.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (!s.createdUtc.isValid())
        s.createdUtc = now;
    s.modifiedUtc = now;
    if (auto st = validateScene(s); !st.ok())
        return st;
    m_undo.push(new document::AddCommand<SceneLibrary, Scene>(
        *this, s, undoText.isEmpty() ? QStringLiteral("Add scene \"%1\"").arg(s.name) : undoText));
    return s.id;
}

Status SceneLibrary::update(const Scene& scene, const QString& undoText, int mergeKey)
{
    const Scene* existing = find(scene.id);
    if (!existing)
        return Status::failure(QStringLiteral("The scene no longer exists."));
    Scene s = scene;
    s.name = s.name.trimmed();
    if (auto st = validateScene(s); !st.ok())
        return st;
    if (sameIgnoringTime(s, *existing))
        return Status::success();
    s.modifiedUtc = QDateTime::currentDateTimeUtc();
    m_undo.push(new document::UpdateCommand<SceneLibrary, Scene>(*this, *existing, s, undoText, kUpdateCommandIdBase,
                                                                 mergeKey));
    return Status::success();
}

Status SceneLibrary::remove(const QString& id)
{
    const Scene* existing = find(id);
    if (!existing)
        return Status::failure(QStringLiteral("The scene no longer exists."));
    m_undo.push(new document::RemoveCommand<SceneLibrary, Scene>(
        *this, *existing, QStringLiteral("Delete scene \"%1\"").arg(existing->name)));
    return Status::success();
}

Result<QString> SceneLibrary::duplicate(const QString& id)
{
    const Scene* existing = find(id);
    if (!existing)
        return Status::failure(QStringLiteral("The scene no longer exists."));
    Scene copy = *existing;
    copy.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    copy.name = uniqueName(existing->name + QStringLiteral(" copy"));
    copy.createdUtc = QDateTime();
    return add(copy, QStringLiteral("Duplicate scene \"%1\"").arg(existing->name));
}

void SceneLibrary::insertRaw(const Scene& scene)
{
    if (contains(scene.id))
        return;
    m_scenes << scene;
    sortScenes();
    emit sceneAdded(scene.id);
}

void SceneLibrary::removeRaw(const QString& id)
{
    const int i = indexOf(id);
    if (i < 0)
        return;
    m_scenes.removeAt(i);
    emit sceneRemoved(id);
}

void SceneLibrary::replaceRaw(const Scene& scene)
{
    const int i = indexOf(scene.id);
    if (i < 0)
        return;
    const bool renamed = m_scenes.at(i).name != scene.name;
    m_scenes[i] = scene;
    if (renamed)
        sortScenes();
    emit sceneChanged(scene.id);
}

QList<DocumentFileStore::Document> SceneLibrary::documents() const
{
    QList<DocumentFileStore::Document> out;
    for (const Scene& s : m_scenes)
        out << DocumentFileStore::Document{s.id, s.toJsonBytes(), s.name};
    return out;
}

Status SceneLibrary::saveToDisk() { return m_store.save(documents(), QStringLiteral("Scene")); }

Status SceneLibrary::writeAllTo(const QString& dir) const { return DocumentFileStore::writeAll(dir, documents()); }

QByteArray SceneLibrary::snapshot() const
{
    QJsonArray array;
    for (const Scene& s : m_scenes)
        array.append(s.toJson());
    return QJsonDocument(QJsonObject{{QStringLiteral("format"), kSnapshotFormat}, {QStringLiteral("scenes"), array}})
        .toJson(QJsonDocument::Compact);
}

Status SceneLibrary::restoreSnapshot(const QByteArray& data)
{
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject() ||
        doc.object().value(QStringLiteral("format")).toString() != kSnapshotFormat)
        return Status::failure(QStringLiteral("The autosaved scenes are damaged."));
    QList<Scene> restored;
    for (const QJsonValue& v : doc.object().value(QStringLiteral("scenes")).toArray()) {
        auto s = Scene::fromJson(v.toObject());
        if (!s.ok())
            return Status::failure(QStringLiteral("An autosaved scene is damaged: %1").arg(s.error()));
        restored << s.value();
    }
    m_scenes = restored;
    sortScenes();
    emit libraryReset();
    return Status::success();
}

} // namespace cf::scene
