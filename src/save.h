/****************************************************************************
 *
 * @file save.h
 * @author B. Landis
 * @date 2026-10-28
 *
 * @details
 * Saves the circuit in a CircuitScene to a JSON file and loads it back.
 * Components are saved with their kind, label and position. Wires are
 * saved as (component index, pin index) pairs, where the component index
 * is that component's position in the "components" array of the file.
 * Uses Qt's JSON classes (QJsonDocument), so no extra library is needed.
 *
 ****************************************************************************/
#pragma once

#include <string>

class CircuitScene;

/****************************************************************************
 * Value of the "format" field that marks a file or message as a circuit
 ****************************************************************************/
inline constexpr char kCircuitFormat[] = "logisim-save";

/****************************************************************************
 * @brief Writes every component and wire in the scene to a JSON file
 * @param[in] scene Scene to save
 * @param[in] path File to write
 * @return true if the file was written
 ****************************************************************************/
bool saveCircuit(const CircuitScene &scene, const std::string &path);

/****************************************************************************
 * @brief Replaces the scene's contents with the circuit in a JSON file
 * @param[in] scene Scene to load into, cleared first
 * @param[in] path File to read
 * @return true if the file was read and rebuilt
 ****************************************************************************/
bool loadCircuit(CircuitScene &scene, const std::string &path);
