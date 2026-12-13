#pragma once

#include "core/util/Result.h"

#include <QHash>
#include <QImage>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <utility>

class QNetworkAccessManager;
class QNetworkReply;

/// The optional online helper (TD-053): Google's Gemini API draws
/// backgrounds, things and character pictures and answers small questions
/// (which motion fits a verb). It is off until the user turns it on and
/// gives their own API key; it needs the internet, may cost money, and
/// sends the words of the request to Google. Everything else
/// in the app keeps working without it.
namespace cf::online {

inline const QString kDefaultImageModel = QStringLiteral("gemini-3.1-flash-lite-image");
inline const QString kDefaultTextModel = QStringLiteral("gemini-3.5-flash-lite");
inline const QString kDefaultBaseUrl = QStringLiteral("https://generativelanguage.googleapis.com/v1beta");
/// Where a key is made (shown to the user, not opened by itself).
inline const QString kKeyPage = QStringLiteral("https://aistudio.google.com/apikey");

struct GeminiSettings {
    bool enabled = false;
    QString apiKey;
    QString imageModel = kDefaultImageModel;
    QString textModel = kDefaultTextModel;
    QString baseUrl = kDefaultBaseUrl; ///< Tests point it at a stand-in server

    /// Turned on and with a key.
    bool usable() const { return enabled && !apiKey.trimmed().isEmpty(); }
};

/// The generateContent address of a model ("" model = none).
QUrl endpoint(const GeminiSettings& settings, const QString& model);

/// The supported picture shape nearest to size ("16:9", "1:1" …).
QString aspectRatioFor(const QSize& size);

/// Asks for one picture from words, in the shape of size; with reference,
/// that picture is sent along (to change it).
QJsonObject imageRequest(const QString& prompt, const QSize& size, const QImage& reference = {});
/// Asks for a short text answer; with json, the answer is JSON only.
QJsonObject textRequest(const QString& prompt, bool json = false);

/// The picture in an answer (the first part that has one).
Result<QImage> imageFromResponse(const QByteArray& body);
/// The text of an answer (its text parts joined).
Result<QString> textFromResponse(const QByteArray& body);
/// A plain message for a failed request (never containing the key).
QString errorMessage(int httpStatus, const QByteArray& body, const QString& model);

/// What to ask for a character picture (TD-053): the description, drawn
/// full-body from the front in a clean T-pose on plain white, so the app
/// can cut it out and find its joints (TD-046).
QString characterPrompt(const QString& description);

/// What to ask for the motions of verbs the app does not know: motions are
/// {id, name}; the answer is a JSON object verb → motion id or "none".
QString motionPrompt(const QStringList& verbs, const QList<std::pair<QString, QString>>& motions);
/// The answer read: verb → motion id, only for known verbs and motion ids.
QHash<QString, QString> motionsFromAnswer(const QString& answer, const QStringList& verbs,
                                          const QStringList& motionIds);

/// One request to Gemini, in the background.
class GeminiJob : public QObject {
    Q_OBJECT

public:
    enum class Kind { Image, Text };

    GeminiJob(GeminiSettings settings, Kind kind, QJsonObject body, QObject* parent = nullptr);
    ~GeminiJob() override;

    void start();
    void cancel();
    bool isRunning() const { return m_reply != nullptr; }
    bool wasCancelled() const { return m_cancelled; }
    QImage image() const { return m_image; }
    QString text() const { return m_text; }

    static constexpr int kTimeoutSeconds = 180;

signals:
    void finished(const cf::Status& result);

private:
    void done();

    GeminiSettings m_settings;
    Kind m_kind;
    QJsonObject m_body;
    QNetworkAccessManager* m_network = nullptr;
    QNetworkReply* m_reply = nullptr; ///< Running request (deleted when done)
    QImage m_image;
    QString m_text;
    bool m_cancelled = false;
};

} // namespace cf::online
