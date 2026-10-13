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


enum class BasicComponents
{
    // ---------- Gates ----------
    NOT,
    AND,
    NAND,
    OR,
    XOR,
    NOR,
    XNOR,
    EVEN_PARITY,
    ODD_PARITY,
    BUFFER,
    CONTROLLED_BUFFER,
    CONTROLLED_INVERTER
};

// ---------------------------------------------------------
// thrown when a component is built with a bad argument
// ---------------------------------------------------------
class InvalidArgumentError {};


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
