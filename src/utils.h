// ---------------------------------------------------------------------------
//
// File  : utils.h
// Author: C. McDonald
//
// ---------------------------------------------------------------------------

#pragma once

enum class State
{
    ON,       // 1
    OFF,      // 0
    Z,        // hi impedance, nothing driving
    U         // unknown, initialize everything to this
};


// ---------------------------------------------------------
//  For printing sake
// ---------------------------------------------------------
inline char to_char(State s)
{
    switch (s)
    {
        case State::ON:  return '1';
        case State::OFF: return '0';
        case State::Z:   return 'Z';
        default:         return 'U';
    }
}
