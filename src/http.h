/*****************************************************************************
 *
 * @file http.h
 * @author B. Landis
 * @date 2026-10-20
 *
 * @details
 * A small HTTP/1.1 request parser and response writer for CollabServer.
 *
 * TCP delivers a stream of bytes, not whole requests, so the server keeps
 * what it has received in a buffer and calls parse_request() each time more
 * arrives. Once a full request (headers and body) is in the buffer it is
 * removed from the front and returned; anything after it is left for the
 * next call, so keep-alive and pipelined requests work.
 *
 * Only what the collab protocol needs is supported: origin-form targets
 * ("/api/edit?x=1"), Content-Length bodies, no chunked encoding.
 *
 *****************************************************************************/

#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QUrlQuery>

namespace http
{

constexpr qsizetype kMaxHeaderBytes = 16 * 1024;
constexpr qsizetype kMaxBodyBytes = 64 * 1024;

/// One parsed request
struct Request
{
    QByteArray method;                       ///< "GET", "POST", ...
    QString path;                            ///< decoded, without the query
    QUrlQuery query;                         ///< ?since=4 etc.
    QHash<QByteArray, QByteArray> headers;   ///< names in lower case
    QByteArray body;
    bool keep_alive = true;                  ///< leave the socket open after

    /// Header value by name (any case), empty if missing
    QByteArray header(const QByteArray &name) const
    {
        return headers.value(name.toLower());
    }
};

enum class ParseStatus
{
    NeedMore,   ///< no full request yet, buffer left alone
    Done,       ///< request filled in and removed from the buffer
    Error       ///< malformed, reply with error_status and close
};

/// Why a request was rejected
struct ParseError
{
    int status = 400;   ///< HTTP status to answer with
    QString reason;
};

/*****************************************************************************
 * @brief Takes one complete request off the front of buffer
 * @param[in,out] buffer Bytes received so far
 * @param[out] out The request, set when Done is returned
 * @param[out] error Set when Error is returned
 *****************************************************************************/
ParseStatus parse_request(QByteArray &buffer, Request &out, ParseError &error);

/// Standard reason phrase for a status code ("OK", "Not Found", ...)
const char *reason_phrase(int status);

/*****************************************************************************
 * @brief Builds a full response: status line, headers and body
 * @param[in] status HTTP status code
 * @param[in] body Response body
 * @param[in] keep_alive false adds "Connection: close"
 * @param[in] content_type Value of the Content-Type header
 *****************************************************************************/
QByteArray response(int status, const QByteArray &body, bool keep_alive,
                    const char *content_type = "application/json");

} // namespace http
