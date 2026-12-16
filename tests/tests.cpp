// File: tests.cpp
#include <algorithm>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#include "core/circuit.h"
#include "core/subcircuit.h"
#include "core/thread-pool.h"
#include "core/utils.h"

/****************************************************************************
 * @brief One row of a test: values to put on the inputs, values expected
 *        on the outputs once the circuit settles.
 ****************************************************************************/
struct Step
{
    std::vector<State> in;
    std::vector<State> expect;
};

/****************************************************************************
 * @brief Runs a sequence of steps against a circuit and checks every row
 * @param[in] title Name of the check, kept for failure diagnostics
 * @param[in] c Circuit under test
 * @param[in] in_names Labels of the input switches, in Step::in order
 * @param[in] out_names Labels of the outputs, in Step::expect order
 * @param[in] steps Rows to run
 * @param[in] reset_each_step true for combinational tests (fresh circuit
 *            every row), false for sequential tests (state carries over)
 ****************************************************************************/
void run_steps(const std::string& title, Circuit& c,
               const std::vector<std::string>& in_names,
               const std::vector<std::string>& out_names,
               const std::vector<Step>& steps, bool reset_each_step)
{
    INFO(title);

    if (!reset_each_step)
        c.reset();

    std::size_t row = 0;
    for (const Step& s : steps)
    {
        if (reset_each_step)
            c.reset();
        for (std::size_t i = 0; i < in_names.size(); ++i)
            c.input(in_names[i])->set(s.in[i]);

        const bool settled = c.settle();
        bool ok = settled;
        for (std::size_t i = 0; i < out_names.size(); ++i)
            if (c.output(out_names[i])->get_state() != s.expect[i])
                ok = false;

        INFO("step " << ++row);
        for (std::size_t i = 0; i < in_names.size(); ++i)
            INFO(in_names[i] << '=' << to_char(s.in[i]));
        for (std::size_t i = 0; i < out_names.size(); ++i)
            INFO(out_names[i] << '='
                              << to_char(c.output(out_names[i])->get_state())
                              << " expected " << to_char(s.expect[i]));
        if (!settled)
            INFO("oscillating");

        CHECK(ok);
    }
}

/****************************************************************************
 * @brief Asserts a named check, preserving the original check name
 ****************************************************************************/
void check_named(const std::string& name, bool ok)
{
    INFO(name);
    CHECK(ok);
}

/****************************************************************************
 * @brief NOT gate truth table
 ****************************************************************************/
TEST_CASE("test_not")
{
    Circuit c("test_not");
    c.add_input("A");
    c.add_output("B");
    c.add({c.net("A")}, {c.net("B")}, "NotGate", BasicComponents::NOT);

    const State on = State::ON, off = State::OFF;
    run_steps("NOT", c, {"A"}, {"B"},
              {
                  {{off}, {on}},
                  {{on}, {off}},
              },
              true);
}

/****************************************************************************
 * @brief SR latch built from two cross coupled NOR gates
 *
 * @details
 *   Q  = NOR(R, Qn)
 *   Qn = NOR(S, Q)
 * State carries from row to row, so the order of the rows is the test.
 * S = R = 1 is the forbidden input, both outputs go low for a NOR latch.
 ****************************************************************************/
TEST_CASE("test_sr_latch")
{
    Circuit c("test_sr_latch");
    c.add_input("S");
    c.add_input("R");
    c.add_output("Q");
    c.add_output("Qn");
    c.add({c.net("R"), c.net("Qn")}, {c.net("Q")}, "Nor1",
          BasicComponents::NOR);
    c.add({c.net("S"), c.net("Q")}, {c.net("Qn")}, "Nor2",
          BasicComponents::NOR);

    const State on = State::ON, off = State::OFF, u = State::U;
    run_steps("SR LATCH", c, {"S", "R"}, {"Q", "Qn"},
              {
                  //  S    R       Q    Qn
                  {{off, off}, {u, u}},    // nothing stored yet
                  {{on, off}, {on, off}},  // set
                  {{off, off}, {on, off}}, // hold 1
                  {{off, on}, {off, on}},  // reset
                  {{off, off}, {off, on}}, // hold 0
                  {{on, off}, {on, off}},  // set again
                  {{on, on}, {off, off}},  // forbidden
              },
              false);
}

/****************************************************************************
 * @brief Gated D latch: an SR NOR latch with enable gating on S and R
 *
 * @details
 *   Dn = NOT(D)
 *   S  = AND(D,  E)
 *   R  = AND(Dn, E)
 *   Q  = NOR(R, Qn)
 *   Qn = NOR(S, Q)
 * While E is high Q follows D, while E is low Q holds.
 ****************************************************************************/
TEST_CASE("test_d_latch")
{
    Circuit c("test_d_latch");
    c.add_input("E");
    c.add_input("D");
    c.add_output("Q");
    c.add_output("Qn");
    Net* dn = c.add_net("Dn");
    Net* s = c.add_net("S");
    Net* r = c.add_net("R");

    c.add({c.net("D")}, {dn}, "NotD", BasicComponents::NOT);
    c.add({c.net("D"), c.net("E")}, {s}, "AndS", BasicComponents::AND);
    c.add({dn, c.net("E")}, {r}, "AndR", BasicComponents::AND);
    c.add({r, c.net("Qn")}, {c.net("Q")}, "Nor1", BasicComponents::NOR);
    c.add({s, c.net("Q")}, {c.net("Qn")}, "Nor2", BasicComponents::NOR);

    const State on = State::ON, off = State::OFF, u = State::U;
    run_steps("D LATCH", c, {"E", "D"}, {"Q", "Qn"},
              {
                  //  E    D       Q    Qn
                  {{off, off}, {u, u}},    // nothing stored yet
                  {{on, on}, {on, off}},   // transparent, Q = 1
                  {{on, off}, {off, on}},  // transparent, Q = 0
                  {{off, on}, {off, on}},  // latched, D ignored
                  {{off, off}, {off, on}}, // still latched
                  {{on, on}, {on, off}},   // transparent, Q = 1
                  {{off, off}, {on, off}}, // latched, holds 1
              },
              false);
}

/*==========================================================================*
 *                          STRESS TEST HELPERS                             *
 *==========================================================================*/

using BC = BasicComponents;

/****************************************************************************
 * @brief Runs passes until stable and counts them
 * @return Number of passes used (the last one is the no-change pass),
 *         or -1 if max_passes ran out
 *
 * @details
 * Same as Circuit::settle() but reports how deep the circuit really is,
 * so the tests can show how close a design comes to the pass limit.
 ****************************************************************************/
int settle_count(Circuit& c, int max_passes = 100)
{
    for (int p = 1; p <= max_passes; ++p)
        if (!c.step())
            return p;
    return -1;
}

/****************************************************************************
 * @brief Drives an n bit value onto input switches named prefix0..prefixN-1
 ****************************************************************************/
// n is the bit count, value the bits to drive
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void set_bus(Circuit& c, const std::string& prefix, int n, unsigned value)
{
    for (int i = 0; i < n; ++i)
        c.input(prefix + std::to_string(i))
            ->set(((value >> i) & 1u) ? State::ON : State::OFF);
}

/****************************************************************************
 * @brief Reads an n bit value from outputs named prefix0..prefixN-1
 * @return The value, or -1 if any bit is not a clean 0 or 1
 ****************************************************************************/
int read_bus(Circuit& c, const std::string& prefix, int n)
{
    int v = 0;
    for (int i = 0; i < n; ++i)
    {
        State s = c.output(prefix + std::to_string(i))->get_state();
        if (s == State::ON)
            v |= 1 << i;
        else if (s != State::OFF)
            return -1;
    }
    return v;
}

/****************************************************************************
 * @brief Reads a single output bit
 * @return 1, 0, or -1 if the bit is not a clean 0 or 1
 ****************************************************************************/
int read_bit(Circuit& c, const std::string& label)
{
    State s = c.output(label)->get_state();
    return s == State::ON ? 1 : s == State::OFF ? 0 : -1;
}

/****************************************************************************
 * @brief Prints a value as 0xNN, or "UU" for an unclean bus
 ****************************************************************************/
std::string hex8(int v)
{
    if (v < 0)
        return "  UU";
    std::string s = "0x";
    const char* d = "0123456789ABCDEF";
    s += d[(v >> 4) & 0xF];
    s += d[v & 0xF];
    return s;
}

/*==========================================================================*
 *                       SIMULATOR EDGE CASE TESTS                          *
 *==========================================================================*/

/****************************************************************************
 * @brief Small circuits aimed at the corners of the simulator itself
 *
 * @details
 *   - ring oscillator: settle() must report false, not hang or lie
 *   - bus contention: ON vs OFF on one net gives U and sets conflict()
 *   - floating bus: no enabled driver leaves the net at Z
 *   - U handling: a controlling value must win over U (0 AND U = 0)
 *   - deep chain: one gate level per pass, so a long chain needs
 *     about as many passes as it is deep
 ****************************************************************************/
TEST_CASE("test_edge_cases")
{
    // ring oscillator: NAND(EN, X3) -> X1 -> NOT -> X2 -> NOT -> X3
    {
        Circuit c("ring");
        c.add_input("EN");
        c.add_output("X1");
        Net *x2 = c.add_net("X2"), *x3 = c.add_net("X3");
        c.add({c.net("EN"), x3}, {c.net("X1")}, "nand", BC::NAND);
        c.add({c.net("X1")}, {x2}, "n1", BC::NOT);
        c.add({x2}, {x3}, "n2", BC::NOT);

        c.reset();
        c.input("EN")->set(State::OFF);
        check_named("ring, EN=0 settles with X1=1",
                    c.settle() && read_bit(c, "X1") == 1);
        c.input("EN")->set(State::ON);
        check_named("ring, EN=1 reports oscillation", !c.settle());
    }

    // two tri-state buffers fighting over one net
    {
        Circuit c("contention");
        c.add_input("D1");
        c.add_input("E1");
        c.add_input("D2");
        c.add_input("E2");
        c.add_output("Y");
        Net* y = c.net("Y");
        c.add({c.net("D1"), c.net("E1")}, {y}, "t1", BC::CONTROLLED_BUFFER);
        c.add({c.net("D2"), c.net("E2")}, {y}, "t2", BC::CONTROLLED_BUFFER);

        auto run = [&](State d1, State e1, State d2, State e2) {
            c.reset();
            c.input("D1")->set(d1);
            c.input("E1")->set(e1);
            c.input("D2")->set(d2);
            c.input("E2")->set(e2);
            return c.settle();
        };
        const State on = State::ON, off = State::OFF;

        bool s = run(on, on, off, on);
        check_named("contention, 1 vs 0 gives U + conflict",
                    s && c.output("Y")->get_state() == State::U &&
                        y->conflict());
        s = run(on, on, on, on);
        check_named("contention, 1 vs 1 gives 1, no conflict",
                    s && read_bit(c, "Y") == 1 && !y->conflict());
        s = run(on, on, off, off);
        check_named("one driver enabled gives its value",
                    s && read_bit(c, "Y") == 1 && !y->conflict());
        s = run(on, off, off, off);
        check_named("no driver enabled leaves bus at Z",
                    s && c.output("Y")->get_state() == State::Z);
    }

    // controlling values must beat U
    {
        Circuit c("unknowns");
        c.add_input("A");
        c.add_input("B");
        c.add_output("AND");
        c.add_output("OR");
        c.add_output("XOR");
        c.add({c.net("A"), c.net("B")}, {c.net("AND")}, "g1", BC::AND);
        c.add({c.net("A"), c.net("B")}, {c.net("OR")}, "g2", BC::OR);
        c.add({c.net("A"), c.net("B")}, {c.net("XOR")}, "g3", BC::XOR);

        c.reset();
        c.input("A")->set(State::U);
        c.input("B")->set(State::OFF);
        c.settle();
        check_named("0 AND U = 0", read_bit(c, "AND") == 0);
        check_named("0 OR U = U", c.output("OR")->get_state() == State::U);
        c.input("B")->set(State::ON);
        c.settle();
        check_named("1 OR U = 1", read_bit(c, "OR") == 1);
        check_named("1 XOR U = U", c.output("XOR")->get_state() == State::U);
    }

    // deep buffer chain
    {
        const int depth = 64;
        Circuit c("chain");
        c.add_input("IN");
        c.add_output("OUT");
        Net* prev = c.net("IN");
        for (int i = 0; i < depth; ++i)
        {
            Net* next = (i == depth - 1) ? c.net("OUT")
                                         : c.add_net("w" + std::to_string(i));
            c.add({prev}, {next}, "buf" + std::to_string(i), BC::BUFFER);
            prev = next;
        }

        c.reset();
        c.input("IN")->set(State::ON);
        int p = settle_count(c, 1000);
        check_named("64 buffer chain settles and passes the value",
                    p > 0 && read_bit(c, "OUT") == 1);

        c.reset();
        c.input("IN")->set(State::OFF);
        check_named("chain with too few passes reports not settled",
                    !c.settle(depth / 2));
    }
}

