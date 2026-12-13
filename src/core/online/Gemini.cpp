#include "core/online/Gemini.h"

#include <QBuffer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTimer>

#include <cmath>

namespace cf::online {

QUrl endpoint(const GeminiSettings& settings, const QString& model)
{
    QString base = settings.baseUrl.trimmed();
    while (base.endsWith(QLatin1Char('/')))
        base.chop(1);
    return QUrl(QStringLiteral("%1/models/%2:generateContent").arg(base, model.trimmed()));
}

QString aspectRatioFor(const QSize& size)
{
    static const QList<std::pair<int, int>> ratios = {{1, 1}, {2, 3}, {3, 2}, {3, 4}, {4, 3},
                                                      {4, 5}, {5, 4}, {9, 16}, {16, 9}, {21, 9}};
    if (size.width() <= 0 || size.height() <= 0)
        return QStringLiteral("1:1");
    const double want = std::log(double(size.width()) / size.height());
    std::pair<int, int> best = ratios.first();
    for (const auto& r : ratios) {
        if (std::abs(std::log(double(r.first) / r.second) - want) <
            std::abs(std::log(double(best.first) / best.second) - want))
            best = r;
    }
    return QStringLiteral("%1:%2").arg(best.first).arg(best.second);
}

QJsonObject imageRequest(const QString& prompt, const QSize& size, const QImage& reference)
{
    QJsonArray parts{QJsonObject{{QStringLiteral("text"), prompt}}};
    if (!reference.isNull()) {
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        reference.save(&buffer, "PNG");
        parts.append(QJsonObject{{QStringLiteral("inlineData"),
                                  QJsonObject{{QStringLiteral("mimeType"), QStringLiteral("image/png")},
                                              {QStringLiteral("data"), QString::fromLatin1(png.toBase64())}}}});
    }
    return QJsonObject{
        {QStringLiteral("contents"), QJsonArray{QJsonObject{{QStringLiteral("parts"), parts}}}},
        {QStringLiteral("generationConfig"),
         QJsonObject{{QStringLiteral("responseModalities"), QJsonArray{QStringLiteral("IMAGE")}},
                     {QStringLiteral("imageConfig"),
                      QJsonObject{{QStringLiteral("aspectRatio"), aspectRatioFor(size)}}}}}};
}

QJsonObject textRequest(const QString& prompt, bool json)
{
    QJsonObject body{{QStringLiteral("contents"),
                      QJsonArray{QJsonObject{{QStringLiteral("parts"),
                                              QJsonArray{QJsonObject{{QStringLiteral("text"), prompt}}}}}}}};
    if (json)
        body[QStringLiteral("generationConfig")] =
            QJsonObject{{QStringLiteral("responseMimeType"), QStringLiteral("application/json")}};
    return body;
}

namespace {

Result<QJsonArray> answerParts(const QByteArray& body)
{
    QJsonParseError error{};
    const QJsonObject root = QJsonDocument::fromJson(body, &error).object();
    if (error.error != QJsonParseError::NoError)
        return Status::failure(QObject::tr("Gemini's answer could not be read."));
    const QString blocked = root.value(QStringLiteral("promptFeedback")).toObject().value(QStringLiteral("blockReason")).toString();
    if (!blocked.isEmpty())
        return Status::failure(QObject::tr("Gemini would not do this (it was blocked: %1). Try other words.")
                                   .arg(blocked));
    const QJsonArray candidates = root.value(QStringLiteral("candidates")).toArray();
    if (candidates.isEmpty())
        return Status::failure(QObject::tr("Gemini gave no answer. Try again."));
    const QJsonObject first = candidates.first().toObject();
    const QJsonArray parts = first.value(QStringLiteral("content")).toObject().value(QStringLiteral("parts")).toArray();
    const QString reason = first.value(QStringLiteral("finishReason")).toString();
    if (parts.isEmpty()) {
        if (reason.contains(QStringLiteral("SAFETY")) || reason.contains(QStringLiteral("PROHIBITED")))
            return Status::failure(
                QObject::tr("Gemini would not do this (it was blocked: %1). Try other words.").arg(reason));
        return Status::failure(QObject::tr("Gemini gave an empty answer (%1). Try again.")
                                   .arg(reason.isEmpty() ? QStringLiteral("no reason") : reason));
    }
    return parts;
}

} // namespace

Result<QImage> imageFromResponse(const QByteArray& body)
{
    auto parts = answerParts(body);
    if (!parts.ok())
        return parts.status();
    for (const QJsonValue& v : parts.value()) {
        QJsonObject data = v.toObject().value(QStringLiteral("inlineData")).toObject();
        if (data.isEmpty())
            data = v.toObject().value(QStringLiteral("inline_data")).toObject();
        const QByteArray bytes = QByteArray::fromBase64(data.value(QStringLiteral("data")).toString().toLatin1());
        if (bytes.isEmpty())
            continue;
        QImage image = QImage::fromData(bytes);
        if (!image.isNull())
            return image;
    }
    return Status::failure(QObject::tr("Gemini answered without a picture. Try again."));
}

Result<QString> textFromResponse(const QByteArray& body)
{
    auto parts = answerParts(body);
    if (!parts.ok())
        return parts.status();
    QString text;
    for (const QJsonValue& v : parts.value()) {
        const QJsonObject part = v.toObject();
        if (part.value(QStringLiteral("thought")).toBool())
            continue;
        text += part.value(QStringLiteral("text")).toString();
    }
    if (text.trimmed().isEmpty())
        return Status::failure(QObject::tr("Gemini answered without words. Try again."));
    return text.trimmed();
}

QString errorMessage(int httpStatus, const QByteArray& body, const QString& model)
{
    const QJsonObject error = QJsonDocument::fromJson(body).object().value(QStringLiteral("error")).toObject();
    const QString status = error.value(QStringLiteral("status")).toString();
    const QString message = error.value(QStringLiteral("message")).toString();
    const QString text = QString::fromUtf8(body);
    if (text.contains(QStringLiteral("API_KEY_INVALID")) || message.contains(QStringLiteral("API key not valid")))
        return QObject::tr("Google did not accept the API key. Check it in Settings → Online AI.");
    switch (httpStatus) {
    case 400:
        if (status == QLatin1String("FAILED_PRECONDITION"))
            return QObject::tr("Gemini cannot be used with this key yet (the free use may not be offered in your "
                               "country): turn on billing in Google AI Studio.");
        return QObject::tr("Gemini did not understand the request: %1").arg(message.left(200));
    case 401:
    case 403:
        return QObject::tr("Google refused the key (it may be blocked or limited, or need billing). Check it in "
                           "Google AI Studio.");
    case 402: return QObject::tr("Your prepaid Gemini credit is used up. Add credit in Google AI Studio.");
    case 404:
        return QObject::tr("Gemini has no model named \"%1\". Check the model name in Settings → Online AI.")
            .arg(model);
    case 429:
        return QObject::tr("Gemini's limit was reached (too many requests, or the spending limit). Wait a minute "
                           "and try again.");
    case 500:
    case 503:
    case 504: return QObject::tr("Gemini is busy or did not answer in time. Try again in a moment.");
    default: break;
    }
    if (httpStatus == 0)
        return QObject::tr("Gemini could not be reached. Is the computer online?");
    return QObject::tr("Gemini answered with an error (%1): %2").arg(httpStatus).arg(message.left(200));
}

QString characterPrompt(const QString& description)
{
    return QStringLiteral(
               "A 2D cartoon character for an animated film: %1. Full body from head to feet, seen straight from "
               "the front, standing in a T-pose: both arms held straight out to the sides, level with the "
               "shoulders, hands open; legs straight and a little apart; face looking at the viewer with a "
               "friendly neutral expression. One character only, centred, the whole body in view with some space "
               "around it, on a plain pure white background. Clean flat colours and clear dark outlines. No "
               "shadow, no ground, no scenery, no text.")
        .arg(description.simplified());
}

QString motionPrompt(const QStringList& verbs, const QList<std::pair<QString, QString>>& motions)
{
    QStringList list;
    for (const auto& [id, name] : motions)
        list << QStringLiteral("%1 (%2)").arg(id, name);
    return QStringLiteral(
               "A cartoon app shows story actions with ready-made body motions. For each verb below, choose the "
               "one motion that looks most like it, or \"none\" if nothing fits.\n"
               "Motions (id and name): %1.\n"
               "Verbs: %2.\n"
               "Answer with JSON only: an object whose keys are the verbs exactly as given and whose values are "
               "motion ids or \"none\".")
        .arg(list.join(QStringLiteral(", ")), verbs.join(QStringLiteral(", ")));
}

QHash<QString, QString> motionsFromAnswer(const QString& answer, const QStringList& verbs,
                                          const QStringList& motionIds)
{
    QString text = answer.trimmed();
    // A fenced block ("```json … ```") is taken from inside.
    static const QRegularExpression fence(QStringLiteral("```(?:json)?\\s*([\\s\\S]*?)```"));
    if (const auto m = fence.match(text); m.hasMatch())
        text = m.captured(1).trimmed();
    const QJsonObject o = QJsonDocument::fromJson(text.toUtf8()).object();
    QHash<QString, QString> out;
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        const QString verb = it.key().trimmed();
        const QString id = it.value().toString().trimmed().toLower();
        for (const QString& v : verbs) {
            if (v.compare(verb, Qt::CaseInsensitive) == 0 && motionIds.contains(id))
                out.insert(v, id);
        }
    }
    return out;
}

