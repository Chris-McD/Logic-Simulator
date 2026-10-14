// File: tests.cpp
#include <iostream>
#include "circuit.h"
#include "utils.h"


int main()
{
    Circuit test_not("test_not");
    BasicComponent *a = test_not.add_input("A");
    BasicComponent *b = test_not.add_output("B");
    test_not.add({test_not.net("A")},
                 {test_not.net("B")},
                 "NotGate",
                 BasicComponents::NOT);
    
    const State not_table[2][2] =
        {
            {State::OFF, State::ON},
            {State::ON,  State::OFF}
        };

    int failures = 0;
    std::cout << "+----TEST NOT----+\n"
              << "  A | B | EXPECT\n"
              << "+---+---+--------+\n";
    
    for (const auto &row : not_table)
    {
        test_not.reset();
        a->set(row[0]);
        test_not.settle();
        
        bool pass = b->get_state() == row[1];
        if (!pass) ++failures;

        std::cout << "  "  << to_char(row[0])
                  << "   " << to_char(b->get_state())
                  << "   " << to_char(row[1])
                  << (pass ? "" : "   <-- FAIL") << '\n';
    }
    std::cout << (failures ? "FAILED\n" : "all passed\n");
}
