/****************************************************************************
 *
 * @file subcircuit-json.cpp
 * @date 2026-11-25
 *
 * @details
 * Implements the subcircuit JSON hooks. Kind and state names use the uppercase
 * spelling of the corresponding enum values, matching the prototype schema.
 *
 ****************************************************************************/
#include "ui/subcircuit/subcircuit-json.h"
#include <QJsonDocument>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include "ui/qtwrappers/qtcircuit/qtcircuit.h"

/****************************************************************************
 * @brief Explicit kind-name table, independent of enum ordering
 ****************************************************************************/
struct KindName
{
    BasicComponents kind;
    const char* name;
};

static const KindName KIND_NAMES[] = {
    {BasicComponents::QTCIRCUIT, "QTCIRCUIT"},
    {BasicComponents::LED, "LED"},
    {BasicComponents::SWITCH, "SWITCH"},
    {BasicComponents::NOT, "NOT"},
    {BasicComponents::BUFFER, "BUFFER"},
    {BasicComponents::CONTROLLED_BUFFER, "CONTROLLED_BUFFER"},
    {BasicComponents::AND, "AND"},
    {BasicComponents::NAND, "NAND"},
    {BasicComponents::OR, "OR"},
    {BasicComponents::XOR, "XOR"},
    {BasicComponents::NOR, "NOR"},
    {BasicComponents::XNOR, "XNOR"},
    {BasicComponents::CONTROLLED_INVERTER, "CONTROLLED_INVERTER"},
    {BasicComponents::EVEN_PARITY, "EVEN_PARITY"},
    {BasicComponents::ODD_PARITY, "ODD_PARITY"},
};

/****************************************************************************
 * @brief Explicit state-name table
 ****************************************************************************/
struct StateName
{
    State state;
    const char* name;
};

static const StateName STATE_NAMES[] = {
    {State::ON, "ON"},
    {State::OFF, "OFF"},
    {State::Z, "Z"},
    {State::U, "U"},
};

/****************************************************************************
 * @brief Converts a kind to its uppercase JSON name
 ****************************************************************************/
static QString kindToString(BasicComponents kind)
{
    for (const KindName& entry : KIND_NAMES)
        if (entry.kind == kind)
            return QString::fromLatin1(entry.name);
    return {};
}

/****************************************************************************
 * @brief Converts an uppercase JSON name to a kind, if it is known
 ****************************************************************************/
static std::optional<BasicComponents> kindFromString(const QString& name)
{
    for (const KindName& entry : KIND_NAMES)
        if (name == QLatin1String(entry.name))
            return entry.kind;
    return std::nullopt;
}

/****************************************************************************
 * @brief Converts a state to its uppercase JSON name
 ****************************************************************************/
static QString stateToString(State state)
{
    for (const StateName& entry : STATE_NAMES)
        if (entry.state == state)
            return QString::fromLatin1(entry.name);
    return {};
}

/****************************************************************************
 * @brief Converts an uppercase JSON name to a state, if it is known
 ****************************************************************************/
static std::optional<State> stateFromString(const QString& name)
{
    for (const StateName& entry : STATE_NAMES)
        if (name == QLatin1String(entry.name))
            return entry.state;
    return std::nullopt;
}

/****************************************************************************
 * @brief True when a JSON value is a finite number
 ****************************************************************************/
static bool isNumber(const QJsonValue& value)
{
    return value.isDouble() && std::isfinite(value.toDouble());
}

/****************************************************************************
 * @brief True when a JSON value is an integer inside the int range
 ****************************************************************************/
static bool isInteger(const QJsonValue& value)
{
    if (!isNumber(value))
        return false;
    const double number = value.toDouble();
    return std::floor(number) == number &&
           number >= std::numeric_limits<int>::min() &&
           number <= std::numeric_limits<int>::max();
}

/****************************************************************************
 * @brief Writes one pin list
 ****************************************************************************/
static QJsonArray pinsToJson(const std::vector<Subcircuit::Pin>& pins)
{
    QJsonArray out;
    for (const Subcircuit::Pin& pin : pins)
    {
        QJsonObject obj;
        obj.insert("label", QString::fromStdString(pin.label));
        obj.insert("x", pin.x);
        obj.insert("y", pin.y);
        out.append(obj);
    }
    return out;
}

/****************************************************************************
 * @brief Reads one pin list, rejecting anything but the full schema
 ****************************************************************************/
static bool pinsFromJson(const QJsonObject& root, const QString& key,
                         std::vector<Subcircuit::Pin>& out)
{
    if (!root.value(key).isArray())
        return false;
    for (const QJsonValueConstRef& value : root.value(key).toArray())
    {
        if (!value.isObject())
            return false;
        const QJsonObject obj = value.toObject();
        if (!obj.value("label").isString() || !isNumber(obj.value("x")) ||
            !isNumber(obj.value("y")))
            return false;
        out.push_back(Subcircuit::Pin {
            obj.value("label").toString().toStdString(),
            obj.value("x").toDouble(), obj.value("y").toDouble()});
    }
    return true;
}

