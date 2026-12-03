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
// File: facing.h
#pragma once
#include <QString>

/*****************************************************************************
 * @brief Facing enum. Which way a component's outputs point.
 * @details
 * The values are quarter turns clockwise from East, so
 * rotationDegrees(f) == 90 * int(f).
 *****************************************************************************/
enum class Facing
{
    East  = 0,   ///< outputs right (default)
    South = 1,   ///< outputs down
    West  = 2,   ///< outputs left
    North = 3    ///< outputs up
};

/*****************************************************************************
 * @brief Clockwise rotation in degrees for a facing, for setRotation()
 *****************************************************************************/
inline double rotationDegrees(Facing f) { return 90.0 * static_cast<int>(f); }

/*****************************************************************************
 * @brief Name of a facing, for display
 *****************************************************************************/
inline QString facingName(Facing f)
{
    switch (f)
    {
        case Facing::East:  return QStringLiteral("East (→)");
        case Facing::South: return QStringLiteral("South (↓)");
        case Facing::West:  return QStringLiteral("West (←)");
        case Facing::North: return QStringLiteral("North (↑)");
    }
    return QStringLiteral("East (→)");
}
