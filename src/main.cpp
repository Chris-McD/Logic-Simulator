// ----------------------------
//
//  Author : Brysen Landis
//
//  File : main.cpp
//
// ----------------------------

#include <iostream>
#include <vector>

#include "circuit.h"


// ---------------------------------------------------------
// Half adder: sum = a XOR b, carry = a AND b
// Pure combinational, settles in a couple of passes.
// ---------------------------------------------------------
void half_adder()
{
    std::cout << "--- half adder ---\n";

    Circuit c;

    Net* a     = c.add_net("a");
    Net* b     = c.add_net("b");
    Net* sum   = c.add_net("sum");
    Net* carry = c.add_net("carry");

    InputPin* pa = c.add<InputPin>("A", a, State::OFF);
    InputPin* pb = c.add<InputPin>("B", b, State::OFF);

    c.add<XorGate>("u1", std::vector<Net*>{a, b}, std::vector<Net*>{sum});
    c.add<AndGate>("u2", std::vector<Net*>{a, b}, std::vector<Net*>{carry});

    OutputPin* ps = c.add<OutputPin>("SUM",   sum);
    OutputPin* pc = c.add<OutputPin>("CARRY", carry);

    const State vals[] = { State::OFF, State::ON };

    std::cout << "  A B | S C\n";
    for (State av : vals)
        for (State bv : vals)
        {
            pa->set_state(av);
            pb->set_state(bv);

            if (!c.simulate()) std::cout << "  did not converge\n";

            std::cout << "  " << to_char(pa->get_state())
                      << ' '  << to_char(pb->get_state())
                      << " | " << to_char(ps->get_state())
                      << ' '  << to_char(pc->get_state()) << '\n';
        }
    std::cout << '\n';
}


// ---------------------------------------------------------
// SR latch from cross coupled NOR gates.
//
//   Q    = NOR(R, Qbar)
//   Qbar = NOR(S, Q)
//
// Each gate's output loops back into the other's input, so
// there is no order you could evaluate these in just once.
// The settling loop is what makes it work.
// ---------------------------------------------------------
void sr_latch()
{
    std::cout << "--- SR latch ---\n";

    Circuit c;

    Net* s    = c.add_net("S");
    Net* r    = c.add_net("R");
    Net* q    = c.add_net("Q");
    Net* qbar = c.add_net("Qbar");

    InputPin* ps = c.add<InputPin>("S", s, State::OFF);
    InputPin* pr = c.add<InputPin>("R", r, State::OFF);

    c.add<NorGate>("n1", std::vector<Net*>{r, qbar}, std::vector<Net*>{q});
    c.add<NorGate>("n2", std::vector<Net*>{s, q},    std::vector<Net*>{qbar});

    OutputPin* pq = c.add<OutputPin>("Q", q);

    auto step = [&](State sv, State rv, const char* label)
    {
        ps->set_state(sv);
        pr->set_state(rv);

        bool ok = c.simulate();
        std::cout << "  " << label
                  << "  S=" << to_char(sv) << " R=" << to_char(rv)
                  << "  ->  Q=" << to_char(pq->get_state());
        if (!ok) std::cout << "   (oscillating)";
        std::cout << '\n';
    };

    step(State::OFF, State::OFF, "power up ");
    step(State::ON,  State::OFF, "set      ");
    step(State::OFF, State::OFF, "hold     ");   // stays 1
    step(State::OFF, State::ON,  "reset    ");
    step(State::OFF, State::OFF, "hold     ");   // stays 0
    std::cout << '\n';
}


// ---------------------------------------------------------
// Two tri state buffers sharing one net. Whichever is
// enabled wins, the other contributes Z.
// ---------------------------------------------------------
void bus()
{
    std::cout << "--- tri state bus ---\n";

    Circuit c;

    Net* d0  = c.add_net("d0");
    Net* d1  = c.add_net("d1");
    Net* en0 = c.add_net("en0");
    Net* en1 = c.add_net("en1");
    Net* bus = c.add_net("bus");

    c.add<InputPin>("D0", d0, State::OFF);
    c.add<InputPin>("D1", d1, State::ON);
    InputPin* pen0 = c.add<InputPin>("EN0", en0, State::OFF);
    InputPin* pen1 = c.add<InputPin>("EN1", en1, State::OFF);

    c.add<TriStateBuffer>("t0", std::vector<Net*>{d0, en0},
                                std::vector<Net*>{bus});
    c.add<TriStateBuffer>("t1", std::vector<Net*>{d1, en1},
                                std::vector<Net*>{bus});

    OutputPin* pb = c.add<OutputPin>("BUS", bus);

    auto step = [&](State e0, State e1, const char* label)
    {
        pen0->set_state(e0);
        pen1->set_state(e1);
        c.simulate();

        std::cout << "  " << label << " bus=" << to_char(pb->get_state());
        if (!c.conflicts().empty()) std::cout << "   *** driver conflict";
        std::cout << '\n';
    };

    step(State::OFF, State::OFF, "nobody driving ");
    step(State::ON,  State::OFF, "t0 drives 0    ");
    step(State::OFF, State::ON,  "t1 drives 1    ");
    step(State::ON,  State::ON,  "both enabled   ");
    std::cout << '\n';
}


// ---------------------------------------------------------
// Ring oscillator: three inversions in a loop.
//
// The first stage is a NAND with an enable, doing two jobs.
// Enable low pins the ring to a known value so it is not
// stuck at U. Enable high turns the NAND into a plain
// inverter and the ring swings forever.
//
// A plain three inverter ring left at U would report
// "settled" instead, since NOT(U) is U. Unknown is a fixed
// point. Realistic, but a useless demo.
// ---------------------------------------------------------
void oscillator()
{
    std::cout << "--- ring oscillator ---\n";

    Circuit c;

    Net* x  = c.add_net("x");
    Net* y  = c.add_net("y");
    Net* z  = c.add_net("z");
    Net* en = c.add_net("en");

    InputPin* pen = c.add<InputPin>("EN", en, State::OFF);

    c.add<NandGate>("i1", std::vector<Net*>{x, en}, std::vector<Net*>{y});
    c.add<NotGate> ("i2", std::vector<Net*>{y},     std::vector<Net*>{z});
    c.add<NotGate> ("i3", std::vector<Net*>{z},     std::vector<Net*>{x});

    pen->set_state(State::OFF);
    std::cout << "  enable low  -> "
              << (c.simulate(100) ? "settled\n" : "oscillating\n");

    pen->set_state(State::ON);
    std::cout << "  enable high -> "
              << (c.simulate(100) ? "settled\n"
                                  : "never settled, ring is oscillating\n");
    std::cout << '\n';
}


// ---------------------------------------------------------
// Catching a wiring mistake: two gates driving one net.
// ---------------------------------------------------------
void conflict_demo()
{
    std::cout << "--- driver conflict ---\n";

    Circuit c;

    Net* a   = c.add_net("a");
    Net* out = c.add_net("out");

    c.add<InputPin>("A", a, State::ON);

    // both of these drive "out", which is a short circuit
    c.add<NotGate>("g1", std::vector<Net*>{a}, std::vector<Net*>{out});
    c.add<AndGate>("g2", std::vector<Net*>{a}, std::vector<Net*>{out});

    c.simulate();

    std::cout << "  drivers on 'out': " << out->drivers().size() << '\n';
    for (Net* n : c.conflicts())
        std::cout << "  *** conflict on net " << n->get_name() << '\n';
    std::cout << '\n';
}


int main()
{
    half_adder();
    sr_latch();
    bus();
    oscillator();
    conflict_demo();
    return 0;
}