/*==========================================================================*
 *                         HIERARCHICAL BUILDERS                            *
 *==========================================================================*/

/****************************************************************************
 * @brief Builds a full adder as a nested circuit of parent
 * @details
 *   s    = XOR(a, b, cin)                 (one 3 input XOR)
 *   cout = OR(AND(a, b), AND(cin, XOR(a, b)))
 * The port nets belong to parent; the three internal nets belong to the
 * full adder itself.
 ****************************************************************************/
Circuit* build_full_adder(Circuit& parent, Net* a, Net* b, Net* cin, Net* s,
                          Net* cout, const std::string& label)
{
    Circuit* fa = parent.add_circuit({a, b, cin}, {s, cout}, label);
    Net* axb = fa->add_net("axb");
    Net* ab = fa->add_net("ab");
    Net* cx = fa->add_net("cx");
    fa->add({a, b, cin}, {s}, "sum", BC::XOR);
    fa->add({a, b}, {axb}, "x1", BC::XOR);
    fa->add({a, b}, {ab}, "a1", BC::AND);
    fa->add({axb, cin}, {cx}, "a2", BC::AND);
    fa->add({ab, cx}, {cout}, "cout", BC::OR);
    return fa;
}

/****************************************************************************
 * @brief Builds an 8 bit ripple carry adder as a nested circuit of parent
 * @details
 * The adder owns the carry nets between stages and holds eight nested
 * full adders, so the hierarchy is parent -> adder -> full adder.
 ****************************************************************************/
Circuit* build_adder8(Circuit& parent, const std::vector<Net*>& a,
                      const std::vector<Net*>& b, Net* cin,
                      const std::vector<Net*>& s, Net* cout,
                      const std::string& label)
{
    std::vector<Component*> ins(a.begin(), a.end());
    ins.insert(ins.end(), b.begin(), b.end());
    ins.push_back(cin);
    std::vector<Component*> outs(s.begin(), s.end());
    outs.push_back(cout);

    Circuit* add = parent.add_circuit(ins, outs, label);

    Net* carry = cin;
    for (int i = 0; i < 8; ++i)
    {
        Net* next = (i == 7) ? cout : add->add_net("c" + std::to_string(i + 1));
        build_full_adder(*add, a[i], b[i], carry, s[i], next,
                         "fa" + std::to_string(i));
        carry = next;
    }
    return add;
}

/*==========================================================================*
 *                            8 BIT ADDER TEST                              *
 *==========================================================================*/

/****************************************************************************
 * @brief Exhaustive test of the 8 bit adder against integer addition
 *
 * @details
 * Runs all 256 x 256 x 2 input combinations twice:
 *   1. without reset between cases, so every case starts from whatever
 *      the previous case left behind (tests settling from a known state)
 *   2. a random sample with reset before each case (settling from U)
 * Also reports the most passes any case needed.
 ****************************************************************************/
TEST_CASE("test_adder8")
{
    Circuit c("test_adder8");
    std::vector<Net*> a, b, s;
    for (int i = 0; i < 8; ++i)
    {
        c.add_input("A" + std::to_string(i));
        c.add_input("B" + std::to_string(i));
        c.add_output("S" + std::to_string(i));
        a.push_back(c.net("A" + std::to_string(i)));
        b.push_back(c.net("B" + std::to_string(i)));
        s.push_back(c.net("S" + std::to_string(i)));
    }
    c.add_input("Cin");
    c.add_output("Cout");
    build_adder8(c, a, b, c.net("Cin"), s, c.net("Cout"), "adder");

    auto check = [&](unsigned x, unsigned y, unsigned ci, const char* mode) {
        set_bus(c, "A", 8, x);
        set_bus(c, "B", 8, y);
        c.input("Cin")->set(ci ? State::ON : State::OFF);
        const int p = settle_count(c);

        const unsigned full = x + y + ci;
        const int got_s = read_bus(c, "S", 8);
        const int got_c = read_bit(c, "Cout");
        INFO(mode << ": " << hex8(x) << " + " << hex8(y) << " + " << ci << " = "
                  << hex8(got_s) << " c" << got_c << ", expected "
                  << hex8(full & 0xFF) << " c" << (full >> 8));
        if (p < 0)
            INFO("did not settle");
        CHECK((p > 0 && got_s == int(full & 0xFF) && got_c == int(full >> 8)));
    };

    // 1. exhaustive, state carried over from the previous case
    c.reset();
    for (unsigned ci = 0; ci < 2; ++ci)
        for (unsigned x = 0; x < 256; ++x)
            for (unsigned y = 0; y < 256; ++y)
                check(x, y, ci, "carry-over");

    // 2. random cases from a fresh reset every time
    std::mt19937 rng(12345);
    for (int i = 0; i < 2000; ++i)
    {
        c.reset();
        check(rng() & 0xFF, rng() & 0xFF, rng() & 1, "from-reset");
    }
}

/*==========================================================================*
 *                             8 BIT ALU TEST                               *
 *==========================================================================*/

/****************************************************************************
 * @brief ALU opcodes
 * @details
 * The four arithmetic ops (OP2 = 0) all reuse the one 8 bit adder by
 * changing what goes into its B side and carry in:
 *   op1 op0 | adder B | Cin
 *    0   0  |   B     |  0    ADD  A + B
 *    0   1  |  ~B     |  1    SUB  A - B
 *    1   0  |  0x00   |  1    INC  A + 1
 *    1   1  |  0xFF   |  0    DEC  A - 1
 ****************************************************************************/
enum AluOp : unsigned { ADD, SUB, INC, DEC, AND, OR, XOR, NOTA };
const char* alu_op_name[8] = {"ADD", "SUB", "INC", "DEC",
                              "AND", "OR ", "XOR", "NOT"};

/****************************************************************************
 * @brief Reference model of the ALU in plain C++
 ****************************************************************************/
struct AluResult
{
    unsigned r, c, z, n, v;
};

AluResult alu_model(unsigned op, unsigned a, unsigned b)
{
    AluResult out {0, 0, 0, 0, 0};
    if (op < 4)
    {
        unsigned bm = (op == ADD)   ? b
                      : (op == SUB) ? (~b & 0xFF)
                      : (op == INC) ? 0x00
                                    : 0xFF;
        unsigned cin = (op == SUB || op == INC) ? 1 : 0;
        unsigned full = a + bm + cin;
        out.r = full & 0xFF;
        out.c = full >> 8;
        out.v = ((~(a ^ bm) & (a ^ out.r)) >> 7) & 1;
    }
    else
    {
        out.r = (op == AND)   ? (a & b)
                : (op == OR)  ? (a | b)
                : (op == XOR) ? (a ^ b)
                              : (~a & 0xFF);
    }
    out.z = out.r == 0;
    out.n = out.r >> 7;
    return out;
}

/****************************************************************************
 * @brief Builds the 8 bit ALU
 *
 * @details
 * Inputs A0-7, B0-7, OP0-2. Outputs R0-7 and flags C, Z, N, V.
 *
 * Every result bit R_i is a shared bus with FIVE drivers, each a
 * CONTROLLED_BUFFER: the adder sum (enabled for all arithmetic ops) and
 * the AND, OR, XOR, NOT results (each enabled by its own decoded op).
 * Exactly one is enabled at a time and the rest drive Z, so this leans
 * on Net::merge() and the conflict flag.
 *
 * Flags:
 *   Z = NOR(R0..R7)                         one 8 input NOR
 *   N = BUFFER(R7)
 *   C = AND(adder carry out, NOT OP2)       only for arithmetic
 *   V = AND(XNOR(A7, Bm7), XOR(A7, S7), NOT OP2)
 ****************************************************************************/
