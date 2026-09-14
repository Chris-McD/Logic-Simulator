// File: tests.cpp
#include <catch2/catch_all.hpp>
#include <cstdint>

#include "pin.h"
#include "gate.h"

/**
 * @brief This is an example of how documentation (Javadoc style) should look + tests.
 *
 * @param number x
 * @return x!
 */
uint32_t factorial( uint32_t number ) {
    return number <= 1 ? number : factorial(number-1) * number;
}


TEST_CASE( "Factorials are computed", "[factorial]" ) {
    REQUIRE(factorial(1) == 1);
    REQUIRE(factorial(2) == 2);
    REQUIRE(factorial(3) == 6);
    REQUIRE(factorial(10) == 3628800);
}



TEST_CASE( "AND GATE: ", "[state]")
{
    REQUIRE(and_gate(0, 0) == 0);
    REQUIRE(and_gate(1, 0) == 0);
    REQUIRE(and_gate(0, 1) == 0);
    REQUIRE(and_gate(1, 1) == 1);
}
