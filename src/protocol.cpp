/*****************************************************************************
 *
 * @file protocol.cpp
 * @author B. Landis
 * @date 2026-10-20
 *
 * @details
 * Implementation of the shared protocol helpers. See protocol.h.
 *
 *****************************************************************************/

#include "protocol.h"

#include <QJsonDocument>
#include <QJsonParseError>
#include <cmath>

namespace
{

/// Wire names for every BasicComponents id
const std::pair<const char *, BasicComponents> kKinds[] = {
    {"SWITCH",              BasicComponents::SWITCH},
    {"NOT",                 BasicComponents::NOT},
    {"AND",                 BasicComponents::AND},
    {"NAND",                BasicComponents::NAND},
    {"OR",                  BasicComponents::OR},
    {"XOR",                 BasicComponents::XOR},
    {"NOR",                 BasicComponents::NOR},
    {"XNOR",                BasicComponents::XNOR},
    {"EVEN_PARITY",         BasicComponents::EVEN_PARITY},
    {"ODD_PARITY",          BasicComponents::ODD_PARITY},
    {"BUFFER",              BasicComponents::BUFFER},
    {"CONTROLLED_BUFFER",   BasicComponents::CONTROLLED_BUFFER},
    {"CONTROLLED_INVERTER", BasicComponents::CONTROLLED_INVERTER},
    {"LED",                 BasicComponents::LED},
};

const char *const kEditTypes[] = {
    "add_component", "move_component", "remove_component",
    "connect", "disconnect", "set_input", "clear",
};

} // namespace

namespace protocol
{

bool is_edit_type(const QString &type)
{
    for (const char *t : kEditTypes)
        if (type == QLatin1String(t)) return true;
    return false;
}

std::optional<QJsonObject> parse_object(const QByteArray &bytes, QString *error)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &err);
    if (err.error != QJsonParseError::NoError)
    {
        if (error) *error = "invalid JSON: " + err.errorString();
        return std::nullopt;
    }
    if (!doc.isObject())
    {
        if (error) *error = "expected a JSON object";
        return std::nullopt;
    }
    return doc.object();
}

QByteArray to_bytes(const QJsonObject &obj)
{
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}

std::optional<qint64> read_int(const QJsonValue &v, qint64 lo, qint64 hi)
{
    if (!v.isDouble()) return std::nullopt;
    const double d = v.toDouble();
    if (d != std::floor(d) || d < double(lo) || d > double(hi))
        return std::nullopt;
    return qint64(d);
}

std::optional<double> read_coord(const QJsonValue &v)
{
    if (!v.isDouble() || !std::isfinite(v.toDouble())) return std::nullopt;
    return v.toDouble();
}

QJsonObject pin_json(qint64 id, int pin)
{
    return {{"id", id}, {"pin", pin}};
}

} // namespace protocol

QString state_name(State s)
{
    switch (s)
    {
        case State::ON:  return "ON";
        case State::OFF: return "OFF";
        case State::Z:   return "Z";
        default:         return "U";
    }
}

std::optional<State> state_from_name(const QJsonValue &v)
{
    const QString s = v.toString();
    if (s == "ON")  return State::ON;
    if (s == "OFF") return State::OFF;
    if (s == "Z")   return State::Z;
    if (s == "U")   return State::U;
    return std::nullopt;
}

std::optional<BasicComponents> kind_from_name(const QString &name)
{
    for (const auto &[n, k] : kKinds)
        if (name == QLatin1String(n)) return k;
    return std::nullopt;
}

QString kind_name(BasicComponents kind)
{
    for (const auto &[n, k] : kKinds)
        if (k == kind) return QString::fromLatin1(n);
    return {};
}
