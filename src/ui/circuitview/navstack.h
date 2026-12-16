/****************************************************************************
 *
 * @file navstack.h
 * @author Ninjune
 * @date 2026-12-16
 *
 * @details
 * Declares the drill-down navigation stack: one NavLevel per open level
 * (its scene, the working definition, the drill mode and the source the
 * level was opened from), owned by a NavStack above the root scene.
 *
 ****************************************************************************/
#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>
#include "core/subcircuit.h"

class CircuitScene;
class QtCircuit;

/*****************************************************************************
 * @brief Which side of a definition a level was opened from
 *****************************************************************************/
enum class NavMode {
    Instance,   ///< an instance's definition, applied back to that instance
    Definition, ///< a library definition, fanned out on exit
};

/*****************************************************************************
 * @brief One open drill-down level
 * @details
 * Holds the level scene built from the definition, a working copy of that
 * definition, the mode the level was opened in and the source it came from:
 * the instance drilled into (Instance mode) or the library definition name
 * (Definition mode). The parent is the level the drill was started from;
 * nullptr means the root scene.
 *****************************************************************************/
struct NavLevel
{
    std::unique_ptr<CircuitScene> scene; ///< the level scene, owned here
    SubcircuitDef def;                   ///< working copy of the definition
    NavMode mode = NavMode::Instance;
    QtCircuit* source = nullptr; ///< drilled instance (Instance mode)
    std::string lib_name;        ///< library definition (Definition mode)
    NavLevel* parent = nullptr;  ///< level pushed from, nullptr = root
};

/*****************************************************************************
 * @brief The stack of open levels above the root scene
 * @details
 * Owning container of the NavLevels: push appends, truncate destroys every
 * level above an index (deepest first). The root scene is not part of the
 * stack; the view keeps it separately and shows it again at depth 0.
 *****************************************************************************/
class NavStack
{
public:
    /*************************************************************************
     * @brief Number of open levels
     *************************************************************************/
    [[nodiscard]] int depth() const { return int(levels_.size()); }

    /*************************************************************************
     * @brief True when no level is open (the root scene shows)
     *************************************************************************/
    [[nodiscard]] bool empty() const { return levels_.empty(); }

    /*************************************************************************
     * @brief The top level, or nullptr at root
     *************************************************************************/
    [[nodiscard]] NavLevel* top() const
    {
        return empty() ? nullptr : levels_.back().get();
    }

    /*************************************************************************
     * @brief The level at index i (0 = first level above the root)
     *************************************************************************/
    [[nodiscard]] NavLevel* at(int i) const
    {
        return levels_[std::size_t(i)].get();
    }

    /*************************************************************************
     * @brief Appends a level, taking ownership of it
     * @param[in] level Level to append
     *************************************************************************/
    void push(std::unique_ptr<NavLevel> level);

    /*************************************************************************
     * @brief Destroys every level above index keep, deepest first
     * @param[in] keep Index of the deepest level to keep; -1 keeps none
     *************************************************************************/
    void truncate(int keep);
private:
    std::vector<std::unique_ptr<NavLevel>> levels_;
};