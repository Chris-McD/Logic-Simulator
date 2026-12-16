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

bool SubcircuitLibrary::add(const SubcircuitDef& def)
{
    if (contains(def.name))
        return false;
    p_definitions_.push_back(def);
    return true;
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