// --------------------------------------------------------------------------

GeminiJob::GeminiJob(GeminiSettings settings, Kind kind, QJsonObject body, QObject* parent)
    : QObject(parent)
    , m_settings(std::move(settings))
    , m_kind(kind)
    , m_body(std::move(body))
{
}

GeminiJob::~GeminiJob()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
    }
}

void GeminiJob::start()
{
    if (isRunning())
        return;
    const QString model = m_kind == Kind::Image ? m_settings.imageModel : m_settings.textModel;
    if (!m_settings.usable()) {
        QTimer::singleShot(0, this, [this] {
            emit finished(Status::failure(tr("Turn on Online AI and enter your Gemini API key in Settings.")));
        });
        return;
    }
    if (!m_network)
        m_network = new QNetworkAccessManager(this);
    QNetworkRequest request(endpoint(m_settings, model));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    // In a header, never in the address: addresses end up in logs.
    request.setRawHeader("x-goog-api-key", m_settings.apiKey.trimmed().toUtf8());
    request.setTransferTimeout(kTimeoutSeconds * 1000);
    m_cancelled = false;
    m_reply = m_network->post(request, QJsonDocument(m_body).toJson(QJsonDocument::Compact));
    connect(m_reply, &QNetworkReply::finished, this, &GeminiJob::done);
}

