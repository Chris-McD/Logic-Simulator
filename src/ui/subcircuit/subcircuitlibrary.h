/****************************************************************************
 *
 * @file subcircuitlibrary.h
 * @date 2026-11-25
 *
 * @details
 * Defines the SubcircuitLibrary registry. Definitions are held by value so a
 * library outlives the circuit they were extracted from, and each placement
 * can clone its own independent instance.
 *
 ****************************************************************************/

#pragma once

#include <string>
#include <vector>
#include "core/subcircuit.h"

/*****************************************************************************
 * @brief SubcircuitLibrary Class. Registry of named subcircuit definitions.
 * @details
 * Stores a copy of every definition added, in insertion order. Names are
 * unique: adding an already-known name leaves the library unchanged.
 *****************************************************************************/
class SubcircuitLibrary
{
public:
    /*************************************************************************
     * @brief Stores a copy of a definition under its name
     * @param[in] def Definition to register
     * @return false when a definition with that name already exists
     *************************************************************************/
    bool add(const SubcircuitDef& def);

    /*************************************************************************
     * @brief All registered definitions, in insertion order
     *************************************************************************/
    [[nodiscard]] const std::vector<SubcircuitDef>& definitions() const;

    /*************************************************************************
     * @brief Looks up a definition by name
     * @return Pointer to the stored definition, or nullptr when absent
     *************************************************************************/
    [[nodiscard]] const SubcircuitDef* get(const std::string& name) const;

    /*************************************************************************
     * @brief Tests whether a name is already registered
     *************************************************************************/
    [[nodiscard]] bool contains(const std::string& name) const;

    /*************************************************************************
     * @brief Forgets every definition (a different project was opened)
     *************************************************************************/
    void clear();
private:
    std::vector<SubcircuitDef> p_definitions_;
};