void build_alu(Circuit& c)
{
    auto idx = [](const std::string& p, int i) {
        return p + std::to_string(i);
    };

    for (int i = 0; i < 8; ++i)
    {
        c.add_input(idx("A", i));
        c.add_input(idx("B", i));
        c.add_output(idx("R", i));
    }
    for (int i = 0; i < 3; ++i)
        c.add_input(idx("OP", i));
    c.add_output("C");
    c.add_output("Z");
    c.add_output("N");
    c.add_output("V");

    Net *op0 = c.net("OP0"), *op1 = c.net("OP1"), *op2 = c.net("OP2");

    // op decode
    Net* nop0 = c.add_net("nOP0");
    Net* nop1 = c.add_net("nOP1");
    Net* nop2 = c.add_net("nOP2");
    c.add({op0}, {nop0}, "inv_op0", BC::NOT);
    c.add({op1}, {nop1}, "inv_op1", BC::NOT);
    c.add({op2}, {nop2}, "inv_op2", BC::NOT);

    Net* en_and = c.add_net("en_and");
    Net* en_or = c.add_net("en_or");
    Net* en_xor = c.add_net("en_xor");
    Net* en_not = c.add_net("en_not");
    c.add({op2, nop1, nop0}, {en_and}, "dec_and", BC::AND);
    c.add({op2, nop1, op0}, {en_or}, "dec_or", BC::AND);
    c.add({op2, op1, nop0}, {en_xor}, "dec_xor", BC::AND);
    c.add({op2, op1, op0}, {en_not}, "dec_not", BC::AND);

    // adder B side and carry in
    //   Bm_i = op1 ? op0 : (B_i XOR op0)
    //   cin  = op1 XOR op0
    Net* both = c.add_net("op1_and_op0");
    c.add({op1, op0}, {both}, "both", BC::AND);
    Net* cin = c.add_net("adder_cin");
    c.add({op1, op0}, {cin}, "cin", BC::XOR);

    std::vector<Net*> a, bm, sum;
    for (int i = 0; i < 8; ++i)
    {
        Net* ai = c.net(idx("A", i));
        Net* bi = c.net(idx("B", i));
        a.push_back(ai);

        Net* bx = c.add_net(idx("Bx", i));
        Net* bt = c.add_net(idx("Bt", i));
        Net* bmi = c.add_net(idx("Bm", i));
        c.add({bi, op0}, {bx}, idx("bxor", i), BC::XOR);
        c.add({bx, nop1}, {bt}, idx("bsel", i), BC::AND);
        c.add({bt, both}, {bmi}, idx("bmux", i), BC::OR);
        bm.push_back(bmi);

        sum.push_back(c.add_net(idx("Sum", i)));
    }
    Net* cout = c.add_net("adder_cout");
    build_adder8(c, a, bm, cin, sum, cout, "adder");

    // logic unit and the tri-state result bus
    for (int i = 0; i < 8; ++i)
    {
        Net* ai = c.net(idx("A", i));
        Net* bi = c.net(idx("B", i));
        Net* ri = c.net(idx("R", i));

        Net* l_and = c.add_net(idx("Land", i));
        Net* l_or = c.add_net(idx("Lor", i));
        Net* l_xor = c.add_net(idx("Lxor", i));
        Net* l_not = c.add_net(idx("Lnot", i));
        c.add({ai, bi}, {l_and}, idx("and", i), BC::AND);
        c.add({ai, bi}, {l_or}, idx("or", i), BC::OR);
        c.add({ai, bi}, {l_xor}, idx("xor", i), BC::XOR);
        c.add({ai}, {l_not}, idx("not", i), BC::NOT);

        c.add({sum[i], nop2}, {ri}, idx("tri_sum", i), BC::CONTROLLED_BUFFER);
        c.add({l_and, en_and}, {ri}, idx("tri_and", i), BC::CONTROLLED_BUFFER);
        c.add({l_or, en_or}, {ri}, idx("tri_or", i), BC::CONTROLLED_BUFFER);
        c.add({l_xor, en_xor}, {ri}, idx("tri_xor", i), BC::CONTROLLED_BUFFER);
        c.add({l_not, en_not}, {ri}, idx("tri_not", i), BC::CONTROLLED_BUFFER);
    }

    // flags
    std::vector<Component*> rbits;
    rbits.reserve(8);
    for (int i = 0; i < 8; ++i)
        rbits.push_back(c.net(idx("R", i)));
    c.add(rbits, {c.net("Z")}, "zero", BC::NOR);
    c.add({c.net("R7")}, {c.net("N")}, "neg", BC::BUFFER);
    c.add({cout, nop2}, {c.net("C")}, "carry", BC::AND);

    Net* same = c.add_net("v_same_sign");
    Net* flip = c.add_net("v_sign_flip");
    c.add({a[7], bm[7]}, {same}, "v_xnor", BC::XNOR);
    c.add({a[7], sum[7]}, {flip}, "v_xor", BC::XOR);
    c.add({same, flip, nop2}, {c.net("V")}, "overflow", BC::AND);
}

/****************************************************************************
 * @brief Tests the ALU against alu_model()
 *
 * @details
 *   1. Every op on every pair of edge values (0, 1, 7F, 80, FF, 55, AA),
 *      carrying state between cases
 *   2. 40000 random (op, A, B) cases, carrying state between cases, so
 *      the opcode and both operands change at once
 *   3. 1000 random cases from a fresh reset
 * Each case also checks that no result bus net saw a driver conflict.
 ****************************************************************************/
TEST_CASE("test_alu")
{
    Circuit c("test_alu");
    build_alu(c);

    auto check = [&](unsigned op, unsigned x, unsigned y, const char* mode) {
        set_bus(c, "A", 8, x);
        set_bus(c, "B", 8, y);
        set_bus(c, "OP", 3, op);
        const int p = settle_count(c);

        const AluResult want = alu_model(op, x, y);
        const int r = read_bus(c, "R", 8);
        const int fc = read_bit(c, "C"), fz = read_bit(c, "Z");
        const int fn = read_bit(c, "N"), fv = read_bit(c, "V");

        bool conflict = false;
        for (int i = 0; i < 8; ++i)
            if (c.net("R" + std::to_string(i))->conflict())
                conflict = true;

        INFO(mode << ": " << alu_op_name[op] << ' ' << hex8(x) << ", "
                  << hex8(y) << " -> " << hex8(r) << " CZNV=" << fc << fz << fn
                  << fv << ", expected " << hex8(want.r) << " CZNV=" << want.c
                  << want.z << want.n << want.v);
        if (p < 0)
            INFO("did not settle");
        if (conflict)
            INFO("bus conflict");
        CHECK((p > 0 && !conflict && r == int(want.r) && fc == int(want.c) &&
               fz == int(want.z) && fn == int(want.n) && fv == int(want.v)));
    };

    const unsigned edges[] = {0x00, 0x01, 0x7F, 0x80, 0xFF, 0x55, 0xAA};

    c.reset();
    for (unsigned op = 0; op < 8; ++op)
        for (unsigned x : edges)
            for (unsigned y : edges)
                check(op, x, y, "edge");

    std::mt19937 rng(2026);
    for (int i = 0; i < 40000; ++i)
        check(rng() & 7, rng() & 0xFF, rng() & 0xFF, "random");

    for (int i = 0; i < 1000; ++i)
    {
        c.reset();
        check(rng() & 7, rng() & 0xFF, rng() & 0xFF, "from-reset");
    }
}

/*==========================================================================*
 *                       RACE AND TIMING TESTS                              *
 *==========================================================================*
 * The simulator has no event queue. Instead every pass is two phase:
 * every gate reads the nets as they were committed at the end of the last
 * pass, then every net latches at once. That makes every gate a one pass
 * (unit) delay, and in theory makes the result independent of the order
 * gates are evaluated in. These tests check that claim, then check that
 * the classic timing races show up the way they would in real hardware
 * built from equal-delay gates.
 *==========================================================================*/

/****************************************************************************
 * @brief One gate of a flat netlist, described by net labels
 ****************************************************************************/
struct Gate
{
    BC id;
    std::vector<std::string> in;
    std::string out;
    unsigned delay = 1;
    DelayModel model = DelayModel::INERTIAL;
};

/****************************************************************************
 * @brief Finds a net by label, creating it if it does not exist yet
 ****************************************************************************/
Net* get_net(Circuit& c, const std::string& label)
{
    Net* n = c.net(label);
    return n ? n : c.add_net(label);
}

/****************************************************************************
 * @brief Builds a flat circuit from a netlist
 * @param[in] rng If not null, the gates are added in a shuffled order, so
 *                both the component list and the net list come out in a
 *                different order
 ****************************************************************************/
// inputs/outputs are distinct netlist labels
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void build_netlist(Circuit& c, const std::vector<std::string>& inputs,
                   const std::vector<std::string>& outputs,
                   std::vector<Gate> gates, std::mt19937* rng = nullptr)
{
    for (const auto& l : inputs)
        c.add_input(l);
    for (const auto& l : outputs)
        c.add_output(l);
    if (rng)
        std::shuffle(gates.begin(), gates.end(), *rng);
    for (const Gate& g : gates)
    {
        std::vector<Component*> in;
        in.reserve(g.in.size());
        for (const auto& l : g.in)
            in.push_back(get_net(c, l));
        c.add(in, {get_net(c, g.out)}, "g_" + g.out, g.id)
            ->set_delay(g.delay, g.model);
    }
}

/****************************************************************************
 * @brief Adds a gated D latch (NOR based) to a netlist
 ****************************************************************************/
void add_d_latch(std::vector<Gate>& g, const std::string& p,
                 // signal roles are distinct per netlist
                 // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
                 const std::string& d, const std::string& en,
                 const std::string& q, const std::string& qn)
{
    g.push_back({BC::NOT, {d}, p + "dn"});
    g.push_back({BC::AND, {d, en}, p + "s"});
    g.push_back({BC::AND, {p + "dn", en}, p + "r"});
    g.push_back({BC::NOR, {p + "r", qn}, q});
    g.push_back({BC::NOR, {p + "s", q}, qn});
}

/****************************************************************************
 * @brief Adds a rising edge master-slave D flip-flop to a netlist
 * @details Master latch is open while clk is low, slave while clk is high.
 ****************************************************************************/
// signal roles are distinct per netlist
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void add_dff(std::vector<Gate>& g, const std::string& p, const std::string& d,
             const std::string& clk, const std::string& q)
{
    g.push_back({BC::NOT, {clk}, p + "nclk"});
    add_d_latch(g, p + "m_", d, p + "nclk", p + "mq", p + "mqn");
    add_d_latch(g, p + "s_", p + "mq", clk, q, p + "qn");
}

/****************************************************************************
 * @brief Netlist for a 4 stage shift register Q0 -> Q1 -> Q2 -> Q3
 * @param[in] skew Number of buffers the clock passes through between one
 *                 stage and the next. 0 means every stage sees CLK at the
 *                 same time. The clock travels the same way as the data,
 *                 which is the direction that causes hold time races.
 ****************************************************************************/
std::vector<Gate> shift_register_gates(int skew)
{
    std::vector<Gate> g;
    std::string clk = "CLK";
    for (int i = 0; i < 4; ++i)
    {
        if (i > 0)
            for (int k = 0; k < skew; ++k)
            {
                std::string next =
                    "clk" + std::to_string(i) + "_" + std::to_string(k);
                g.push_back({BC::BUFFER, {clk}, next});
                clk = next;
            }
        std::string d = (i == 0) ? "D" : "Q" + std::to_string(i - 1);
        add_dff(g, "ff" + std::to_string(i) + "_", d, clk,
                "Q" + std::to_string(i));
    }
    return g;
}

/****************************************************************************
 * @brief Steps a circuit until stable, recording the watched nets each pass
 * @return Number of passes, or -1 if it never settled
 ****************************************************************************/
int traced_settle(Circuit& c, const std::vector<std::string>& watch,
                  std::string& trace, int max_passes = 200)
{
    for (int p = 1; p <= max_passes; ++p)
    {
        bool changed = c.step();
        for (const auto& l : watch)
            trace += to_char(c.net(l)->get_state());
        trace += ' ';
        if (!changed)
            return p;
    }
    return -1;
}