/****************************************************************************
 * @brief Writes all internal gate descriptions
 ****************************************************************************/
static QJsonArray componentsToJson(
    const std::vector<Subcircuit::ComponentDef>& components)
{
    QJsonArray out;
    for (const Subcircuit::ComponentDef& component : components)
    {
        QJsonObject obj;
        obj.insert("kind", kindToString(component.kind));
        obj.insert("label", QString::fromStdString(component.label));
        obj.insert("x", component.x);
        obj.insert("y", component.y);
        obj.insert("state", stateToString(component.state));
        obj.insert("nested", component.nested);
        out.append(obj);
    }
    return out;
}

/****************************************************************************
 * @brief Reads all internal gate descriptions
 ****************************************************************************/
static bool componentsFromJson(const QJsonObject& root,
                               std::vector<Subcircuit::ComponentDef>& out)
{
    if (!root.value("components").isArray())
        return false;
    for (const QJsonValueConstRef& value : root.value("components").toArray())
    {
        if (!value.isObject())
            return false;
        const QJsonObject obj = value.toObject();
        if (!obj.value("kind").isString() || !obj.value("label").isString() ||
            !isNumber(obj.value("x")) || !isNumber(obj.value("y")) ||
            !obj.value("state").isString())
            return false;
        const std::optional<BasicComponents> kind =
            kindFromString(obj.value("kind").toString());
        const std::optional<State> state =
            stateFromString(obj.value("state").toString());
        if (!kind.has_value() || !state.has_value())
            return false;
        // The embedded-def index is optional; files saved before the
        // nested format do not carry it.
        int nested = -1;
        const QJsonValue nested_value = obj.value("nested");
        if (!nested_value.isUndefined())
        {
            if (!isInteger(nested_value))
                return false;
            nested = nested_value.toInt();
            if (nested < -1)
                return false;
        }
        out.push_back(Subcircuit::ComponentDef {
            *kind, obj.value("label").toString().toStdString(),
            obj.value("x").toDouble(), obj.value("y").toDouble(), *state,
            nested});
    }
    return true;
}

/****************************************************************************
 * @brief Reads the embedded definitions, if the object carries any
 ****************************************************************************/
static bool nestedFromJson(const QJsonObject& root,
                           std::vector<SubcircuitDef>& out)
{
    const QJsonValue value = root.value("nested");
    if (value.isUndefined())
        return true;
    if (!value.isArray())
        return false;
    for (const QJsonValueConstRef& entry : value.toArray())
    {
        if (!entry.isObject())
            return false;
        const std::optional<SubcircuitDef> nested =
            subcircuitFromJson(entry.toObject());
        if (!nested.has_value())
            return false;
        out.push_back(*nested);
    }
    return true;
}

/****************************************************************************
 * @brief Writes one wire endpoint
 ****************************************************************************/
static QJsonObject endpointToJson(const Subcircuit::Endpoint& endpoint)
{
    QJsonObject obj;
    obj.insert("comp", endpoint.component);
    obj.insert("pin", endpoint.pin);
    obj.insert("sub_pin", endpoint.isSubPin);
    obj.insert("output", endpoint.isOutput);
    return obj;
}

/****************************************************************************
 * @brief True when an endpoint refers to a gate or port that exists
 ****************************************************************************/
static bool endpointInRange(const Subcircuit::Endpoint& endpoint,
                            const SubcircuitDef& def)
{
    if (endpoint.component < 0 || endpoint.pin < 0)
        return false;
    if (!endpoint.isSubPin)
    {
        if (endpoint.component >= static_cast<int>(def.components.size()))
            return false;
        // An embedded instance's pins are its definition's ports; a plain
        // gate may grow pins through wires, so its pin stays unchecked.
        const int nested = def.components[endpoint.component].nested;
        if (nested < 0)
            return true;
        if (nested >= static_cast<int>(def.nested.size()))
            return false;
        const std::size_t ports = endpoint.isOutput
                                      ? def.nested[nested].outputs.size()
                                      : def.nested[nested].inputs.size();
        return endpoint.pin < static_cast<int>(ports);
    }
    const std::size_t ports =
        endpoint.isOutput ? def.outputs.size() : def.inputs.size();
    return endpoint.component < static_cast<int>(ports);
}

/****************************************************************************
 * @brief Reads one wire endpoint, validating its whole schema
 ****************************************************************************/