void GeminiJob::cancel()
{
    if (!m_reply)
        return;
    m_cancelled = true;
    m_reply->abort();
}

void GeminiJob::done()
{
    QNetworkReply* reply = m_reply;
    m_reply = nullptr;
    if (!reply)
        return;
    reply->deleteLater();
    const QString model = m_kind == Kind::Image ? m_settings.imageModel : m_settings.textModel;
    if (m_cancelled) {
        emit finished(Status::failure(tr("Stopped.")));
        return;
    }
    const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();
    if (reply->error() == QNetworkReply::OperationCanceledError || reply->error() == QNetworkReply::TimeoutError) {
        emit finished(Status::failure(tr("Gemini did not answer within %n minute(s). Try again.", nullptr,
                                         kTimeoutSeconds / 60)));
        return;
    }
    if (http != 200) {
        emit finished(Status::failure(errorMessage(http, body, model)));
        return;
    }
    if (m_kind == Kind::Image) {
        auto image = imageFromResponse(body);
        if (!image.ok()) {
            emit finished(image.status());
            return;
        }
        m_image = image.value();
    } else {
        auto text = textFromResponse(body);
        if (!text.ok()) {
            emit finished(text.status());
            return;
        }
        m_text = text.value();
    }
    emit finished(Status::success());
}

} // namespace cf::online