/****************************************************************************
 * @brief Clocks a bit pattern into a shift register built from
 *        shift_register_gates()
 * @param[out] trace Every pass of Q0..Q3, for comparing two runs
 * @return true if after every rising edge each stage holds the bit it
 *         should
 ****************************************************************************/
bool run_shift(Circuit& c, const std::vector<int>& bits, std::string& trace,
               std::string* first_error = nullptr)
{
    const std::vector<std::string> q = {"Q0", "Q1", "Q2", "Q3"};
    bool ok = true;
    c.reset();
    for (std::size_t n = 0; n < bits.size(); ++n)
    {
        c.input("D")->set(bits[n] ? State::ON : State::OFF);
        for (State clk : {State::OFF, State::ON})
        {
            c.input("CLK")->set(clk);
            if (traced_settle(c, q, trace) < 0)
            {
                if (ok && first_error)
                    *first_error = std::string("did not settle after ") +
                                   (clk == State::ON ? "rising" : "falling") +
                                   " edge " + std::to_string(n + 1);
                ok = false;
            }
        }
        trace += "| ";

        for (std::size_t i = 0; i < 4 && i <= n; ++i)
        {
            State want = bits[n - i] ? State::ON : State::OFF;
            if (c.net(q[i])->get_state() != want)
            {
                if (ok && first_error)
                    *first_error = "after clock " + std::to_string(n + 1) +
                                   ", Q" + std::to_string(i) + " = " +
                                   to_char(c.net(q[i])->get_state()) +
                                   ", expected " + to_char(want);
                ok = false;
            }
        }
    }
    return ok;
}

TEST_CASE("test_races")
{
    const State on = State::ON, off = State::OFF;
    const std::vector<int> pattern = {1, 0, 1, 1, 0, 0, 1, 0, 1, 1, 1, 0};

    /*----------------------------------------------------------------------
     * 1. Evaluation order independence
     *    Without an event queue the worry is that the answer depends on
     *    which gate happens to be evaluated first. Build the same shift
     *    register 50 times in shuffled orders and require every run to
     *    produce the identical pass-by-pass trace, not just the same end
     *    result.
     *--------------------------------------------------------------------*/
    {
        std::string ref_trace;
        Circuit ref("order_ref");
        build_netlist(ref, {"D", "CLK"}, {"Q0", "Q1", "Q2", "Q3"},
                      shift_register_gates(0));
        bool ref_ok = run_shift(ref, pattern, ref_trace);

        int mismatches = 0;
        for (unsigned seed = 1; seed <= 50; ++seed)
        {
            std::mt19937 rng(seed);
            Circuit c("order_shuffled");
            build_netlist(c, {"D", "CLK"}, {"Q0", "Q1", "Q2", "Q3"},
                          shift_register_gates(0), &rng);
            std::string t;
            run_shift(c, pattern, t);
            if (t != ref_trace)
                ++mismatches;
        }
        check_named("shift register works", ref_ok);
        check_named("50 shuffled build orders give identical traces",
                    mismatches == 0);
    }

    /*----------------------------------------------------------------------
     * 2. Static-1 hazard
     *    Y = A.S + B.S'   with A = B = 1, so Y should stay 1 while S
     *    falls. The S' path is one gate longer, so for one pass neither
     *    AND term is 1 and Y glitches low. Real hardware does the same.
     *    Y' feeds the set input of an SR latch, so the glitch is caught.
     *    Adding the consensus term A.B removes the hazard.
     *--------------------------------------------------------------------*/
    for (int fixed = 0; fixed < 2; ++fixed)
    {
        std::vector<Gate> g = {
            {BC::NOT, {"S"}, "nS"},       {BC::AND, {"A", "S"}, "t1"},
            {BC::AND, {"B", "nS"}, "t2"}, {BC::NOT, {"Y"}, "nY"},
            {BC::NOR, {"R", "Qn"}, "Q"},  {BC::NOR, {"nY", "Q"}, "Qn"},
        };
        if (fixed)
        {
            g.push_back({BC::AND, {"A", "B"}, "t3"});
            g.push_back({BC::OR, {"t1", "t2", "t3"}, "Y"});
        }
        else
            g.push_back({BC::OR, {"t1", "t2"}, "Y"});

        Circuit c(fixed ? "hazard_fixed" : "hazard");
        build_netlist(c, {"A", "B", "S", "R"}, {"Y", "Q"}, g);
        c.reset();
        c.input("A")->set(on);
        c.input("B")->set(on);
        c.input("S")->set(on);
        c.input("R")->set(on); // clear the catch latch
        c.settle();
        c.input("R")->set(off);
        c.settle();

        c.input("S")->set(off);
        std::string trace;
        int p = traced_settle(c, {"Y", "Q", "Qn"}, trace, 10);
        bool glitched = false;
        for (std::size_t i = 0; i < trace.size(); i += 4)
            if (trace[i] == '0')
                glitched = true;
        bool y_ok = c.net("Y")->get_state() == on;
        bool latch_clear = p > 0 && c.net("Q")->get_state() == off;

        if (!fixed)
        {
            check_named("hazard: Y ends at 1", y_ok);
            check_named("hazard: Y glitches low for a pass", glitched);
            check_named("hazard: 1-pass glitch throws catch latch into "
                        "oscillation",
                        p < 0);
        }
        else
        {
            check_named("consensus term: no glitch, latch stays clear",
                        y_ok && !glitched && latch_clear);
        }
    }

    /*----------------------------------------------------------------------
     * 3. SR latch critical race
     *    Releasing S = R = 1 to S = R = 0 at the same instant is a true
     *    race. With identical gate delays both NOR outputs flip together
     *    forever. Real latches settle randomly (metastability). Releasing
     *    R one pass before S breaks the tie and S wins.
     *--------------------------------------------------------------------*/
    {
        std::vector<Gate> g = {
            {BC::NOR, {"R", "Qn"}, "Q"},
            {BC::NOR, {"S", "Q"}, "Qn"},
        };
        Circuit c("sr_race");
        build_netlist(c, {"S", "R"}, {"Q", "Qn"}, g);

        c.reset();
        c.input("S")->set(on);
        c.input("R")->set(on);
        c.settle();
        c.input("S")->set(off);
        c.input("R")->set(off);
        std::string trace;
        int p = traced_settle(c, {"Q", "Qn"}, trace, 8);
        check_named("simultaneous release oscillates", p < 0);

        c.input("S")->set(on);
        c.input("R")->set(on);
        c.settle();
        c.input("R")->set(off);
        c.step();
        c.input("S")->set(off);
        bool settled = c.settle();
        check_named("release R one pass early: settles with Q = 1",
                    settled && c.net("Q")->get_state() == on &&
                        c.net("Qn")->get_state() == off);

        /*------------------------------------------------------------------
         * Minimum pulse width. A latch only sets cleanly if S stays high
         * long enough to get around its two gate feedback loop. Shorter
         * pulses are the unit delay version of a metastable latch.
         *----------------------------------------------------------------*/
        bool one_osc = false, two_sets = false;
        for (int w = 1; w <= 3; ++w)
        {
            c.reset();
            c.input("S")->set(off);
            c.input("R")->set(on);
            c.settle();
            c.input("R")->set(off);
            c.settle();
            c.input("S")->set(on);
            for (int i = 0; i < w; ++i)
                c.step();
            c.input("S")->set(off);
            int pw = settle_count(c, 50);
            bool set = pw > 0 && c.net("Q")->get_state() == on;
            if (w == 1)
                one_osc = pw < 0;
            if (w == 2)
                two_sets = set;
        }
        check_named("1-pass set pulse: latch oscillates", one_osc);
        check_named("2-pass set pulse: latch sets cleanly", two_sets);
    }

    /*----------------------------------------------------------------------
     * 4. D latch setup time
     *    Latch holds 1. D drops to 0, then E drops k passes later. If E
     *    falls too soon the new value never gets in. Somewhere in
     *    between a runt pulse reaches the cross coupled NORs, which is the
     *    unit delay version of metastability.
     *--------------------------------------------------------------------*/
    {
        std::vector<Gate> g;
        add_d_latch(g, "l_", "D", "E", "Q", "Qn");
        std::string first, last;
        int min_capture = -1;
        bool monotonic = true;
        for (int k = 0; k <= 6; ++k)
        {
            Circuit c("setup");
            build_netlist(c, {"D", "E"}, {"Q", "Qn"}, g);
            c.reset();
            c.input("E")->set(on);
            c.input("D")->set(on);
            c.settle();
            c.input("D")->set(off);
            for (int i = 0; i < k; ++i)
                c.step();
            c.input("E")->set(off);
            int p = settle_count(c, 50);
            State q = c.net("Q")->get_state();

            std::string r = p < 0      ? "oscillates (runt pulse)"
                            : q == off ? "captured new value 0"
                            : q == on  ? "held old value 1"
                                       : "unknown";
            if (k == 0)
                first = r;
            last = r;
            if (q == off && p > 0 && min_capture < 0)
                min_capture = k;
            if (min_capture >= 0 && !(q == off && p > 0))
                monotonic = false;
        }
        check_named("E falls with D: old value held",
                    first == "held old value 1");
        check_named("enough setup time: new value captured",
                    last == "captured new value 0");
        check_named("once captured, more setup time keeps capturing",
                    monotonic);
    }

    /*----------------------------------------------------------------------
     * 5. Clock skew race in a shift register
     *    With the clock delayed along the data direction, a stage's
     *    output can change before the next stage's master latch closes,
     *    so one bit shoots through two stages in one clock. No skew must
     *    work. Some amount of skew must break it, or the simulator would
     *    be hiding a real race.
     *--------------------------------------------------------------------*/
    {
        int first_fail = -1;
        bool zero_ok = false;
        for (int skew = 0; skew <= 6; ++skew)
        {
            Circuit c("skew");
            build_netlist(c, {"D", "CLK"}, {"Q0", "Q1", "Q2", "Q3"},
                          shift_register_gates(skew));
            std::string t, err;
            bool ok = run_shift(c, pattern, t, &err);
            if (skew == 0)
                zero_ok = ok;
            if (!ok && first_fail < 0)
                first_fail = skew;
        }
        check_named("no clock skew: shifts correctly", zero_ok);
        check_named("enough clock skew: race-through is reproduced",
                    first_fail > 0);
    }
}

/*==========================================================================*
 *                          GATE DELAY TESTS                                *
 *==========================================================================*/

/****************************************************************************
 * @brief Drives a pulse into input A of a circuit and records net Y
 * @param[in] width Passes the pulse stays ON
 * @param[in] total Passes to record in all
 * @return Y per pass as a string of 0/1/U/Z
 ****************************************************************************/
// width is the pulse length, total the pass count
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
std::string pulse_trace(Circuit& c, int width, int total)
{
    c.reset();
    c.input("A")->set(State::OFF);
    c.settle();
    c.input("A")->set(State::ON);
    std::string t;
    for (int p = 1; p <= total; ++p)
    {
        c.step();
        t += to_char(c.net("Y")->get_state());
        if (p == width)
            c.input("A")->set(State::OFF);
    }
    return t;
}

