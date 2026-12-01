/****************************************************************************
 *
 * @file subcircuit-json.h
 * @date 2026-11-25
 *
 * @details
 * JSON serialization hooks for subcircuit definitions and placed instances.
 * This module is app-layer only: the core definition stays Qt free.
 *
 ****************************************************************************/
#pragma once

// subcircuit.h is Qt free; include it first so no Qt macro can affect it.
#include <QJsonArray>
#include <QJsonObject>
#include <QPointF>
#include <optional>
#include <utility>
#include <vector>
#include "../subcircuit.h"

class QtCircuit;

/****************************************************************************
 * @brief Serializes a definition into a JSON object
 * @param[in] def Definition to write
 * @return An object holding the name, both pin lists, the component list and
 *         the wire list
 ****************************************************************************/
QJsonObject subcircuitToJson(const SubcircuitDef& def);

/****************************************************************************
 * @brief Rebuilds a definition from JSON
 * @param[in] json Object produced by subcircuitToJson()
 * @return The definition, or nullopt when a field has an unknown kind/state or
 *         an invalid/missing pin or endpoint schema
 ****************************************************************************/
std::optional<SubcircuitDef> subcircuitFromJson(const QJsonObject& json);

/****************************************************************************
 * @brief Serializes placed subcircuit instances
 * @param[in] instances Items to write; null pointers are ignored
 * @return One entry per instance holding its definition and scene position
 ****************************************************************************/
QJsonArray subcircuitInstancesToJson(
    const std::vector<const QtCircuit*>& instances);

/****************************************************************************
 * @brief Rebuilds placed subcircuit instances from JSON
 * @param[in] json Array produced by subcircuitInstancesToJson()
 * @return Definition/position pairs; malformed entries are skipped
 ****************************************************************************/
std::vector<std::pair<SubcircuitDef, QPointF>> subcircuitInstancesFromJson(
    const QJsonArray& json);
