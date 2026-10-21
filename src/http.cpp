/*****************************************************************************
 *
 * @file http.cpp
 * @author B. Landis
 * @date 2026-10-20
 *
 * @details
 * Implementation of the HTTP request parser. See http.h.
 *
 *****************************************************************************/

#include "http.h"

#include <QList>
#include <QUrl>

namespace http
{

namespace
{

ParseStatus fail(ParseError &error, int status, const QString &reason)
{
    error.status = status;
    error.reason = reason;
    return ParseStatus::Error;
}

/// Header names are tokens: visible ASCII except separators
bool is_token(const QByteArray &s)
{
    if (s.isEmpty()) return false;
    for (char ch : s)
    {
        const auto u = static_cast<unsigned char>(ch);
        if (u <= 32 || u >= 127 || QByteArray("()<>@,;:\\\"/[]?={}").contains(ch))
            return false;
    }
    return true;
}

} // namespace

ParseStatus parse_request(QByteArray &buffer, Request &out, ParseError &error)
{
    const qsizetype end = buffer.indexOf("\r\n\r\n");
    if (end < 0)
    {
        if (buffer.size() > kMaxHeaderBytes)
            return fail(error, 431, "headers too large");
        return ParseStatus::NeedMore;
    }
    if (end > kMaxHeaderBytes)
        return fail(error, 431, "headers too large");

    const QList<QByteArray> lines = buffer.left(end).split('\n');

    // Request line: METHOD SP target SP HTTP/1.x
    const QList<QByteArray> parts = lines[0].trimmed().split(' ');
    if (parts.size() != 3 || !is_token(parts[0]))
        return fail(error, 400, "bad request line");
    const QByteArray &target = parts[1];
    const QByteArray &version = parts[2];
    if (version != "HTTP/1.1" && version != "HTTP/1.0")
        return fail(error, 505, "only HTTP/1.0 and HTTP/1.1 are supported");
    if (!target.startsWith('/'))
        return fail(error, 400, "target must be a path");

    Request req;
    req.method = parts[0];

    const qsizetype q = target.indexOf('?');
    req.path = QUrl::fromPercentEncoding(target.left(q < 0 ? target.size() : q));
    if (q >= 0)
        req.query = QUrlQuery(QString::fromUtf8(target.mid(q + 1)));

    for (qsizetype i = 1; i < lines.size(); ++i)
    {
        QByteArray line = lines[i];
        if (line.endsWith('\r')) line.chop(1);
        if (line.isEmpty()) continue;
        if (line[0] == ' ' || line[0] == '\t')
            return fail(error, 400, "folded headers are not supported");
        const qsizetype colon = line.indexOf(':');
        if (colon <= 0)
            return fail(error, 400, "bad header line");
        const QByteArray name = line.left(colon).toLower();
        if (!is_token(name))
            return fail(error, 400, "bad header name");
        const QByteArray value = line.mid(colon + 1).trimmed();
        if (req.headers.contains(name))
        {
            if (name == "content-length" && req.headers[name] != value)
                return fail(error, 400, "conflicting Content-Length");
            req.headers[name] += ", " + value;
        }
        else
            req.headers.insert(name, value);
    }

    if (req.headers.contains("transfer-encoding"))
        return fail(error, 501, "chunked bodies are not supported");

    qsizetype length = 0;
    if (req.headers.contains("content-length"))
    {
        // Content-Length: 5, 5 is allowed above; take the first value
        const QByteArray v = req.headers["content-length"].split(',')[0].trimmed();
        bool ok = !v.isEmpty();
        for (char ch : v) ok = ok && ch >= '0' && ch <= '9';
        if (!ok || v.size() > 12)
            return fail(error, 400, "bad Content-Length");
        length = v.toLongLong();
        if (length > kMaxBodyBytes)
            return fail(error, 413, "body too large");
    }

    const qsizetype body_start = end + 4;
    if (buffer.size() - body_start < length)
        return ParseStatus::NeedMore;
    req.body = buffer.mid(body_start, length);
    buffer.remove(0, body_start + length);

    const QByteArray connection = req.header("connection").toLower();
    if (version == "HTTP/1.1")
        req.keep_alive = !connection.contains("close");
    else
        req.keep_alive = connection.contains("keep-alive");

    out = std::move(req);
    return ParseStatus::Done;
}

const char *reason_phrase(int status)
{
    switch (status)
    {
        case 200: return "OK";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 409: return "Conflict";
        case 410: return "Gone";
        case 413: return "Payload Too Large";
        case 415: return "Unsupported Media Type";
        case 431: return "Request Header Fields Too Large";
        case 500: return "Internal Server Error";
        case 501: return "Not Implemented";
        case 503: return "Service Unavailable";
        case 505: return "HTTP Version Not Supported";
        default:  return "Unknown";
    }
}

QByteArray response(int status, const QByteArray &body, bool keep_alive,
                    const char *content_type)
{
    QByteArray out;
    out += "HTTP/1.1 " + QByteArray::number(status) + ' ' + reason_phrase(status) + "\r\n";
    out += "Content-Type: " + QByteArray(content_type) + "\r\n";
    out += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    out += "Cache-Control: no-store\r\n";
    out += keep_alive ? "Connection: keep-alive\r\n" : "Connection: close\r\n";
    out += "\r\n";
    out += body;
    return out;
}

} // namespace http
