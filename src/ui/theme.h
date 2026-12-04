/****************************************************************************
 *
 * @file theme.h
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the theme constants and helpers of the GUI.
 * Central place for every colour and size used by the renderer.
 *
 ****************************************************************************/

#pragma once
#include <QColor>
#include <QString>
#include "core/utils.h"

/*****************************************************************************
 * @brief Theme namespace, central place for GUI rendering constants.
 * @details
 * Holds every colour and size used by the GUI renderer, plus helpers that
 * map a State to a colour and text.
 *****************************************************************************/
namespace Theme
{
inline const QColor BACKGROUND {0x1e, 0x1f, 0x24};
inline const QColor GRID_DOT {0x3a, 0x3d, 0x46};
inline const QColor GRID_MAJOR {0x4d, 0x51, 0x5c};
inline const QColor BODY {0x2b, 0x2e, 0x37};
inline const QColor OUTLINE {0xd8, 0xdc, 0xe4};
inline const QColor ON {0x4a, 0xde, 0x80};     // logic 1
inline const QColor OFF {0x6b, 0x72, 0x80};    // logic 0
inline const QColor Z {0x00, 0xa2, 0x00};      // logic Z
inline const QColor U {0xee, 0x00, 0x00};      // logic U
inline const QColor ACCENT {0x60, 0xa5, 0xfa}; // selection / hover
inline const QColor TEXT {0xe5, 0xe7, 0xeb};

constexpr double GRID_SIZE = 10.0;
constexpr double WIRE_WIDTH = 2.5;
constexpr double BODY_PEN = 2.0;

inline QColor stateColor(State v)
{
    switch (v)
    {
    case State::ON:  return Theme::ON;
    case State::OFF: return Theme::OFF;
    case State::Z:   return Theme::Z;
    case State::U:   return Theme::U;
    }
    return Theme::U;
}

inline QString stateText(State v)
{
    switch (v)
    {
    case State::ON:  return "1";
    case State::OFF: return "0";
    case State::Z:   return "Z";
    case State::U:   return "U";
    }
    return "U";
}

} // namespace Theme