TEST_CASE("test_delays")
{
    const State on = State::ON, off = State::OFF;

    /*----------------------------------------------------------------------
     * 1. A NOT gate with delay d changes its output exactly d passes after
     *    its input, and settle() keeps going through the quiet passes in
     *    between instead of stopping early.
     *--------------------------------------------------------------------*/
    for (DelayModel m : {DelayModel::INERTIAL, DelayModel::TRANSPORT})
    {
        bool timing_ok = true, settle_ok = true;
        for (unsigned d : {1u, 2u, 3u, 5u, 20u})
        {
            Circuit c("delay");
            build_netlist(c, {"A"}, {"Y"}, {{BC::NOT, {"A"}, "Y", d, m}});
            c.reset();
            c.input("A")->set(off);
            c.settle(200);

            c.input("A")->set(on);
            int changed_at = -1;
            for (int p = 1; p <= 40 && changed_at < 0; ++p)
            {
                c.step();
                if (c.net("Y")->get_state() == off)
                    changed_at = p;
            }
            if (changed_at != int(d))
                timing_ok = false;

            c.input("A")->set(off);
            if (settle_count(c, 200) != int(d) + 1)
                settle_ok = false;
        }
        std::string name = m == DelayModel::INERTIAL ? "inertial" : "transport";
        check_named(name + ": output changes exactly d passes later",
                    timing_ok);
        check_named(name + ": settle() waits out the delay", settle_ok);
    }

    /*----------------------------------------------------------------------
     * 2. Pulse filtering. A NOT gate with delay 3 gets an input pulse
     *    w passes wide. Inertial drops pulses narrower than 3, transport
     *    passes every pulse through unchanged.
     *--------------------------------------------------------------------*/
    {
        bool inertial_ok = true, transport_ok = true;
        for (DelayModel m : {DelayModel::INERTIAL, DelayModel::TRANSPORT})
        {
            Circuit c("pulse");
            build_netlist(c, {"A"}, {"Y"}, {{BC::NOT, {"A"}, "Y", 3, m}});
            for (int w = 1; w <= 4; ++w)
            {
                std::string t = pulse_trace(c, w, 10);
                int low = int(std::count(t.begin(), t.end(), '0'));
                if (m == DelayModel::INERTIAL && low != (w < 3 ? 0 : w))
                    inertial_ok = false;
                if (m == DelayModel::TRANSPORT && low != w)
                    transport_ok = false;
            }
        }
        check_named("inertial: pulses under 3 passes are swallowed",
                    inertial_ok);
        check_named("transport: every pulse gets through, same width",
                    transport_ok);
    }

    /*----------------------------------------------------------------------
     * 3. The static-1 hazard from the race tests, with an inertial delay
     *    of 2 on the OR gate. The one-pass glitch is now filtered, so the
     *    catch latch stays clear without the consensus term.
     *--------------------------------------------------------------------*/
    {
        std::vector<Gate> g = {
            {BC::NOT, {"S"}, "nS"},       {BC::AND, {"A", "S"}, "t1"},
            {BC::AND, {"B", "nS"}, "t2"}, {BC::OR, {"t1", "t2"}, "Y", 2},
            {BC::NOT, {"Y"}, "nY"},       {BC::NOR, {"R", "Qn"}, "Q"},
            {BC::NOR, {"nY", "Q"}, "Qn"},
        };
        Circuit c("hazard_delay");
        build_netlist(c, {"A", "B", "S", "R"}, {"Y", "Q"}, g);
        c.reset();
        for (const char* l : {"A", "B", "S", "R"})
            c.input(l)->set(on);
        c.settle();
        c.input("R")->set(off);
        c.settle();
        c.input("S")->set(off);
        std::string t;
        int p = traced_settle(c, {"Y"}, t, 20);
        check_named("hazard: OR delay 2 filters the glitch, latch stays clear",
                    p > 0 && t.find('0') == std::string::npos &&
                        c.net("Q")->get_state() == off);
    }

    /*----------------------------------------------------------------------
     * 4. The SR latch release race. With equal delays it oscillates
     *    forever. Give the two NORs different delays and the faster one
     *    wins, the way a real latch eventually picks a side.
     *--------------------------------------------------------------------*/
    {
        std::vector<Gate> g = {
            {BC::NOR, {"R", "Qn"}, "Q", 1},
            {BC::NOR, {"S", "Q"}, "Qn", 2},
        };
        Circuit c("sr_delay");
        build_netlist(c, {"S", "R"}, {"Q", "Qn"}, g);
        c.reset();
        c.input("S")->set(on);
        c.input("R")->set(on);
        c.settle();
        c.input("S")->set(off);
        c.input("R")->set(off);
        bool settled = c.settle();
        check_named("SR release race: unequal delays resolve it (Q = 1)",
                    settled && c.net("Q")->get_state() == on &&
                        c.net("Qn")->get_state() == off);
    }

    /*----------------------------------------------------------------------
     * 5. Ring oscillator with delays 2, 3 and 4. Every half period is
     *    2 + 3 + 4 = 9 passes.
     *--------------------------------------------------------------------*/
    {
        std::vector<Gate> g = {
            {BC::NAND, {"EN", "X3"}, "X1", 2},
            {BC::NOT, {"X1"}, "X2", 3},
            {BC::NOT, {"X2"}, "X3", 4},
        };
        Circuit c("ring_delay");
        build_netlist(c, {"EN"}, {"X1"}, g);
        c.reset();
        c.input("EN")->set(off);
        c.settle();
        c.input("EN")->set(on);

        std::vector<int> edges;
        State last = c.net("X1")->get_state();
        for (int p = 1; p <= 120; ++p)
        {
            c.step();
            State now = c.net("X1")->get_state();
            if (now != last)
                edges.push_back(p);
            last = now;
        }
        bool ok = edges.size() > 6;
        for (std::size_t i = 1; i < edges.size(); ++i)
            if (edges[i] - edges[i - 1] != 9)
                ok = false;
        check_named("ring oscillator half period = sum of delays (9)", ok);
    }

    /*----------------------------------------------------------------------
     * 6. Order independence still holds with delays and pending events.
     *    Every gate of the shift register gets a delay from 1 to 3 (fixed
     *    per gate), then the circuit is built in 30 shuffled orders.
     *--------------------------------------------------------------------*/
    {
        std::vector<Gate> g = shift_register_gates(0);
        std::mt19937 drng(7);
        for (std::size_t i = 0; i < g.size(); ++i)
        {
            g[i].delay = 1 + drng() % 3;
            g[i].model = (i % 2) ? DelayModel::INERTIAL : DelayModel::TRANSPORT;
        }
        const std::vector<int> pattern = {1, 0, 1, 1, 0, 0, 1, 0};

        Circuit ref("ref");
        build_netlist(ref, {"D", "CLK"}, {"Q0", "Q1", "Q2", "Q3"}, g);
        std::string ref_trace;
        run_shift(ref, pattern, ref_trace);

        int mismatches = 0;
        for (unsigned seed = 1; seed <= 30; ++seed)
        {
            std::mt19937 rng(seed);
            Circuit c("shuffled");
            build_netlist(c, {"D", "CLK"}, {"Q0", "Q1", "Q2", "Q3"}, g, &rng);
            std::string t;
            run_shift(c, pattern, t);
            if (t != ref_trace)
                ++mismatches;
        }
        check_named("mixed delays: 30 shuffled build orders, identical traces",
                    mismatches == 0);
    }
}

/*==========================================================================*
 *                         ACTIVE SET TESTS                                 *
 *==========================================================================*/

/****************************************************************************
 * @brief Measures how much work the active set does compared with the
 *        old "evaluate everything every pass" loop
 *
 * @details
 *   - ALU: random cases, evaluations actually run vs leaf_count * passes
 *   - 32 adders side by side: changing one input bit of one adder must
 *     only wake up that adder, not the other 31
 *   - setting an input to the value it already has costs nothing
 ****************************************************************************/
TEST_CASE("test_active_set")
{
    // ALU work per case
    {
        Circuit c("alu_work");
        build_alu(c);
        c.reset();
        c.settle();

        std::mt19937 rng(99);
        std::uint64_t done = 0, full = 0;
        for (int i = 0; i < 5000; ++i)
        {
            set_bus(c, "A", 8, rng() & 0xFF);
            set_bus(c, "B", 8, rng() & 0xFF);
            set_bus(c, "OP", 3, rng() & 7);
            std::uint64_t before = c.evaluations();
            int p = settle_count(c);
            done += c.evaluations() - before;
            full += std::uint64_t(p) * c.leaf_count();
        }
        double ratio = double(done) / double(full);
        check_named("ALU does under half the work of a full sweep",
                    ratio < 0.5);
    }

    // locality
    {
        Circuit c("many_adders");
        const int copies = 32;
        for (int k = 0; k < copies; ++k)
        {
            std::string p = "x" + std::to_string(k) + "_";
            std::vector<Net*> a, b, s;
            for (int i = 0; i < 8; ++i)
            {
                c.add_input(p + "A" + std::to_string(i));
                c.add_input(p + "B" + std::to_string(i));
                c.add_output(p + "S" + std::to_string(i));
                a.push_back(c.net(p + "A" + std::to_string(i)));
                b.push_back(c.net(p + "B" + std::to_string(i)));
                s.push_back(c.net(p + "S" + std::to_string(i)));
            }
            c.add_input(p + "Cin");
            c.add_output(p + "Cout");
            build_adder8(c, a, b, c.net(p + "Cin"), s, c.net(p + "Cout"),
                         p + "adder");
        }
        c.reset();
        for (int k = 0; k < copies; ++k)
        {
            std::string p = "x" + std::to_string(k) + "_";
            set_bus(c, p + "A", 8, 0xFF);
            set_bus(c, p + "B", 8, 0x00);
            c.input(p + "Cin")->set(State::OFF);
        }
        c.settle();

        // 0xFF + 0 + 1 ripples a carry through all 8 bits of one adder
        std::uint64_t before = c.evaluations();
        c.input("x0_Cin")->set(State::ON);
        int p = settle_count(c);
        std::uint64_t used = c.evaluations() - before;
        std::size_t per_adder = c.leaf_count() / copies;
        check_named("only the adder whose input changed does any work",
                    used <= per_adder * 2 && read_bus(c, "x0_S", 8) == 0 &&
                        read_bit(c, "x0_Cout") == 1);

        before = c.evaluations();
        c.input("x5_A3")->set(State::ON); // already ON
        p = settle_count(c);
        check_named("setting an input to its current value costs nothing",
                    c.evaluations() == before && p == 1);
    }
}

/*==========================================================================*
 *                          SUBCIRCUIT TESTS                                 *
 *==========================================================================*/

/****************************************************************************
 * @brief Builds an instance of def in c, with a driver switch per input and
 *        a reader LED per output, then calls instantiate()
 ****************************************************************************/
