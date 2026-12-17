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

#include <functional>
#include <string>
#include <vector>
#include "core/subcircuit.h"

/*****************************************************************************
 * @brief SubcircuitLibrary Class. Registry of named subcircuit definitions.
 * @details
 * Stores a copy of every definition added, in insertion order. Names are
 * unique: adding an already-known name leaves the library unchanged.
 * Definitions can also be renamed, removed and replaced (set); every
 * successful mutation fires on_change so the owner can refill dependent
 * views.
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
     * @brief Renames a definition, keeping its position in the list
     * @param[in] from Current name
     * @param[in] to New name
     * @return false when @p from is unknown or @p to names another
     *         definition; renaming to the same name is a no-op success
     *************************************************************************/
    bool rename(const std::string& from, const std::string& to);

    /*************************************************************************
     * @brief Removes the definition registered under @p name
     * @param[in] name Name to forget
     * @return false when @p name is unknown
     *************************************************************************/
    bool remove(const std::string& name);

    /*************************************************************************
     * @brief Stores @p def, replacing the definition of the same name in
     *        place or appending it when the name is new
     * @param[in] def Definition to store
     *************************************************************************/
    void set(const SubcircuitDef& def);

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

    /*************************************************************************
     * @brief Change notification, fired after every successful mutation
     *        (add, rename, set, remove) so the owner can refill dependent
     *        views. Empty by default.
     *************************************************************************/
    std::function<void()> on_change;
private:
    /*************************************************************************
     * @brief Finds the slot storing @p name, or end() when it is absent
     *************************************************************************/
    [[nodiscard]] std::vector<SubcircuitDef>::iterator find_slot(
        const std::string& name);

    /*************************************************************************
     * @brief Fires on_change when it is set
     *************************************************************************/
    void notify_change() const;

    std::vector<SubcircuitDef> p_definitions_;
};
