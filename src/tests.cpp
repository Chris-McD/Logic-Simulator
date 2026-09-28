// File: tests.cpp
#include <iostream>
#include "circuit.h"


int main()
{
    Circuit test_not("test_not");
    Pin *a = test_not.add_input("A");
    Pin *b = test_not.add_output("B");
    test_not.add<NotGate>({test_not.net("A")}, {test_not.net("B")}, "NotGate");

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

    Circuit test_and("test_and");
    Pin *c = test_and.add_input("A");
    Pin *d = test_and.add_input("B");
    Pin *res = test_and.add_output("RES");
    test_and.add<AndGate>({test_and.net("A"), test_and.net("B")},
                          {test_and.net("RES")}, "AndGate");
    
    const State and_table[4][3] =
    {
        {State::OFF, State::OFF, State::OFF},
        {State::ON,  State::OFF, State::OFF},
        {State::OFF, State::ON,  State::OFF},
        {State::ON,  State::ON,  State::ON}
    };

    std::cout << "+-------TEST AND-------+\n"
              << "  A | B | RES | EXPECT\n"
              << "+---+---+-----+--------+\n";

    for (const auto &row : and_table)
    {
        test_and.reset();
        c->set(row[0]);
        d->set(row[1]);
        test_and.settle();

        bool pass = res->get_state() == row[2];
        if (!pass) ++ failures;
        std::cout << "  " << to_char(row[0]) 
                  << "   " << to_char(row[1])
                  << "   " << to_char(res->get_state())
                  << "      " << to_char(row[2])
                  << (pass ? "" : "   <-- FAIL") << '\n';
    }
    std::cout << (failures ? "FAILED\n" : "all passed\n");
    return failures ? 1 : 0;
}