void build_instance(Circuit& c, const SubcircuitDef& def,
                    std::vector<BasicComponent*>& switches,
                    std::vector<BasicComponent*>& leds)
{
    std::vector<Component*> in_nets, out_nets;
    for (const auto& input : def.inputs)
    {
        Net* n = c.add_net("in_" + input.label);
        in_nets.push_back(n);
        switches.push_back(
            c.add({}, {n}, input.label + "_drv", BC::SWITCH, State::OFF));
    }
    for (const auto& output : def.outputs)
    {
        Net* n = c.add_net("out_" + output.label);
        out_nets.push_back(n);
        leds.push_back(c.add({n}, {}, output.label + "_led", BC::LED));
    }
    instantiate(def, in_nets, out_nets, c);
}

/****************************************************************************
 * @brief Original single input inverter, returned as an extracted definition
 ****************************************************************************/
Extraction make_not_def()
{
    Circuit c("orig_not");
    Net *a = c.add_net("A"), *b = c.add_net("B");
    std::vector<SelectedComponent> sel = {
        {c.add({}, {a}, "A", BC::SWITCH, State::OFF), 0, 0},
        {c.add({b}, {}, "B", BC::LED), 100, 0},
        {c.add({a}, {b}, "Inv", BC::NOT), 50, 0},
    };
    return extract_definition(sel, "NotDef");
}

/****************************************************************************
 * @brief Original two input AND gate, returned as an extracted definition
 ****************************************************************************/
Extraction make_and_def()
{
    Circuit c("orig_and");
    Net *a = c.add_net("A"), *b = c.add_net("B"), *y = c.add_net("Y");
    std::vector<SelectedComponent> sel = {
        {c.add({}, {a}, "A", BC::SWITCH, State::OFF), 0, 0},
        {c.add({}, {b}, "B", BC::SWITCH, State::OFF), 0, 20},
        {c.add({y}, {}, "Y", BC::LED), 100, 10},
        {c.add({a, b}, {y}, "AndGate", BC::AND), 50, 10},
    };
    return extract_definition(sel, "AndDef");
}

/****************************************************************************
 * @brief Original XOR built from five gates, returned as an extracted def
 * @details Y = (A AND NOT B) OR (NOT A AND B)
 ****************************************************************************/
Extraction make_xor_def()
{
    Circuit c("orig_xor");
    Net *a = c.add_net("A"), *b = c.add_net("B"), *y = c.add_net("Y");
    Net *na = c.add_net("nA"), *nb = c.add_net("nB");
    Net *t1 = c.add_net("t1"), *t2 = c.add_net("t2");
    std::vector<SelectedComponent> sel = {
        {c.add({}, {a}, "A", BC::SWITCH, State::OFF), 0, 0},
        {c.add({}, {b}, "B", BC::SWITCH, State::OFF), 0, 20},
        {c.add({y}, {}, "Y", BC::LED), 200, 10},
        {c.add({a}, {na}, "notA", BC::NOT), 50, 0},
        {c.add({b}, {nb}, "notB", BC::NOT), 50, 20},
        {c.add({a, nb}, {t1}, "and1", BC::AND), 100, 0},
        {c.add({na, b}, {t2}, "and2", BC::AND), 100, 20},
        {c.add({t1, t2}, {y}, "orGate", BC::OR), 150, 10},
    };
    return extract_definition(sel, "XorDef");
}

/****************************************************************************
 * @brief A shell definition that embeds the XOR definition as one instance
 * @details The shell's ports wire through to the embedded instance's ports,
 *          so instantiating the shell must behave like the XOR itself.
 ****************************************************************************/
SubcircuitDef make_nested_xor_def()
{
    SubcircuitDef wrapper;
    wrapper.name = "NestedXor";
    wrapper.inputs = {{"A", 0, 0}, {"B", 0, 20}};
    wrapper.outputs = {{"Y", 100, 10}};
    wrapper.components = {
        {BasicComponents::QTCIRCUIT, "U1", 50, 10, State::OFF, 0}};
    wrapper.wires = {{{0, 0, true, false}, {0, 0, false, false}},
                     {{1, 0, true, false}, {0, 1, false, false}},
                     {{0, 0, false, true}, {0, 0, true, true}}};
    wrapper.nested.push_back(make_xor_def().def);
    return wrapper;
}

/****************************************************************************
 * @brief AC1: switches/LEDs become pins ordered ascending by (y, then x)
 ****************************************************************************/
TEST_CASE("test_subcircuit_extract_pins")
{
    Circuit c("pin_order");
    auto sw = [&](const std::string& l, double x, double y) {
        Net* n = c.add_net(l + "_net");
        return SelectedComponent {c.add({}, {n}, l, BC::SWITCH, State::OFF), x,
                                  y};
    };
    auto led = [&](const std::string& l, double x, double y) {
        Net* n = c.add_net(l + "_net");
        return SelectedComponent {c.add({n}, {}, l, BC::LED), x, y};
    };

    // Deliberately out of (y, x) order; B and D tie and must stay stable.
    std::vector<SelectedComponent> sel = {
        sw("A", 300, 10), sw("B", 10, 10),    sw("C", 10, 0),
        sw("D", 10, 10),  led("Y1", 400, 50), led("Y0", 100, 20),
    };
    Net* gn = c.add_net("gn");
    sel.push_back({c.add({gn}, {gn}, "Gate", BC::NOT, State::ON), 20, 5});

    Extraction ex = extract_definition(sel, "Ordered");
    const SubcircuitDef& d = ex.def;

    check_named("definition keeps its name", d.name == "Ordered");

    const std::vector<std::string> want_in = {"C", "B", "D", "A"};
    const std::vector<std::string> want_out = {"Y0", "Y1"};
    bool in_ok = d.inputs.size() == want_in.size();
    bool out_ok = d.outputs.size() == want_out.size();
    for (std::size_t i = 0; in_ok && i < want_in.size(); ++i)
        if (d.inputs[i].label != want_in[i])
            in_ok = false;
    for (std::size_t i = 0; out_ok && i < want_out.size(); ++i)
        if (d.outputs[i].label != want_out[i])
            out_ok = false;
    check_named("inputs ordered (y, x) with matching labels", in_ok);
    check_named("outputs ordered (y, x) with matching labels", out_ok);

    bool pos_ok = in_ok && out_ok;
    if (pos_ok)
    {
        pos_ok = d.inputs[0].y == 0 && d.inputs[0].x == 10 &&
                 d.inputs[1].y == 10 && d.inputs[1].x == 10 &&
                 d.inputs[2].y == 10 && d.inputs[2].x == 10 &&
                 d.inputs[3].y == 10 && d.inputs[3].x == 300 &&
                 d.outputs[0].y == 20 && d.outputs[0].x == 100 &&
                 d.outputs[1].y == 50 && d.outputs[1].x == 400;
    }
    check_named("pin positions match their source components", pos_ok);

    bool comp_ok =
        d.components.size() == 1 && d.components[0].kind == BC::NOT &&
        d.components[0].label == "Gate" && d.components[0].state == State::ON;
    check_named("other selected gate becomes a SubComponent", comp_ok);
}

/****************************************************************************
 * @brief AC2: instantiated NOT / AND / XOR match their truth tables
 ****************************************************************************/
TEST_CASE("test_subcircuit_instantiate_truth_tables")
{
    const State on = State::ON, off = State::OFF;

    // NOT
    {
        Extraction ex = make_not_def();
        if (ex.def.inputs.size() != 1 || ex.def.outputs.size() != 1)
        {
            check_named("instantiated NOT inverts every input", false);
        }
        else
        {
            Circuit c("inst_not");
            std::vector<BasicComponent*> sw, led;
            build_instance(c, ex.def, sw, led);
            bool ok = true;
            for (auto row : {std::pair<State, State> {off, on},
                             std::pair<State, State> {on, off}})
            {
                c.reset();
                sw[0]->set(row.first);
                c.settle();
                if (led[0]->get_state() != row.second)
                    ok = false;
            }
            check_named("instantiated NOT inverts every input", ok);
        }
    }

    // AND
    {
        Extraction ex = make_and_def();
        if (ex.def.inputs.size() != 2 || ex.def.outputs.size() != 1)
        {
            check_named("instantiated AND matches its truth table", false);
        }
        else
        {
            Circuit c("inst_and");
            std::vector<BasicComponent*> sw, led;
            build_instance(c, ex.def, sw, led);
            bool ok = true;
            for (auto row : {std::pair<State, State> {off, off},
                             std::pair<State, State> {off, on},
                             std::pair<State, State> {on, off},
                             std::pair<State, State> {on, on}})
            {
                c.reset();
                sw[0]->set(row.first);
                sw[1]->set(row.second);
                c.settle();
                State want = (row.first == on && row.second == on) ? on : off;
                if (led[0]->get_state() != want)
                    ok = false;
            }
            check_named("instantiated AND matches its truth table", ok);
        }
    }

    // XOR built from gates
    {
        Extraction ex = make_xor_def();
        if (ex.def.inputs.size() != 2 || ex.def.outputs.size() != 1)
        {
            check_named("instantiated XOR matches its truth table", false);
        }
        else
        {
            Circuit c("inst_xor");
            std::vector<BasicComponent*> sw, led;
            build_instance(c, ex.def, sw, led);
            bool ok = true;
            for (auto row : {std::pair<State, State> {off, off},
                             std::pair<State, State> {off, on},
                             std::pair<State, State> {on, off},
                             std::pair<State, State> {on, on}})
            {
                c.reset();
                sw[0]->set(row.first);
                sw[1]->set(row.second);
                c.settle();
                State want = (row.first == row.second) ? off : on;
                if (led[0]->get_state() != want)
                    ok = false;
            }
            check_named("instantiated XOR matches its truth table", ok);
        }
    }
}

/****************************************************************************
 * @brief AC3: two instances of one definition are identical yet independent
 ****************************************************************************/
TEST_CASE("test_subcircuit_independent_instances")
{
    const State on = State::ON, off = State::OFF;

    Extraction ex = make_xor_def();
    if (ex.def.inputs.size() != 2 || ex.def.outputs.size() != 1)
    {
        check_named("two instances can be built", false);
        return;
    }

    Circuit a("inst_a"), b("inst_b");
    std::vector<BasicComponent*> sa, la, sb, lb;
    build_instance(a, ex.def, sa, la);
    build_instance(b, ex.def, sb, lb);
    check_named("two instances can be built", true);

    // Identical inputs must give identical outputs.
    bool same = true;
    for (auto row :
         {std::pair<State, State> {off, off}, std::pair<State, State> {off, on},
          std::pair<State, State> {on, off}, std::pair<State, State> {on, on}})
    {
        a.reset();
        b.reset();
        sa[0]->set(row.first);
        sa[1]->set(row.second);
        sb[0]->set(row.first);
        sb[1]->set(row.second);
        a.settle();
        b.settle();
        State want = (row.first == row.second) ? off : on;
        if (la[0]->get_state() != want || lb[0]->get_state() != want ||
            la[0]->get_state() != lb[0]->get_state())
            same = false;
    }
    check_named("identical inputs give identical outputs", same);

    // Different inputs: changing one instance must not disturb the other.
    a.reset();
    b.reset();
    sa[0]->set(on);
    sa[1]->set(off); // XOR -> 1
    sb[0]->set(off);
    sb[1]->set(off); // XOR -> 0
    a.settle();
    b.settle();
    bool split = la[0]->get_state() == on && lb[0]->get_state() == off;

    sa[0]->set(off); // a now -> 0
    a.settle();
    bool independent =
        split && la[0]->get_state() == off && lb[0]->get_state() == off;

    sb[0]->set(on); // b now -> 1, a stays 0
    b.settle();
    independent =
        independent && lb[0]->get_state() == on && la[0]->get_state() == off;

    check_named("changing one instance leaves the other unchanged",
                independent);
}

