#pragma once
// A stand-in for Google's Gemini API in tests (TD-053): a small HTTP server
// on 127.0.0.1 that records each request and answers with what the test
// says, so no key, internet or money is needed.

#include <QBuffer>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>

#include <functional>

namespace cf::test {

class FakeGemini : public QObject {
public:
    struct Request {
        QString path;
        QString apiKey; ///< The x-goog-api-key header
        QJsonObject body;
    };
    /// HTTP status and body for a request; by default an answer with a
    /// small red picture.
    std::function<std::pair<int, QByteArray>(const Request&)> answer;
    QList<Request> requests;

    FakeGemini()
    {
        answer = [](const Request&) { return std::pair{200, imageAnswer(redPicture())}; };
        m_server.listen(QHostAddress::LocalHost, 0);
        QObject::connect(&m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* s = m_server.nextPendingConnection()) {
                QObject::connect(s, &QTcpSocket::readyRead, this, [this, s] { read(s); });
                QObject::connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });
    }
    QString baseUrl() const { return QStringLiteral("http://127.0.0.1:%1/v1beta").arg(m_server.serverPort()); }

    static QImage redPicture()
    {
        QImage img(64, 64, QImage::Format_RGB32);
        img.fill(Qt::white);
        for (int y = 16; y < 48; ++y)
            for (int x = 16; x < 48; ++x)
                img.setPixel(x, y, qRgb(220, 30, 30));
        return img;
    }
    static QByteArray imageAnswer(const QImage& image, const QString& alsoText = QStringLiteral("Here it is."))
    {
        QByteArray png;
        QBuffer b(&png);
        b.open(QIODevice::WriteOnly);
        image.save(&b, "PNG");
        const QJsonArray parts{
            QJsonObject{{QStringLiteral("text"), alsoText}},
            QJsonObject{{QStringLiteral("inlineData"),
                         QJsonObject{{QStringLiteral("mimeType"), QStringLiteral("image/png")},
                                     {QStringLiteral("data"), QString::fromLatin1(png.toBase64())}}}}};
        return candidate(parts, QStringLiteral("STOP"));
    }
    static QByteArray textAnswer(const QString& text)
    {
        return candidate(QJsonArray{QJsonObject{{QStringLiteral("text"), text}}}, QStringLiteral("STOP"));
    }
    static QByteArray candidate(const QJsonArray& parts, const QString& finishReason)
    {
        QJsonObject c{{QStringLiteral("finishReason"), finishReason}};
        if (!parts.isEmpty())
            c[QStringLiteral("content")] =
                QJsonObject{{QStringLiteral("parts"), parts}, {QStringLiteral("role"), QStringLiteral("model")}};
        return QJsonDocument(QJsonObject{{QStringLiteral("candidates"), QJsonArray{c}}}).toJson();
    }
    static QByteArray errorAnswer(int code, const QString& status, const QString& message, const QString& reason = {})
    {
        QJsonObject e{{QStringLiteral("code"), code},
                      {QStringLiteral("message"), message},
                      {QStringLiteral("status"), status}};
        if (!reason.isEmpty())
            e[QStringLiteral("details")] = QJsonArray{QJsonObject{{QStringLiteral("reason"), reason}}};
        return QJsonDocument(QJsonObject{{QStringLiteral("error"), e}}).toJson();
    }

private:
    void read(QTcpSocket* s)
    {
        QByteArray& data = m_pending[s];
        data += s->readAll();
        const int end = int(data.indexOf("\r\n\r\n"));
        if (end < 0)
            return;
        const QByteArray head = data.left(end);
        int length = 0;
        QString key, path;
        const QList<QByteArray> lines = head.split('\n');
        if (!lines.isEmpty())
            path = QString::fromLatin1(lines.first().split(' ').value(1));
        for (const QByteArray& l : lines) {
            const QByteArray t = l.trimmed();
            if (t.toLower().startsWith("content-length:"))
                length = t.mid(15).trimmed().toInt();
            if (t.toLower().startsWith("x-goog-api-key:"))
                key = QString::fromUtf8(t.mid(15).trimmed());
        }
        if (data.size() < end + 4 + length)
            return;
        Request r{path, key, QJsonDocument::fromJson(data.mid(end + 4, length)).object()};
        m_pending.remove(s);
        requests << r;
        const auto [status, body] = answer(r);
        QByteArray reply = "HTTP/1.1 " + QByteArray::number(status) + (status == 200 ? " OK" : " Error") +
                           "\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(body.size()) +
                           "\r\nConnection: close\r\n\r\n" + body;
        s->write(reply);
        s->disconnectFromHost();
    }

    QTcpServer m_server;
    QHash<QTcpSocket*, QByteArray> m_pending;
};

} // namespace cf::test
