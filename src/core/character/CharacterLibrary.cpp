#include "core/character/CharacterLibrary.h"

#include "core/assets/AssetManager.h"
#include "core/document/DocumentCommands.h"
#include "core/util/FileUtils.h"
#include "core/util/Logging.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUndoStack>
#include <QUuid>

#include <algorithm>

namespace cf::character {

namespace {

constexpr qint64 kMaxCharacterFileBytes = 8LL * 1024 * 1024;
constexpr qint64 kMaxExportFileBytes = 512LL * 1024 * 1024;
constexpr int kUpdateCommandIdBase = 0x43480000; // "CH"

QString native(const QString& p) { return QDir::toNativeSeparators(p); }

bool sameIgnoringTime(Character a, Character b)
{
    a.modifiedUtc = b.modifiedUtc;
    return a == b;
}

} // namespace

CharacterLibrary::CharacterLibrary(QString charactersDir, QUndoStack& undoStack, QObject* parent)
    : QObject(parent)
    , m_store(std::move(charactersDir), kMaxCharacterFileBytes)
    , m_undo(undoStack)
{
}

QStringList CharacterLibrary::loadFromDisk()
{
    QStringList warnings;
    m_characters.clear();
    m_store.clearTracking();

    for (const DocumentFileStore::FileEntry& file : m_store.readAll()) {
        if (!file.error.isEmpty()) {
            warnings << QStringLiteral("characters/%1 could not be read (%2). It was skipped and left unchanged.")
                            .arg(file.fileName, file.error);
            continue;
        }
        auto parsed = Character::fromJsonBytes(file.bytes);
        if (!parsed.ok()) {
            warnings << QStringLiteral("characters/%1 was skipped: %2 The file was left unchanged.")
                            .arg(file.fileName, parsed.error());
            continue;
        }
        const Character& c = parsed.value();
        if (m_store.isTracked(c.id)) {
            warnings << QStringLiteral("characters/%1 was skipped because another file already has the same "
                                       "character id.")
                            .arg(file.fileName);
            continue;
        }
        m_characters << c;
        m_store.track(c.id, file.path, c.toJsonBytes());
    }
    sortCharacters();
    for (const QString& w : warnings)
        qCWarning(lcProject).noquote() << w;
    emit libraryReset();
    return warnings;
}

int CharacterLibrary::indexOf(const QString& id) const
{
    for (int i = 0; i < m_characters.size(); ++i) {
        if (m_characters.at(i).id == id)
            return i;
    }
    return -1;
}

const Character* CharacterLibrary::find(const QString& id) const
{
    const int i = indexOf(id);
    return i < 0 ? nullptr : &m_characters.at(i);
}

void CharacterLibrary::sortCharacters()
{
    std::stable_sort(m_characters.begin(), m_characters.end(), [](const Character& a, const Character& b) {
        const int cmp = QString::localeAwareCompare(a.name.toCaseFolded(), b.name.toCaseFolded());
        return cmp != 0 ? cmp < 0 : a.id < b.id;
    });
}

QStringList CharacterLibrary::categories() const
{
    QStringList list;
    for (const Character& c : m_characters) {
        if (!c.category.isEmpty() && !list.contains(c.category, Qt::CaseInsensitive))
            list << c.category;
    }
    std::sort(list.begin(), list.end(),
              [](const QString& a, const QString& b) { return a.compare(b, Qt::CaseInsensitive) < 0; });
    return list;
}

QList<Character> CharacterLibrary::search(const QString& text, const QString& category) const
{
    const QString needle = text.trimmed();
    QList<Character> out;
    for (const Character& c : m_characters) {
        if (!category.isEmpty() && c.category.compare(category, Qt::CaseInsensitive) != 0)
            continue;
        if (!needle.isEmpty() && !c.name.contains(needle, Qt::CaseInsensitive) &&
            !c.category.contains(needle, Qt::CaseInsensitive))
            continue;
        out << c;
    }
    return out;
}

QStringList CharacterLibrary::charactersUsingAsset(const QString& assetId) const
{
    QStringList names;
    for (const Character& c : m_characters) {
        if (c.imageAssetIds().contains(assetId))
            names << c.name;
    }
    return names;
}

QString CharacterLibrary::uniqueName(const QString& base) const
{
    const QString trimmed = base.trimmed().left(kMaxNameLength - 4);
    auto taken = [&](const QString& n) {
        return std::any_of(m_characters.begin(), m_characters.end(),
                           [&](const Character& c) { return c.name.compare(n, Qt::CaseInsensitive) == 0; });
    };
    if (!taken(trimmed))
        return trimmed;
    for (int i = 2; i < 10000; ++i) {
        const QString candidate = QStringLiteral("%1 %2").arg(trimmed).arg(i);
        if (!taken(candidate))
            return candidate;
    }
    return trimmed;
}

Result<QString> CharacterLibrary::add(const Character& character, const QString& undoText)
{
    Character c = character;
    c.name = c.name.trimmed();
    c.category = c.category.trimmed();
    if (QUuid::fromString(c.id).isNull() || contains(c.id))
        c.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (!c.createdUtc.isValid())
        c.createdUtc = now;
    c.modifiedUtc = now;
    if (auto st = validateCharacter(c); !st.ok())
        return st;

    const QString text = undoText.isEmpty() ? QStringLiteral("Add \"%1\"").arg(c.name) : undoText;
    m_undo.push(new document::AddCommand<CharacterLibrary, Character>(*this, c, text));
    return c.id;
}

Status CharacterLibrary::update(const Character& character, const QString& undoText, int mergeKey)
{
    const Character* existing = find(character.id);
    if (!existing)
        return Status::failure(QStringLiteral("The character no longer exists."));
    Character c = character;
    c.name = c.name.trimmed();
    c.category = c.category.trimmed();
    if (auto st = validateCharacter(c); !st.ok())
        return st;
    if (sameIgnoringTime(c, *existing))
        return Status::success();
    c.modifiedUtc = QDateTime::currentDateTimeUtc();
    m_undo.push(new document::UpdateCommand<CharacterLibrary, Character>(*this, *existing, c, undoText,
                                                                        kUpdateCommandIdBase, mergeKey));
    return Status::success();
}

Status CharacterLibrary::remove(const QString& id)
{
    const Character* existing = find(id);
    if (!existing)
        return Status::failure(QStringLiteral("The character no longer exists."));
    m_undo.push(new document::RemoveCommand<CharacterLibrary, Character>(
        *this, *existing, QStringLiteral("Delete \"%1\"").arg(existing->name)));
    return Status::success();
}

Result<QString> CharacterLibrary::duplicate(const QString& id)
{
    const Character* existing = find(id);
    if (!existing)
        return Status::failure(QStringLiteral("The character no longer exists."));
    Character copy = *existing;
    copy.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    copy.name = uniqueName(existing->name + QStringLiteral(" copy"));
    copy.createdUtc = QDateTime();
    return add(copy, QStringLiteral("Duplicate \"%1\"").arg(existing->name));
}

void CharacterLibrary::insertRaw(const Character& character)
{
    if (contains(character.id))
        return;
    m_characters << character;
    sortCharacters();
    emit characterAdded(character.id);
}

void CharacterLibrary::removeRaw(const QString& id)
{
    const int i = indexOf(id);
    if (i < 0)
        return;
    m_characters.removeAt(i);
    emit characterRemoved(id);
}

void CharacterLibrary::replaceRaw(const Character& character)
{
    const int i = indexOf(character.id);
    if (i < 0)
        return;
    const bool renamed = m_characters.at(i).name != character.name;
    m_characters[i] = character;
    if (renamed)
        sortCharacters();
    emit characterChanged(character.id);
}

QList<DocumentFileStore::Document> CharacterLibrary::documents() const
{
    QList<DocumentFileStore::Document> out;
    for (const Character& c : m_characters)
        out << DocumentFileStore::Document{c.id, c.toJsonBytes(), c.name};
    return out;
}

Status CharacterLibrary::saveToDisk() { return m_store.save(documents(), QStringLiteral("Character")); }

Status CharacterLibrary::writeAllTo(const QString& dir) const { return DocumentFileStore::writeAll(dir, documents()); }

QStringList CharacterLibrary::unmanagedFiles() const { return m_store.untrackedFiles(); }

QByteArray CharacterLibrary::snapshot() const
{
    QJsonArray array;
    for (const Character& c : m_characters)
        array.append(c.toJson());
    QJsonObject root;
    root[QStringLiteral("format")] = QStringLiteral("cartoonforge-character-snapshot");
    root[QStringLiteral("characters")] = array;
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

Status CharacterLibrary::restoreSnapshot(const QByteArray& data)
{
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject() ||
        doc.object().value(QStringLiteral("format")).toString() != QStringLiteral("cartoonforge-character-snapshot"))
        return Status::failure(QStringLiteral("The autosaved characters are damaged."));

    QList<Character> restored;
    for (const QJsonValue& v : doc.object().value(QStringLiteral("characters")).toArray()) {
        auto c = Character::fromJson(v.toObject());
        if (!c.ok())
            return Status::failure(QStringLiteral("An autosaved character is damaged: %1").arg(c.error()));
        restored << c.value();
    }
    m_characters = restored;
    sortCharacters();
    emit libraryReset();
    return Status::success();
}

Status CharacterLibrary::exportCharacter(const QString& id, const QString& filePath, const AssetManager& assets) const
{
    const Character* c = find(id);
    if (!c)
        return Status::failure(QStringLiteral("The character no longer exists."));

    QJsonArray images;
    for (const QString& assetId : c->imageAssetIds()) {
        QString layerName;
        for (const ImageLayer& layer : c->layers) {
            if (layer.assetId == assetId && layerName.isEmpty())
                layerName = layer.name;
        }
        if (layerName.isEmpty())
            layerName = QStringLiteral("picture");
        auto record = assets.find(assetId);
        if (!record.ok())
            return record.status();
        if (!record.value()) {
            return Status::failure(
                QStringLiteral("Layer \"%1\" uses an image that is no longer in the asset library.").arg(layerName));
        }
        const QString path = assets.absolutePath(*record.value());
        auto bytes = fs::readFile(path, kMaxExportFileBytes);
        if (!bytes.ok()) {
            return Status::failure(QStringLiteral("The image of layer \"%1\" is missing or unreadable (%2).")
                                       .arg(layerName, bytes.error()));
        }
        QJsonObject img;
        img[QStringLiteral("assetId")] = assetId;
        img[QStringLiteral("name")] = record.value()->name;
        img[QStringLiteral("fileName")] = QFileInfo(path).fileName();
        img[QStringLiteral("sha256")] =
            QString::fromLatin1(QCryptographicHash::hash(bytes.value(), QCryptographicHash::Sha256).toHex());
        img[QStringLiteral("data")] = QString::fromLatin1(bytes.value().toBase64());
        images.append(img);
    }

    QJsonObject root;
    root[QStringLiteral("format")] = kCharacterExportFormatId;
    root[QStringLiteral("formatVersion")] = kCharacterExportVersion;
    root[QStringLiteral("character")] = c->toJson();
    root[QStringLiteral("images")] = images;
    return fs::writeFileAtomic(filePath, QJsonDocument(root).toJson(QJsonDocument::Indented));
}

Result<QString> CharacterLibrary::importCharacter(const QString& filePath, AssetManager& assets)
{
    auto bytes = fs::readFile(filePath, kMaxExportFileBytes);
    if (!bytes.ok())
        return bytes.status();

    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(bytes.value(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return Status::failure(QStringLiteral("\"%1\" is damaged or is not a character file.").arg(native(filePath)));
    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("format")).toString() != kCharacterExportFormatId)
        return Status::failure(QStringLiteral("\"%1\" is not a CartoonForge character file.").arg(native(filePath)));
    const int version = root.value(QStringLiteral("formatVersion")).toInt(-1);
    if (version > kCharacterExportVersion) {
        return Status::failure(QStringLiteral("This character file was made by a newer version of CartoonForge "
                                              "Studio. Please update the application."));
    }
    if (version < 1)
        return Status::failure(QStringLiteral("The character file has an invalid format version."));

    auto parsed = Character::fromJson(root.value(QStringLiteral("character")).toObject());
    if (!parsed.ok())
        return parsed.status();
    Character c = parsed.value();

    // Decode and verify every image before touching the asset library.
    struct PendingImage {
        QString oldId;
        QString fileName;
        QByteArray data;
    };
    QList<PendingImage> pending;
    for (const QJsonValue& v : root.value(QStringLiteral("images")).toArray()) {
        const QJsonObject img = v.toObject();
        PendingImage p;
        p.oldId = img.value(QStringLiteral("assetId")).toString();
        p.fileName = fs::sanitizeFileName(img.value(QStringLiteral("fileName")).toString());
        p.data = QByteArray::fromBase64(img.value(QStringLiteral("data")).toString().toLatin1());
        const QString sha =
            QString::fromLatin1(QCryptographicHash::hash(p.data, QCryptographicHash::Sha256).toHex());
        if (p.data.isEmpty() || sha != img.value(QStringLiteral("sha256")).toString())
            return Status::failure(QStringLiteral("An image inside the character file is damaged."));
        if (p.fileName.isEmpty() || !AssetManager::categoryForFile(p.fileName))
            return Status::failure(QStringLiteral("An image inside the character file has an unsupported type."));
        pending << p;
    }
    for (const ImageLayer& layer : c.layers) {
        if (std::none_of(pending.begin(), pending.end(), [&](const PendingImage& p) { return p.oldId == layer.assetId; }))
            return Status::failure(QStringLiteral("The character file is missing the image of layer \"%1\".")
                                       .arg(layer.name));
    }
    for (const CharacterPicture& picture : c.pictures) {
        if (std::none_of(pending.begin(), pending.end(),
                         [&](const PendingImage& p) { return p.oldId == picture.assetId; }))
            return Status::failure(QStringLiteral("The character file is missing one of its pictures."));
    }

    // Import images through a temporary folder inside the project.
    QHash<QString, QString> idMap;
    const QString tempDir = QDir(QFileInfo(m_store.directory()).absolutePath())
                                .filePath(QStringLiteral(".cache/import-") +
                                          QUuid::createUuid().toString(QUuid::Id128).left(8));
    if (auto st = fs::ensureDir(tempDir); !st.ok())
        return st;
    Status failure = Status::success();
    for (const PendingImage& p : pending) {
        const QString tempFile = QDir(tempDir).filePath(p.fileName);
        if (auto st = fs::writeFileAtomic(tempFile, p.data); !st.ok()) {
            failure = st;
            break;
        }
        auto imported = assets.importFile(tempFile);
        if (!imported.ok()) {
            failure = imported.status();
            break;
        }
        idMap.insert(p.oldId, imported.value().record.id);
    }
    QDir(tempDir).removeRecursively();
    if (!failure.ok())
        return failure;

    for (ImageLayer& layer : c.layers)
        layer.assetId = idMap.value(layer.assetId);
    for (CharacterPicture& picture : c.pictures)
        picture.assetId = idMap.value(picture.assetId);
    c.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    c.name = uniqueName(c.name);
    c.createdUtc = QDateTime();
    return add(c, QStringLiteral("Import \"%1\"").arg(c.name));
}

} // namespace cf::character