static bool endpointFromJson(const QJsonValue& value, const SubcircuitDef& def,
                             Subcircuit::Endpoint& out)
{
    if (!value.isObject())
        return false;
    const QJsonObject obj = value.toObject();
    if (!isInteger(obj.value("comp")) || !isInteger(obj.value("pin")) ||
        !obj.value("sub_pin").isBool() || !obj.value("output").isBool())
        return false;
    out.component = obj.value("comp").toInt();
    out.pin = obj.value("pin").toInt();
    out.isSubPin = obj.value("sub_pin").toBool();
    out.isOutput = obj.value("output").toBool();
    return endpointInRange(out, def);
}

/****************************************************************************
 * @brief Writes all wires
 ****************************************************************************/
static QJsonArray wiresToJson(const std::vector<Subcircuit::Wire>& wires)
{
    QJsonArray out;
    for (const Subcircuit::Wire& wire : wires)
    {
        QJsonObject obj;
        obj.insert("from", endpointToJson(wire.from));
        obj.insert("to", endpointToJson(wire.to));
        out.append(obj);
    }
    return out;
}

/****************************************************************************
 * @brief Reads all wires, checking both endpoints of each one
 ****************************************************************************/
static bool wiresFromJson(const QJsonObject& root, const SubcircuitDef& def,
                          std::vector<Subcircuit::Wire>& out)
{
    if (!root.value("wires").isArray())
        return false;
    for (const QJsonValueConstRef& value : root.value("wires").toArray())
    {
        if (!value.isObject())
            return false;
        const QJsonObject obj = value.toObject();
        Subcircuit::Wire wire;
        if (!endpointFromJson(obj.value("from"), def, wire.from) ||
            !endpointFromJson(obj.value("to"), def, wire.to))
            return false;
        out.push_back(wire);
    }
    return true;
}

QJsonObject subcircuitToJson(const SubcircuitDef& def)
{
    QJsonObject json;
    json.insert("name", QString::fromStdString(def.name));
    json.insert("inputs", pinsToJson(def.inputs()));
    json.insert("outputs", pinsToJson(def.outputs()));
    json.insert("components", componentsToJson(def.components()));
    json.insert("wires", wiresToJson(def.wires()));
    QJsonArray nested;
    for (const SubcircuitDef& entry : def.nested())
        nested.append(subcircuitToJson(entry));
    json.insert("nested", nested);
    return json;
}

std::optional<SubcircuitDef> subcircuitFromJson(const QJsonObject& json)
{
    if (!json.value("name").isString())
        return std::nullopt;
    SubcircuitDef def;
    def.name = json.value("name").toString().toStdString();
    if (!pinsFromJson(json, "inputs", def.inputs) ||
        !pinsFromJson(json, "outputs", def.outputs) ||
        !componentsFromJson(json, def.components) ||
        !nestedFromJson(json, def.nested) ||
        !wiresFromJson(json, def, def.wires))
        return std::nullopt;
    for (const Subcircuit::ComponentDef& component : def.components)
        if (component.nested >= static_cast<int>(def.nested.size()))
            return std::nullopt;
    return def;
}

QByteArray subcircuitToBytes(const SubcircuitDef& def)
{
    return QJsonDocument(subcircuitToJson(def)).toJson(QJsonDocument::Compact);
}

std::optional<SubcircuitDef> subcircuitFromBytes(const QByteArray& bytes)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return std::nullopt;
    return subcircuitFromJson(doc.object());
}

QJsonArray subcircuitInstancesToJson(
    const std::vector<const QtCircuit*>& instances)
{
    QJsonArray out;
    for (const QtCircuit* item : instances)
    {
        if (!item)
            continue;
        QJsonObject entry;
        entry.insert("definition", subcircuitToJson(item->definition()));
        QJsonObject pos;
        pos.insert("x", item->pos().x());
        pos.insert("y", item->pos().y());
        entry.insert("pos", pos);
        out.append(entry);
    }
    return out;
}

std::vector<std::pair<SubcircuitDef, QPointF>> subcircuitInstancesFromJson(
    const QJsonArray& json)
{
    std::vector<std::pair<SubcircuitDef, QPointF>> out;
    for (const QJsonValueConstRef& value : json)
    {
        if (!value.isObject())
            continue;
        const QJsonObject entry = value.toObject();
        const QJsonValue pos_value = entry.value("pos");
        if (!pos_value.isObject() ||
            !isNumber(pos_value.toObject().value("x")) ||
            !isNumber(pos_value.toObject().value("y")))
            continue;
        const std::optional<SubcircuitDef> def =
            subcircuitFromJson(entry.value("definition").toObject());
        if (!def.has_value())
            continue;
        const QPointF pos(pos_value.toObject().value("x").toDouble(),
                          pos_value.toObject().value("y").toDouble());
        out.emplace_back(*def, pos);
    }
    return out;
}
