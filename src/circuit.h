// ----------------------------
//
//  Author : Brysen Landis
//
//  File : circuit.h
//
//  Circuits own every net and component, and runs the simulation.
//
// ----------------------------

#pragma once

#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "utils.h"
#include "component.h"
#include "net.h"
#include "gate.h"
#include "pin.h"


class Circuit
{
  public:
    // -----------------------------------------------------------------
    //  unique_ptr, not Net by value.
    //
    //  A vector<Net> reallocates when it grows, which silently
    //  invalidates every Net* already handed out to a gate. The heap
    //  objects stay put no matter how the vector moves around.
    // -----------------------------------------------------------------
    Net* add_net(std::string name)
    {
        nets_.push_back(std::make_unique<Net>(std::move(name)));
        return nets_.back().get();
    }

    // Build any component in place and keep ownership.
    //   circuit.add<AndGate>("u1", std::vector<Net*>{a, b},
    //                              std::vector<Net*>{y});
    template <typename T, typename... Args>
    T* add(Args&&... args)
    {
        auto owned = std::make_unique<T>(std::forward<Args>(args)...);
        T*   raw   = owned.get();
        components_.push_back(std::move(owned));
        return raw;
    }

    // -----------------------------------------------------------------
    //  Run until the circuit settles.
    //
    //  There is no correct single order to evaluate a circuit with
    //  feedback in it, since a latch feeds its own output back into its
    //  input. So instead of sorting, keep sweeping until a whole pass
    //  changes nothing. A ring of three inverters never settles, which
    //  is why the pass count is capped. That is a real oscillator, not
    //  a bug in the loop.
    //
    //  Returns false if it never converged.
    // -----------------------------------------------------------------
    bool simulate(int max_passes = 1000)
    {
        for (int pass = 0; pass < max_passes; ++pass)
        {
            for (auto& n : nets_) n->begin_pass();

            for (auto& c : components_) c->evaluate();

            bool changed = false;
            for (auto& n : nets_)
                changed |= n->commit();   // |= does not short circuit,
                                          // every net must still commit
            if (!changed) return true;
        }
        return false;
    }

    void reset()
    {
        for (auto& n : nets_) n->reset_state();
    }

    // Nets where two drivers disagreed on the final pass.
    std::vector<Net*> conflicts() const
    {
        std::vector<Net*> bad;
        for (auto& n : nets_)
            if (n->conflict()) bad.push_back(n.get());
        return bad;
    }

    void print_nets(std::ostream& os = std::cout) const
    {
        for (auto& n : nets_)
            os << "  " << n->get_name() << " = " << to_char(n->get_state()) << '\n';
    }

    void print_netlist(std::ostream& os = std::cout) const
    {
        for (auto& c : components_)
            os << "  " << c->type() << ' ' << c->get_name() << '\n';
    }

  private:
    std::vector<std::unique_ptr<Net>>       nets_;
    std::vector<std::unique_ptr<Component>> components_;
};
