/****************************************************************************
 *
 * @file subcircuitlibrary.cpp
 * @date 2026-11-25
 *
 * @details
 * Implements the named-definition registry declared in subcircuitlibrary.h.
 *
 ****************************************************************************/

#include "ui/subcircuit/subcircuitlibrary.h"
#include <algorithm>

bool SubcircuitLibrary::add(const SubcircuitDef& def)
{
    if (contains(def.name))
        return false;
    p_definitions_.push_back(def);
    notify_change();
    return true;
}

bool SubcircuitLibrary::rename(const std::string& from, const std::string& to)
{
    auto slot = find_slot(from);
    if (slot == p_definitions_.end())
        return false;
    if (to == from)
        return true; // nothing to change
    if (find_slot(to) != p_definitions_.end())
        return false; // the new name is taken
    slot->name = to;
    notify_change();
    return true;
}

bool SubcircuitLibrary::remove(const std::string& name)
{
    auto slot = find_slot(name);
    if (slot == p_definitions_.end())
        return false;
    p_definitions_.erase(slot);
    notify_change();
    return true;
}

void SubcircuitLibrary::set(const SubcircuitDef& def)
{
    auto slot = find_slot(def.name);
    if (slot == p_definitions_.end())
        p_definitions_.push_back(def);
    else
        *slot = def;
    notify_change();
}

const std::vector<SubcircuitDef>& SubcircuitLibrary::definitions() const
{
    return p_definitions_;
}

const SubcircuitDef* SubcircuitLibrary::get(const std::string& name) const
{
    for (const SubcircuitDef& def : p_definitions_)
        if (def.name == name)
            return &def;
    return nullptr;
}

bool SubcircuitLibrary::contains(const std::string& name) const
{
    return get(name) != nullptr;
}

void SubcircuitLibrary::clear()
{
    p_definitions_.clear();
}

std::vector<SubcircuitDef>::iterator SubcircuitLibrary::find_slot(
    const std::string& name)
{
    return std::find_if(
        p_definitions_.begin(), p_definitions_.end(),
        [&name](const SubcircuitDef& def) { return def.name == name; });
}

void SubcircuitLibrary::notify_change() const
{
    if (on_change)
        on_change();
}