/****************************************************************************
 * @brief Reports one named check of the Subcircuit class API
 ****************************************************************************/
void check_api(const std::string& name, bool ok)
{
    check_named(name, ok);
}

/****************************************************************************
 * @brief Builds one instance through the Subcircuit member API
 ****************************************************************************/
void build_class_instance(Circuit& c, const Subcircuit& def,
                          std::vector<BasicComponent*>& switches,
                          std::vector<BasicComponent*>& leds)
{
    std::vector<Component*> in_nets, out_nets;
    for (const auto& i : def.inputs)
    {
        Net* n = c.add_net("cin_" + i.label);
        in_nets.push_back(n);
        switches.push_back(
            c.add({}, {n}, i.label + "_drv", BC::SWITCH, State::OFF));
    }
    for (const auto& i : def.outputs)
    {
        Net* n = c.add_net("cout_" + i.label);
        out_nets.push_back(n);
        leds.push_back(c.add({n}, {}, i.label + "_led", BC::LED));
    }
    def.instantiate(std::move(in_nets), std::move(out_nets), c);
}

/****************************************************************************
 * @brief REQ-13: extract/clone/instantiate on the class preserve REQ-1..REQ-3
 ****************************************************************************/
TEST_CASE("test_subcircuit_class_api")
{
    const State on = State::ON, off = State::OFF;

    // REQ-1: switches and LEDs become ordered pins, gates become components.
    Circuit source("class_api_source");
    Net *net_a = source.add_net("A"), *net_b = source.add_net("B"),
        *net_y = source.add_net("Y");
    std::vector<SelectedComponent> selected = {
        {source.add({}, {net_b}, "B", BC::SWITCH, State::OFF), 0, 20},
        {source.add({}, {net_a}, "A", BC::SWITCH, State::OFF), 0, 0},
        {source.add({net_y}, {}, "Y", BC::LED), 80, 10},
        {source.add({net_a, net_b}, {net_y}, "AndGate", BC::AND), 40, 10},
    };

    Subcircuit::Extraction ex = Subcircuit::extract(selected, "ClassAnd");
    const Subcircuit& def = ex.def;

    check_api("extract() keeps the definition name", def.name() == "ClassAnd");
    check_api("extract() makes one pin per switch and LED",
              def.inputs().size() == 2 && def.outputs().size() == 1);
    check_api("pins are sorted by (y, x) with source labels",
              def.inputs().size() == 2 && def.outputs().size() == 1 &&
                  def.inputs()[0].label == "A" &&
                  def.inputs()[1].label == "B" &&
                  def.outputs()[0].label == "Y");
    check_api("pin positions come from the source components",
              def.inputs().size() == 2 && def.outputs().size() == 1 &&
                  def.inputs()[0].y == 0 && def.inputs()[1].y == 20 &&
                  def.outputs()[0].x == 80 && def.outputs()[0].y == 10);
    check_api("gate definition and internal wires are captured",
              def.components().size() == 1 &&
                  def.components()[0].kind == BC::AND && !def.wires().empty());
    check_api("closed selection has no boundary wires", ex.boundary().empty());

    // clone() is an independent value copy of the definition.
    Subcircuit copy = def.clone();
    check_api("clone() reproduces the definition",
              copy.name() == def.name() &&
                  copy.inputs().size() == def.inputs().size() &&
                  copy.outputs().size() == def.outputs().size() &&
                  copy.components().size() == def.components().size() &&
                  copy.wires().size() == def.wires().size());
    check_api("clone() does not share storage",
              &copy.name() != &def.name() && &copy.inputs() != &def.inputs());

    // REQ-2: the member instantiate() reproduces the original truth table.
    Circuit c("class_api_and");
    std::vector<BasicComponent*> sw, led;
    build_class_instance(c, def, sw, led);
    bool truth = sw.size() == 2 && led.size() == 1;
    if (truth)
    {
        for (auto row : {std::pair<State, State> {off, off},
                         std::pair<State, State> {off, on},
                         std::pair<State, State> {on, off},
                         std::pair<State, State> {on, on}})
        {
            c.reset();
            sw[0]->set(row.first);
            sw[1]->set(row.second);
            c.settle();
            State want = (row.first == on && row.second == on) ? on : off;
            if (led[0]->get_state() != want)
                truth = false;
        }
    }
    check_api("instantiate() reproduces the AND truth table", truth);

    // REQ-3: two instances built from the same definition stay independent.
    Circuit a("class_api_a"), b("class_api_b");
    std::vector<BasicComponent*> sa, la, sb, lb;
    build_class_instance(a, def, sa, la);
    build_class_instance(b, copy, sb, lb);
    bool independent =
        sa.size() == 2 && la.size() == 1 && sb.size() == 2 && lb.size() == 1;
    if (independent)
    {
        a.reset();
        b.reset();
        sa[0]->set(on);
        sa[1]->set(off); // AND -> 0
        sb[0]->set(off);
        sb[1]->set(off); // AND -> 0
        a.settle();
        b.settle();
        independent = la[0]->get_state() == off && lb[0]->get_state() == off;

        sa[0]->set(on);
        sa[1]->set(on); // a -> 1
        a.settle();
        independent = independent && la[0]->get_state() == on &&
                      lb[0]->get_state() == off;

        sb[0]->set(on);
        sb[1]->set(on); // b -> 1, a stays 1
        b.settle();
        independent = independent && lb[0]->get_state() == on;
    }
    check_api("cloned instances simulate independently", independent);
}

/****************************************************************************
 * @brief A pass-through chain nested `levels` levels deep
 * @details
 * Every level embeds the next definition as its single component and wires
 * its input port to the embedded instance's input and its output port to
 * the embedded instance's output. The innermost level is a leaf whose
 * input port is wired straight to its output port.
 ****************************************************************************/
SubcircuitDef make_nested_chain(int levels)
{
    SubcircuitDef def;
    def.name = "leaf";
    def.inputs = {{"A", 0, 0}};
    def.outputs = {{"Y", 40, 0}};
    def.wires = {{{0, 0, true, false}, {0, 0, true, true}}};

    for (int i = 0; i < levels; ++i)
    {
        SubcircuitDef wrapper;
        wrapper.name = "level" + std::to_string(i);
        wrapper.inputs = {{"A", 0, 0}};
        wrapper.outputs = {{"Y", 40, 0}};
        wrapper.components = {
            {BasicComponents::QTCIRCUIT, "U", 20, 0, State::OFF, 0}};
        wrapper.wires = {{{0, 0, true, false}, {0, 0, false, false}},
                         {{0, 0, false, true}, {0, 0, true, true}}};
        wrapper.nested.push_back(def);
        def = wrapper;
    }
    return def;
}

/****************************************************************************
 * @brief AC1: a provider maps a selected component to an embedded definition
 ****************************************************************************/
TEST_CASE("test_subcircuit_extract_embeds_nested")
{
    Circuit c("embed_src");
    Net *a = c.add_net("A"), *y = c.add_net("Y");
    std::vector<SelectedComponent> sel = {
        {c.add({}, {a}, "A", BC::SWITCH, State::OFF), 0, 0},
        {c.add({y}, {}, "Y", BC::LED), 100, 0},
        {c.add({a}, {y}, "G", BC::NOT), 50, 0},
    };

    const SubcircuitDef embedded = make_not_def().def;
    const SubcircuitDef* found = &embedded;
    const Subcircuit::NestedProvider provider =
        [found](BasicComponent* bc) -> const SubcircuitDef* {
        return bc->kind() == BC::NOT ? found : nullptr;
    };

    Extraction ex = extract_definition(sel, "Outer", provider);
    check_named(
        "the provider's definition is embedded with its index set",
        ex.def.components.size() == 1 && ex.def.components[0].nested == 0 &&
            ex.def.nested.size() == 1 && ex.def.nested[0].name() == "NotDef" &&
            ex.def.nested[0].components.size() == 1);

    // Without a provider the same selection keeps the old stub behavior.
    Extraction plain = extract_definition(sel, "Outer");
    check_named("null provider keeps the stub behavior",
                plain.def.components.size() == 1 &&
                    plain.def.components[0].nested == -1 &&
                    plain.def.nested.empty());
}

/****************************************************************************
 * @brief AC2: a definition embedding an instance simulates like the inlined
 *        content
 ****************************************************************************/
TEST_CASE("test_subcircuit_nested_instantiate_truth_tables")
{
    const State on = State::ON, off = State::OFF;
    const SubcircuitDef nested_xor = make_nested_xor_def();

    // Circuit one: a shell that embeds the XOR definition as one instance.
    Circuit nested_c("nested_xor");
    std::vector<BasicComponent*> sw_n, led_n;
    build_instance(nested_c, nested_xor, sw_n, led_n);

    // Circuit two: the same XOR hand-inlined from its five gates.
    Circuit inline_c("inline_xor");
    Net *a = inline_c.add_net("A"), *b = inline_c.add_net("B"),
        *y = inline_c.add_net("Y");
    Net *na = inline_c.add_net("nA"), *nb = inline_c.add_net("nB");
    Net *t1 = inline_c.add_net("t1"), *t2 = inline_c.add_net("t2");
    std::vector<BasicComponent*> sw_i = {
        inline_c.add({}, {a}, "A_drv", BC::SWITCH, State::OFF),
        inline_c.add({}, {b}, "B_drv", BC::SWITCH, State::OFF),
    };
    BasicComponent* led_i = inline_c.add({y}, {}, "Y_led", BC::LED);
    inline_c.add({a}, {na}, "notA", BC::NOT);
    inline_c.add({b}, {nb}, "notB", BC::NOT);
    inline_c.add({a, nb}, {t1}, "and1", BC::AND);
    inline_c.add({na, b}, {t2}, "and2", BC::AND);
    inline_c.add({t1, t2}, {y}, "orGate", BC::OR);

    bool ok = sw_n.size() == 2 && led_n.size() == 1;
    for (auto row :
         {std::pair<State, State> {off, off}, std::pair<State, State> {off, on},
          std::pair<State, State> {on, off}, std::pair<State, State> {on, on}})
    {
        nested_c.reset();
        inline_c.reset();
        sw_n[0]->set(row.first);
        sw_n[1]->set(row.second);
        sw_i[0]->set(row.first);
        sw_i[1]->set(row.second);
        nested_c.settle();
        inline_c.settle();
        State want = (row.first == row.second) ? off : on;
        if (led_n[0]->get_state() != want || led_i->get_state() != want ||
            led_n[0]->get_state() != led_i->get_state())
            ok = false;
    }
    check_named("the nested XOR matches the hand-inlined XOR on every row", ok);
}

