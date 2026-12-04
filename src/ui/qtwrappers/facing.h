/****************************************************************************
 *
 * @author C. McDonald
 * @file facing.h
 * @date 2026-11-19
 *
 * @details
 * The direction a component's outputs point. Inputs are on the opposite
 * side. East is the default (inputs on the left, outputs on the right).
 *
 ****************************************************************************/

#pragma once
#include <QString>

/*****************************************************************************
 * @brief Facing enum. Which way a component's outputs point.
 * @details
 * The values are quarter turns clockwise from East, so
 * rotationDegrees(f) == 90 * int(f).
 *****************************************************************************/
enum class Facing {
    EAST = 0,  ///< outputs right (default)
    SOUTH = 1, ///< outputs down
    WEST = 2,  ///< outputs left
    NORTH = 3  ///< outputs up
};

/*****************************************************************************
 * @brief Clockwise rotation in degrees for a facing, for setRotation()
 *****************************************************************************/
inline double rotationDegrees(Facing f)
{
    return 90.0 * static_cast<int>(f);
}

/*****************************************************************************
 * @brief Name of a facing, for display
 *****************************************************************************/
inline QString facingName(Facing f)
{
    switch (f)
    {
    case Facing::EAST:  return QStringLiteral("East (→)");
    case Facing::SOUTH: return QStringLiteral("South (↓)");
    case Facing::WEST:  return QStringLiteral("West (←)");
    case Facing::NORTH: return QStringLiteral("North (↑)");
    }
    return QStringLiteral("East (→)");
}
