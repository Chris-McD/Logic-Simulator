/****************************************************************************
 *
 * @file save.h
 * @author B. Landis
 * @date 2026-10-28
 *
 * @details
 * Saves the circuit in a CircuitScene to a JSON file and loads it back.
 * Components are saved with their kind, label, position and facing
 * ("EAST", "SOUTH", "WEST" or "NORTH"; missing means EAST, so older
 * files still load). Wires are
 * saved as (component index, pin index) pairs, where the component index
 * is that component's position in the "components" array of the file.
 * A subcircuit instance (kind "QTCIRCUIT") carries its own "definition",
 * since each instance can be edited on its own. The project's subcircuit
 * library is saved in the top-level "subcircuits" array; files without
 * these fields still load.
 * Uses Qt's JSON classes (QJsonDocument), so no extra library is needed.
 * Files only: collaboration sends individual edits instead (protocol.h).
 *
 ****************************************************************************/
#pragma once

#include <QByteArray>
#include <string>

class CircuitScene;
class SubcircuitLibrary;

/****************************************************************************
 * Value of the "format" field that marks a file or message as a circuit
 ****************************************************************************/
inline constexpr char K_CIRCUIT_FORMAT[] = "logisim-save";

/****************************************************************************
 * @brief Serializes every component and wire in the scene to JSON
 * @param[in] scene Scene to serialize
 * @param[in] library Subcircuit definitions to save with it; may be null
 * @return The circuit as UTF-8 JSON
 ****************************************************************************/
QByteArray circuitToJson(const CircuitScene& scene,
                         const SubcircuitLibrary* library = nullptr);

/****************************************************************************
 * @brief Replaces the scene's contents with a circuit in JSON. Like loading
 *        a file, this is not undoable and wipes the undo history.
 * @param[in] scene Scene to load into, cleared first
 * @param[in] json Circuit in the format circuitToJson() writes
 * @param[in] library If not null, cleared and refilled with the file's
 *            subcircuit definitions, and those of its instances
 * @return true if the JSON was a valid circuit and was rebuilt
 ****************************************************************************/
bool circuitFromJson(CircuitScene& scene, const QByteArray& json,
                     SubcircuitLibrary* library = nullptr);

/****************************************************************************
 * @brief Writes every component and wire in the scene to a JSON file
 * @param[in] scene Scene to save
 * @param[in] path File to write
 * @param[in] library Subcircuit definitions to save with it; may be null
 * @return true if the file was written
 ****************************************************************************/
bool saveCircuit(const CircuitScene& scene, const std::string& path,
                 const SubcircuitLibrary* library = nullptr);

/****************************************************************************
 * @brief Replaces the scene's contents with the circuit in a JSON file
 * @param[in] scene Scene to load into, cleared first
 * @param[in] path File to read
 * @param[in] library If not null, refilled as circuitFromJson() does
 * @return true if the file was read and rebuilt
 ****************************************************************************/
bool loadCircuit(CircuitScene& scene, const std::string& path,
                 SubcircuitLibrary* library = nullptr);
