#pragma once

#include "core/style/VideoStyle.h"
#include "core/util/Result.h"

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

/// A written story and the storyboard made from it (Story Studio).
///
/// The storyboard is its own editable data: it is made from the text once
/// ("Make Storyboard") and then changed by hand. Building turns it into
/// ordinary scenes and characters, so nothing in the rest of the app knows
/// that a scene came from a story (TD-022).
namespace cf::story {

inline constexpr int kMaxStoryTextLength = 200000;
inline constexpr int kMaxStoryScenes = 200;
inline constexpr int kMaxBeatsPerScene = 500;
inline constexpr int kMaxCastMembers = 100;
inline constexpr int kMaxNameLength = 60;
inline constexpr int kMaxBeatTextLength = 2000;
inline constexpr double kMinBeatSeconds = 0.25;
inline constexpr double kMaxBeatSeconds = 60.0;

enum class BeatKind {
    Action,   ///< A character does something (motion and/or expression)
    Dialogue, ///< A character says a line (talks; placeholder on the Dialogue sound track)
    Narration ///< Told by a narrator (placeholder on the Narrator sound track)
};

QString toString(BeatKind kind);
QString displayName(BeatKind kind);
std::optional<BeatKind> beatKindFromString(const QString& id);

/// One moment of a scene, played after the one before it (or together with
/// it when withPrevious is set).
struct StoryBeat {
    BeatKind kind = BeatKind::Action;
    QString character;  ///< Story name of the character; empty for narration
    QString text;       ///< The sentence, or the spoken line
    QString motion;     ///< Motion preset id; empty = no motion
    QString expression; ///< Expression id; empty = unchanged
    double seconds = 2.0;
    bool withPrevious = false; ///< Starts at the same time as the beat before
    QString note;              ///< What could not be turned into animation
    /// The light changes with this moment: a light change id
    /// (scene::lightChanges(), e.g. "light-sunset"); empty = no change (TD-035).
    QString light;

    friend bool operator==(const StoryBeat&, const StoryBeat&) = default;
};

/// A thing drawn for a scene (TD-044): the story's word for it and its
/// picture. Things a scene's moments name without one are simple shapes.
struct StoryProp {
    QString name;    ///< "biscuit packet"
    QString assetId; ///< Picture (transparent background)

    friend bool operator==(const StoryProp&, const StoryProp&) = default;
};

struct StoryScene {
    QString title;
    QString setting = QStringLiteral("blank"); ///< Scene template id
    QStringList characters;                    ///< Story names, in order of appearance
    QList<StoryBeat> beats;
    /// Lighting preset id (scene::lightingPresets, e.g. "evening");
    /// empty = the background's own light (TD-031).
    QString light;
    /// Weather id (scene::WeatherKind, e.g. "rain"); empty = none (TD-047).
    QString weather;
    /// The camera stays still; otherwise it moves with the story (TD-031).
    bool stillCamera = false;
    /// Background picture drawn by AI (asset id, TD-037); empty = the
    /// scene template's shapes.
    QString picture;
    /// Things drawn for this scene (TD-044).
    QList<StoryProp> props;
    QString sceneId; ///< Scene built from this one (empty = not built yet)

    /// Length of the scene's beats (without the lead-in and the end pause).
    double seconds() const;

    friend bool operator==(const StoryScene&, const StoryScene&) = default;
};

/// Which library character plays a story name.
struct CastMember {
    QString name;
    QString characterId; ///< Empty = a new character is made when building
    QString voiceId;     ///< Voice that speaks the lines (empty = chosen automatically)

    friend bool operator==(const CastMember&, const CastMember&) = default;
};

struct Storyboard {
    QList<StoryScene> scenes;
    QList<CastMember> cast;

    bool isEmpty() const { return scenes.isEmpty() && cast.isEmpty(); }
    const CastMember* castMember(const QString& name) const;
    CastMember* castMember(const QString& name);
    int beatCount() const;

    friend bool operator==(const Storyboard&, const Storyboard&) = default;
};

/// What project.json keeps under "story".
struct StoryDocument {
    QString text;
    Storyboard board;
    QString narratorVoice; ///< Empty = the default voice
    /// Style taken from a video (TD-036); empty = the app's own colours.
    style::VideoStyle style;
    QJsonObject unknownFields;

    bool isEmpty() const
    {
        return text.isEmpty() && board.isEmpty() && narratorVoice.isEmpty() && style.isEmpty() &&
               unknownFields.isEmpty();
    }

    QJsonObject toJson() const;
    static Result<StoryDocument> fromJson(const QJsonObject& json);

    friend bool operator==(const StoryDocument&, const StoryDocument&) = default;
};

/// Scene templates a story scene can use ("blank" first).
QStringList storySettings();
/// Lights a story scene can ask for (lighting preset ids, without "none").
QStringList storyLights();
/// Light changes a moment can have (scene::lightChanges ids).
QStringList storyLightChanges();

Status validateStory(const StoryDocument& story);

/// Case-insensitive comparison used for story names.
bool sameName(const QString& a, const QString& b);

} // namespace cf::story