/****************************************************************************
 * @brief AC4: nesting up to 32 levels instantiates, deeper is rejected
 ****************************************************************************/
TEST_CASE("test_subcircuit_nesting_depth_guard")
{
    const State on = State::ON;

    SubcircuitDef deep = make_nested_chain(32);
    {
        Circuit c("depth_ok");
        std::vector<BasicComponent*> sw, led;
        REQUIRE_NOTHROW(build_instance(c, deep, sw, led));
        c.reset();
        sw[0]->set(on);
        c.settle();
        check_named("32 nested levels still simulate",
                    led.size() == 1 && led[0]->get_state() == on);
    }

    SubcircuitDef too_deep = make_nested_chain(33);
    Circuit c("depth_rejected");
    std::vector<BasicComponent*> sw, led;
    CHECK_THROWS_AS(build_instance(c, too_deep, sw, led), InvalidArgumentError);
}

// ===========================================================================
// Multithreading
// ===========================================================================

TEST_CASE("test_thread_pool")
{
    ThreadPool pool(4);
    REQUIRE(pool.size() == 4);

    SECTION("every chunk runs exactly once")
    {
        for (std::size_t chunks : {0u, 1u, 2u, 7u, 1000u})
        {
            std::vector<std::atomic<int>> hits(chunks);
            REQUIRE(pool.run(chunks, [&](std::size_t i) { ++hits[i]; }));
            for (std::size_t i = 0; i < chunks; ++i)
                CHECK(hits[i].load() == 1);
        }
    }

    SECTION("a job that asks the pool for help is told it is busy")
    {
        std::atomic<int> refused {0};
        REQUIRE(pool.run(16, [&](std::size_t) {
            if (!pool.run(4, [](std::size_t) {}))
                ++refused;
        }));
        CHECK(refused.load() == 16);
    }

    SECTION("an exception reaches the caller and the pool still works")
    {
        CHECK_THROWS_AS(pool.run(64,
                                 [](std::size_t i) {
                                     if (i == 10)
                                         throw InvalidArgumentError();
                                 }),
                        InvalidArgumentError);
        std::atomic<int> n {0};
        REQUIRE(pool.run(64, [&](std::size_t) { ++n; }));
        CHECK(n.load() == 64);
    }

    SECTION("a pool of one runs everything on the caller")
    {
        ThreadPool solo(1);
        const auto me = std::this_thread::get_id();
        bool same = true;
        REQUIRE(solo.run(8, [&](std::size_t) {
            same = same && std::this_thread::get_id() == me;
        }));
        CHECK(same);
    }
}

namespace
{
/****************************************************************************
 * @brief A random gate: kind, delay, and which nets it reads and drives
 ****************************************************************************/
struct RandomGate
{
    BasicComponents kind;
    std::vector<std::size_t> in;
    std::size_t out;
    std::uint64_t delay;
    DelayModel model;
};

/****************************************************************************
 * @brief A random circuit with feedback loops, shared nets (conflicts),
 *        tri-state drivers and mixed delays, built the same way twice
 ****************************************************************************/
struct RandomDesign
{
    std::size_t nets = 0;
    std::size_t switches = 0;
    std::vector<RandomGate> gates;

    // seed feeds the rng, sizes count elements
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    RandomDesign(std::uint32_t seed, std::size_t n_switches,
                 std::size_t n_gates)
        : nets(n_switches + n_gates * 9 / 10), switches(n_switches)
    {
        std::mt19937 rng(seed);
        auto pick = [&](std::size_t n) {
            return std::uniform_int_distribution<std::size_t>(0, n - 1)(rng);
        };
        const int first = static_cast<int>(BasicComponents::NOT);
        const int last = static_cast<int>(BasicComponents::ODD_PARITY);
        for (std::size_t g = 0; g < n_gates; ++g)
        {
            RandomGate gate;
            gate.kind = static_cast<BasicComponents>(
                first + static_cast<int>(pick(last - first + 1)));
            const std::size_t n_in = (gate.kind == BasicComponents::NOT ||
                                      gate.kind == BasicComponents::BUFFER)
                                         ? 1
                                         : 2 + pick(3);
            for (std::size_t i = 0; i < n_in; ++i)
                gate.in.push_back(pick(nets));
            // switch nets have one driver; the rest are fair game, and with
            // fewer nets than gates some get several drivers
            gate.out = switches + pick(nets - switches);
            gate.delay = 1 + pick(4);
            gate.model = pick(2) ? DelayModel::INERTIAL : DelayModel::TRANSPORT;
            gates.push_back(gate);
        }
    }

    std::vector<Net*> build(Circuit& c) const
    {
        std::vector<Net*> n(nets);
        for (std::size_t i = 0; i < switches; ++i)
        {
            c.add_input("s" + std::to_string(i), State::OFF);
            n[i] = c.net("s" + std::to_string(i));
        }
        for (std::size_t i = switches; i < nets; ++i)
            n[i] = c.add_net("n" + std::to_string(i));
        for (std::size_t g = 0; g < gates.size(); ++g)
        {
            const RandomGate& gate = gates[g];
            std::vector<Component*> in;
            in.reserve(gate.in.size());
            for (std::size_t i : gate.in)
                in.push_back(n[i]);
            c.add(in, {n[gate.out]}, "g" + std::to_string(g), gate.kind)
                ->set_delay(gate.delay, gate.model);
        }
        return n;
    }
};

/****************************************************************************
 * @brief Checks two circuits built from one design hold the same values
 ****************************************************************************/
void check_same(const std::vector<Net*>& a, const std::vector<Net*>& b)
{
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        INFO("net " << i);
        REQUIRE(a[i]->state() == b[i]->state());
        REQUIRE(a[i]->conflict() == b[i]->conflict());
    }
}
} // namespace

TEST_CASE("test_parallel_matches_serial")
{
    // min_batch 1 splits every pass, however small, so the parallel path is
    // exercised on every pass, including passes with one or two items
    for (std::uint32_t seed : {1u, 2u, 3u, 42u})
    {
        INFO("seed " << seed);
        const RandomDesign design(seed, 64, 3000);

        Circuit serial("serial");
        Circuit parallel("parallel");
        serial.set_parallel(false);
        parallel.set_parallel(true, 1);
        const std::vector<Net*> sn = design.build(serial);
        const std::vector<Net*> pn = design.build(parallel);

        std::mt19937 rng(static_cast<std::bernoulli_distribution::result_type>(
            seed * 7919u));
        for (int round = 0; round < 12; ++round)
        {
            for (int pass = 0; pass < 25; ++pass)
            {
                const bool s_more = serial.step();
                const bool p_more = parallel.step();
                REQUIRE(s_more == p_more);
                REQUIRE(serial.time() == parallel.time());
                REQUIRE(serial.evaluations() == parallel.evaluations());
                check_same(sn, pn);
            }

            // flip a few switches on both, the same way
            for (int k = 0; k < 4; ++k)
            {
                const std::string label =
                    "s" + std::to_string(rng() % design.switches);
                const State s = (rng() & 1u) ? State::ON : State::OFF;
                serial.input(label)->set(s);
                parallel.input(label)->set(s);
            }

            if (round == 6)
            {
                serial.reset();
                parallel.reset();
            }
        }
    }
}

TEST_CASE("test_parallel_large_adder")
{
    // A long ripple of full adders built from XOR/AND/OR settles to the
    // same sum with or without threads, and big passes really do split
    constexpr int BITS = 1024;
    auto build = [&BITS](Circuit& c) {
        c.add_input("cin", State::OFF);
        Net* carry = c.net("cin");
        for (int i = 0; i < BITS; ++i)
        {
            const std::string b = std::to_string(i);
            c.add_input("a" + b, State::OFF);
            c.add_input("b" + b, State::OFF);
            Net* a = c.net("a" + b);
            Net* bb = c.net("b" + b);
            Net* x = c.add_net("x" + b);
            Net* s = c.add_net("s" + b);
            Net* t1 = c.add_net("t1_" + b);
            Net* t2 = c.add_net("t2_" + b);
            Net* co = c.add_net("c" + b);
            c.add({a, bb}, {x}, "xa" + b, BasicComponents::XOR);
            c.add({x, carry}, {s}, "xs" + b, BasicComponents::XOR);
            c.add({a, bb}, {t1}, "an" + b, BasicComponents::AND);
            c.add({x, carry}, {t2}, "ac" + b, BasicComponents::AND);
            c.add({t1, t2}, {co}, "or" + b, BasicComponents::OR);
            carry = co;
        }
    };

    Circuit serial("serial");
    Circuit parallel("parallel");
    serial.set_parallel(false);
    parallel.set_parallel(true, 64);
    build(serial);
    build(parallel);

    // a = all ones, b = 1: the carry ripples through every bit
    for (Circuit* c : {&serial, &parallel})
    {
        for (int i = 0; i < BITS; ++i)
            c->input("a" + std::to_string(i))->set(State::ON);
        c->input("b0")->set(State::ON);
        REQUIRE(c->settle(4 * BITS));
    }

    for (int i = 0; i < BITS; ++i)
    {
        const std::string b = std::to_string(i);
        INFO("bit " << i);
        REQUIRE(serial.net("s" + b)->state() == State::OFF);
        REQUIRE(parallel.net("s" + b)->state() == State::OFF);
    }
    CHECK(serial.net("c" + std::to_string(BITS - 1))->state() == State::ON);
    CHECK(parallel.net("c" + std::to_string(BITS - 1))->state() == State::ON);
    CHECK(serial.evaluations() == parallel.evaluations());
}

TEST_CASE("test_parallel_circuits_on_many_threads")
{
    // Several circuits simulated at once from different threads share the
    // pool; whoever finds it busy runs serially, and all must agree
    const RandomDesign design(7, 32, 2500);

    Circuit reference("reference");
    reference.set_parallel(false);
    const std::vector<Net*> rn = design.build(reference);
    reference.input("s0")->set(State::ON);
    reference.settle(200);

    std::vector<std::unique_ptr<Circuit>> circuits;
    std::vector<std::vector<Net*>> nets;
    for (int i = 0; i < 4; ++i)
    {
        circuits.push_back(std::make_unique<Circuit>("c" + std::to_string(i)));
        circuits.back()->set_parallel(true, 1);
        nets.push_back(design.build(*circuits.back()));
    }

    std::vector<std::thread> threads;
    threads.reserve(circuits.size());
    for (auto& c : circuits)
        threads.emplace_back([&c] {
            c->input("s0")->set(State::ON);
            c->settle(200);
        });
    for (std::thread& t : threads)
        t.join();

    for (std::size_t i = 0; i < circuits.size(); ++i)
    {
        INFO("circuit " << i);
        CHECK(circuits[i]->time() == reference.time());
        check_same(rn, nets[i]);
    }
}
