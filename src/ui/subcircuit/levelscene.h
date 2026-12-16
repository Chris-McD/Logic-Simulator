/****************************************************************************
 *
 * @file levelscene.h
 * @author Ninjune
 * @date 2026-12-16
 *
 * @details
 * Declares the drill-down level machinery: builds a CircuitScene from a
 * SubcircuitDef and extracts a SubcircuitDef back from such a scene.
 * The level scene simulates itself; input ports stay passive until
 * something drives them.
 *
 ****************************************************************************/
#pragma once

#include <memory>
#include "core/subcircuit.h"

class CircuitScene;

/*****************************************************************************
 * @brief Builds a level scene from a definition
 * @param[in] def Definition to convert
 * @return The new scene, owned by the caller
 * @details
 * Every port becomes a QtPort item at its Pin position with its label;
 * every component becomes a gate item, or a QtCircuit item cloning
 * nested[k] when nested >= 0; every wire becomes a QtWire between the
 * endpoint pins (sub_pin endpoints land on the port pins).
 *****************************************************************************/
std::unique_ptr<CircuitScene> buildLevelScene(const SubcircuitDef& def);

/*****************************************************************************
 * @brief Extracts a definition from a level scene
 * @param[in] scene Scene built by buildLevelScene(), or edited in it
 * @return The definition the scene now holds
 * @details
 * Port items become inputs/outputs (label + position); gates become
 * components; QtCircuit items become nested-table entries; wires become
 * endpoints (port ends encode as sub_pin). Ports sort by (y, x), gates
 * by their net id, wires in canonical endpoint order, so a scene the
 * builder produced extracts back to an equal definition.
 *****************************************************************************/
SubcircuitDef extractLevelScene(const CircuitScene& scene);