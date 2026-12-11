#pragma once

#include "core/util/Result.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>

/// Sound of one scene: tracks of clips that play imported audio assets.
///
/// Clips are placed in whole frames (like keyframes) so they stay in sync
/// with the animation; trimming and fades are in milliseconds because audio
/// needs finer steps than a frame.
namespace cf::audio {

inline constexpr int kMaxTracks = 32;
inline constexpr int kMaxClipsPerTrack = 1000;
inline constexpr double kMaxVolume = 2.0; ///< 200 %
inline constexpr qint64 kMaxClipMs = 6LL * 60 * 60 * 1000; ///< 6 hours
inline constexpr int kMaxLineLength = 2000;

struct AudioClip {
    QString id;      ///< UUID without braces, unique within the scene
    QString assetId; ///< Audio (or video) asset that is played; empty = placeholder
    QString name;
    int startFrame = 0;  ///< Where the clip starts on the scene timeline
    qint64 inMs = 0;     ///< Skipped at the start of the file (trim)
    qint64 lengthMs = 0; ///< Played part of the file
    double volume = 1.0; ///< 0..kMaxVolume
    qint64 fadeInMs = 0;
    qint64 fadeOutMs = 0;
    bool muted = false;
    /// A spoken line (made by the Story Studio): who says it and what. A
    /// placeholder keeps them so a voice can be made for it later.
    QString speaker; ///< Empty with a line = the narrator
    QString line;
    QString voiceId; ///< Set when the sound was made by a voice (not recorded)

    /// First frame after the clip at fps.
    int endFrame(double fps) const;
    /// A placeholder marks where a line will go (made by the Story Studio)
    /// and plays nothing until a recording replaces it.
    bool isPlaceholder() const { return assetId.isEmpty(); }

    friend bool operator==(const AudioClip&, const AudioClip&) = default;
};

struct AudioTrack {
    QString id;
    QString name;
    double volume = 1.0;
    bool muted = false;
    QList<AudioClip> clips; ///< Sorted by startFrame

    friend bool operator==(const AudioTrack&, const AudioTrack&) = default;
};

struct SceneAudio {
    QList<AudioTrack> tracks;

    bool isEmpty() const;
    int clipCount() const;
    /// Finds a clip; trackIndex receives its track (optional).
    const AudioClip* clip(const QString& clipId, int* trackIndex = nullptr) const;
    AudioClip* clip(const QString& clipId, int* trackIndex = nullptr);
    bool usesAsset(const QString& assetId) const;
    /// First frame after the last clip (0 when there are no clips).
    int endFrame(double fps) const;
    /// Keeps each track's clips sorted by start frame.
    void sortClips();

    QJsonArray toJson() const;
    static Result<SceneAudio> fromJson(const QJsonArray& json);

    friend bool operator==(const SceneAudio&, const SceneAudio&) = default;
};

/// New clip that plays the whole file, named after the asset.
AudioClip makeClip(const QString& assetId, const QString& name, qint64 fileDurationMs, int startFrame);
AudioTrack makeTrack(const QString& name);

Status validateSceneAudio(const SceneAudio& audio);

} // namespace cf::audio
