/****************************************************************************
 *
 * @file navstack.cpp
 * @author Ninjune
 * @date 2026-12-16
 *
 * @details
 * Defines the NavStack class implementation of the GUI.
 *
 ****************************************************************************/
#include "ui/circuitview/navstack.h"
#include <utility>
#include "ui/circuitscene/circuitscene.h"

/*****************************************************************************
 * @brief NavStack push, appends a level
 * @param[in] level Level to append; the stack takes ownership of it
 *****************************************************************************/
void NavStack::push(std::unique_ptr<NavLevel> level)
{
    levels_.push_back(std::move(level));
}

/*****************************************************************************
 * @brief NavStack truncate, destroys every level above keep
 * @param[in] keep Index of the deepest level to keep; -1 keeps none
 * @details
 * The vector shrinks from the back, so the deepest levels are destroyed
 * first.
 *****************************************************************************/
void NavStack::truncate(int keep)
{
    levels_.resize(keep < 0 ? 0 : std::size_t(keep) + 1);
}