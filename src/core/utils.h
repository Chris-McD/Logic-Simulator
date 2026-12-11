/****************************************************************************
 *
 * @file utils.h
 * @author C. McDonald
 * @date 2026-10-12
 *
 * @details
 * Shared types and helpers used across the simulator.
 * Defines the State of a signal, the BasicComponents ids, the error type
 * thrown for bad arguments, and a helper for printing a State.
 *
 ****************************************************************************/
#pragma once

#include <cstdint>

/****************************************************************************
 * @brief State enum. The value a signal can hold.
 * @details
 * Used by every Component and Net. Every state should start as U until it
 * is driven.
 ****************************************************************************/
enum class State {
    ON,  ///< logic 1
    OFF, ///< logic 0
    Z,   ///< high impedance, nothing driving
    U    ///< unknown, initialize everything to this
};

/****************************************************************************
 * @brief BasicComponents enum. Ids for the built in components.
 * @details
 * Stored in a BasicComponent as its id, which selects the behavior of
 * that component. All of these are gates, buffers, or parities.
 ****************************************************************************/
enum class BasicComponents {

    // NOTE: THE ORDER OF THESE MATTER!! dont touch w/o consulting
    QTCIRCUIT, // for the projection of a circuit into a BasicComponent (dummy)
               // qtgate.cpp:QtGate():Q_ASSERT
               // 1 in 0 out
    LED,
    // 0 in 1 out
    SWITCH,
    // 1 in 1 out
    NOT,                 ///< inverter
    BUFFER,              ///< passes its input through
    CONTROLLED_BUFFER,   ///< buffer with a control input
                         // 2 ins 1 out
    AND,                 ///< logical AND
    NAND,                ///< inverted AND
    OR,                  ///< logical OR
    XOR,                 ///< logical XOR
    NOR,                 ///< inverted OR
    XNOR,                ///< inverted XOR
    CONTROLLED_INVERTER, ///< inverter with a control input
                         // ? ins 1 out
    EVEN_PARITY,         ///< even parity of its inputs
    ODD_PARITY,          ///< odd parity of its inputs
    INVALID              ///< used for bad data in JSON
};

/****************************************************************************
 * @brief DelayModel enum. How a gate with a delay treats short pulses.
 * @details
 * Delays are measured in passes. With a delay of 1 both models behave
 * the same as a plain unit delay gate.
 ****************************************************************************/
enum class DelayModel {
    INERTIAL, ///< pulses shorter than the delay are left alone
    TRANSPORT ///< every change is passed on with a delay
};

/****************************************************************************
 * @brief InvalidArgumentError. Thrown when a bad argument is given.
 * @details
 * Thrown when a component is built with a bad argument, for example
 * Circuit::add_net() with an empty or duplicate label.
 ****************************************************************************/
class InvalidArgumentError
{
};

/****************************************************************************
 * @brief Converts a State to a printable character
 * @param[in] s State to convert
 * @return '1' for ON, '0' for OFF, 'Z' for Z, and 'U' for anything else
 *
 * @details
 * For printing sake.
 ****************************************************************************/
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


using sim_time_t = std::int64_t;
