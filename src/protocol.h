/*****************************************************************************
 *
 * @file protocol.h
 * @author B. Landis
 * @date 2026-10-20
 *
 * @details
 * Pieces of the collab protocol shared by CollabServer and CollabClient:
 * the endpoint paths, the names used for kinds and states in JSON, and the
 * helpers both sides use to read and write JSON bodies. See server.h for
 * the full protocol.
 *
 *****************************************************************************/

#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <optional>

#include "utils.h"

namespace protocol
{

constexpr int kVersion = 1;

/// Endpoints. All bodies are JSON objects.
constexpr const char *kHello    = "/api/hello";     ///< POST, join
constexpr const char *kBye      = "/api/bye";       ///< POST, leave
constexpr const char *kEdit     = "/api/edit";      ///< POST, one edit
constexpr const char *kEvents   = "/api/events";    ///< GET ?since=<seq>
constexpr const char *kSnapshot = "/api/snapshot";  ///< GET

/// Request header carrying the token handed out by hello
constexpr const char *kTokenHeader = "X-Collab-Token";

/// Message types a client may send to kEdit
bool is_edit_type(const QString &type);

/*****************************************************************************
 * @brief Parses a JSON object from raw bytes
 * @param[in] bytes UTF-8 JSON text
 * @param[out] error Set to a short reason on failure, may be nullptr
 * @return The object, or std::nullopt if the text isn't a JSON object
 *****************************************************************************/
std::optional<QJsonObject> parse_object(const QByteArray &bytes,
                                        QString *error = nullptr);

/// Compact UTF-8 encoding of a JSON object
QByteArray to_bytes(const QJsonObject &obj);

/// Reads a whole number in [lo, hi] from a JSON value
std::optional<qint64> read_int(const QJsonValue &v, qint64 lo, qint64 hi);

/// Reads a finite number from a JSON value
std::optional<double> read_coord(const QJsonValue &v);

/// { "id": id, "pin": pin }, how wire ends are written
QJsonObject pin_json(qint64 id, int pin);

} // namespace protocol

/*****************************************************************************
 * @brief Converts a kind name used on the wire to a BasicComponents id
 * @param[in] name Name such as "AND" or "SWITCH"
 * @return The id, or std::nullopt if the name is unknown
 *****************************************************************************/
std::optional<BasicComponents> kind_from_name(const QString &name);

/*****************************************************************************
 * @brief Converts a BasicComponents id to the name used on the wire
 *****************************************************************************/
QString kind_name(BasicComponents kind);

/*****************************************************************************
 * @brief Converts a State to the name used on the wire ("ON", "OFF", ...)
 *****************************************************************************/
QString state_name(State s);

/*****************************************************************************
 * @brief Converts a wire name back to a State
 * @return The state, or std::nullopt if the name is unknown
 *****************************************************************************/
std::optional<State> state_from_name(const QJsonValue &v);
