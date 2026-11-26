/****************************************************************************
 *
 * @file subcircuit.h
 * @date 2026-11-25
 *
 * @details
 * Plain-data subcircuit definitions, extraction and instantiation. This
 * header is header-only and Qt free: a definition is just a bundle of values
 * that can be cloned into any number of independent live circuits. Every
 * call to instantiate() creates fresh nets and gates, so no two instances
 * share simulation state.
 *
 ****************************************************************************/
#pragma once

#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "circuit.h"

/****************************************************************************
 * @brief One selected component and its position in the drawn circuit
 ****************************************************************************/
struct SelectedComponent
{
    Component* component = nullptr; ///< Component being selected
    double x = 0, y = 0;            ///< Position used to order pins
};

/****************************************************************************
 * @brief One port of a subcircuit definition
 ****************************************************************************/
struct SubPin
{
    std::string label;    ///< Label copied from the switch or LED
    double x = 0, y = 20; ///< Position copied from that component
};

/****************************************************************************
 * @brief One internal gate of a subcircuit definition
 ****************************************************************************/
struct SubComponent
{
    BasicComponents kind = BasicComponents::BUFFER; ///< Gate type
    std::string label;        ///< Label copied from the source gate
    double x = 0, y = 0;      ///< Position of the source gate
    State state = State::OFF; ///< Starting state of the source gate
};

/****************************************************************************
 * @brief One end of a wire inside a definition
 * @details
 * If isSubPin is false, component indexes def.components and pin is an index
 * into that gate's inputs() or outputs(), chosen by isOutput. If isSubPin is
 * true, component indexes def.inputs (isOutput false) or def.outputs (isOutput
 * true) and pin is unused.
 ****************************************************************************/
struct Endpoint
{
    int component = -1;    ///< Gate index, or port index when isSubPin
    int pin = 0;           ///< Pin index within that gate
    bool isSubPin = false; ///< True when the endpoint is a subcircuit port
    bool isOutput = false; ///< Output side (driver) rather than input side
};

/****************************************************************************
 * @brief A connection between a driver endpoint and a load endpoint
 ****************************************************************************/
struct SubWire
{
    Endpoint from, to;
};

/****************************************************************************
 * @brief Definition of a subcircuit, free of any live Component pointer
 ****************************************************************************/
struct SubcircuitDef
{
    std::string name;
    std::vector<SubPin> inputs, outputs;  ///< Ordered input and output ports
    std::vector<SubComponent> components; ///< Gates, excluding switch/LED pins
    std::vector<SubWire> wires;           ///< Internal and port-to-gate links
};

/****************************************************************************
 * @brief A wire that crossed the selection boundary
 * @details outside is the component left in the parent circuit, outsidePin
 * its pin on that net, and subPinIndex/side identify the new port to attach.
 ****************************************************************************/
struct BoundaryWire
{
    Component* outside = nullptr; ///< Component remaining outside the block
    int outsidePin = 0;           ///< Its input/output pin on the net
    int subPinIndex = 0;          ///< Port index to reconnect to
    bool isOutput = false;        ///< True for an output port, false for input
};

/****************************************************************************
 * @brief Result of extracting a definition from a selection
 ****************************************************************************/
struct Extraction
{
    SubcircuitDef def;
    std::vector<BoundaryWire> boundary;
};

namespace subcircuit_detail
{

/****************************************************************************
 * @brief Finds where net attaches in a component's pin vector
 ****************************************************************************/
inline int pin_of(const std::vector<Component*>& pins, Component* net)
{
    for (int i = 0; i < static_cast<int>(pins.size()); ++i)
        if (pins[i] == net)
            return i;
    return 0;
}

/****************************************************************************
 * @brief Default input/output pin counts for a gate kind
 ****************************************************************************/
inline std::pair<int, int> pin_counts(BasicComponents kind)
{
    switch (kind)
    {
    case BasicComponents::QTCIRCUIT:           return {0, 0};
    case BasicComponents::LED:                 return {1, 0};
    case BasicComponents::SWITCH:              return {0, 1};
    case BasicComponents::NOT:
    case BasicComponents::BUFFER:              return {1, 1};
    case BasicComponents::CONTROLLED_BUFFER:
    case BasicComponents::CONTROLLED_INVERTER: return {2, 1};
    default:                                   return {2, 1};
    }
}

/****************************************************************************
 * @brief Comparable identity of an endpoint, for grouping wire ends into nets
 ****************************************************************************/
struct EndpointKey
{
    bool isSubPin;
    int component;
    int pin;
    bool isOutput;

    bool operator<(const EndpointKey& o) const
    {
        if (isSubPin != o.isSubPin)
            return isSubPin < o.isSubPin;
        if (component != o.component)
            return component < o.component;
        if (pin != o.pin)
            return pin < o.pin;
        return isOutput < o.isOutput;
    }
};

inline EndpointKey key_of(const Endpoint& e)
{
    return EndpointKey {e.isSubPin, e.component, e.isSubPin ? 0 : e.pin,
                        e.isOutput};
}

} // namespace subcircuit_detail

/****************************************************************************
 * @brief Deep-copies a definition
 * @return An independent definition that shares no storage with def
 * @details A definition holds only values, so copying its vectors detaches it
 * completely. instantiate() works from a clone, which is what keeps separate
 * instances from ever sharing nets or gates.
 ****************************************************************************/
inline SubcircuitDef clone_definition(const SubcircuitDef& def)
{
    return def;
}

/****************************************************************************
 * @brief Extracts a definition and its boundary wires from a selection
 * @param[in] selected Components with their drawn positions
 * @param[in] name Name of the new definition
 * @return The definition plus the wires crossing its boundary
 * @details
 * Selected switches become input pins and selected LEDs become output pins,
 * each sorted ascending by (y, then x) with ties kept in creation order.
 * Other selected BasicComponents become internal gates. Nets touching the
 * selection turn into SubWires; nets that also touch unselected components
 * produce BoundaryWires so the caller can reconnect them.
 ****************************************************************************/
inline Extraction extract_definition(std::vector<SelectedComponent> selected,
                                     std::string name)
{
    Extraction result;
    SubcircuitDef& def = result.def;
    def.name = std::move(name);

    struct PinCandidate
    {
        BasicComponent* component;
        double x, y;
    };
    auto by_position = [](const PinCandidate& a, const PinCandidate& b) {
        if (a.y != b.y)
            return a.y < b.y;
        return a.x < b.x;
    };

    // Gather pins in creation order, then sort them (stably) by (y, x).
    std::vector<PinCandidate> inCands, outCands;
    for (const SelectedComponent& sc : selected)
    {
        BasicComponent* bc = dynamic_cast<BasicComponent*>(sc.component);
        if (!bc)
            continue;
        if (bc->kind() == BasicComponents::SWITCH)
            inCands.push_back(PinCandidate {bc, sc.x, sc.y});
        else if (bc->kind() == BasicComponents::LED)
            outCands.push_back(PinCandidate {bc, sc.x, sc.y});
    }
    std::stable_sort(inCands.begin(), inCands.end(), by_position);
    std::stable_sort(outCands.begin(), outCands.end(), by_position);

    for (const PinCandidate& c : inCands)
        def.inputs.push_back(SubPin {c.component->label(), c.x, c.y});
    for (const PinCandidate& c : outCands)
        def.outputs.push_back(SubPin {c.component->label(), c.x, c.y});

    std::map<Component*, int> inIndex, outIndex, compIndex;
    for (int i = 0; i < static_cast<int>(inCands.size()); ++i)
        inIndex[inCands[i].component] = i;
    for (int i = 0; i < static_cast<int>(outCands.size()); ++i)
        outIndex[outCands[i].component] = i;

    std::map<Component*, bool> isSelected;
    for (const SelectedComponent& sc : selected)
        isSelected[sc.component] = true;

    for (const SelectedComponent& sc : selected)
    {
        BasicComponent* bc = dynamic_cast<BasicComponent*>(sc.component);
        if (!bc || bc->kind() == BasicComponents::SWITCH ||
            bc->kind() == BasicComponents::LED)
            continue;
        SubComponent sub;
        sub.kind = bc->kind();
        sub.label = bc->label();
        sub.x = sc.x;
        sub.y = sc.y;
        sub.state = bc->state();
        compIndex[bc] = static_cast<int>(def.components.size());
        def.components.push_back(sub);
    }

    // Turn an attached component into an endpoint on the given net.
    auto endpoint_for = [&](Component* c, Net* n, bool driver) -> Endpoint {
        if (driver)
        {
            auto it = inIndex.find(c);
            if (it != inIndex.end())
                return Endpoint {it->second, 0, true, false};
            auto jt = compIndex.find(c);
            if (jt != compIndex.end())
                return Endpoint {jt->second,
                                 subcircuit_detail::pin_of(c->outputs(), n),
                                 false, true};
        }
        else
        {
            auto it = outIndex.find(c);
            if (it != outIndex.end())
                return Endpoint {it->second, 0, true, true};
            auto jt = compIndex.find(c);
            if (jt != compIndex.end())
                return Endpoint {jt->second,
                                 subcircuit_detail::pin_of(c->inputs(), n),
                                 false, false};
        }
        return Endpoint {}; // belongs to an unselected component
    };

    // Nets are discovered from the pins of the selected components.
    std::vector<Net*> nets;
    std::map<Net*, bool> seenNet;
    auto collect = [&](Component* p) {
        Net* n = dynamic_cast<Net*>(p);
        if (n && !seenNet.count(n))
        {
            seenNet[n] = true;
            nets.push_back(n);
        }
    };
    for (const SelectedComponent& sc : selected)
    {
        if (!sc.component)
            continue;
        for (Component* p : sc.component->inputs())
            collect(p);
        for (Component* p : sc.component->outputs())
            collect(p);
    }

    for (Net* n : nets)
    {
        std::vector<Endpoint> drivers, loads;
        for (Component* d : n->inputs())
        {
            Endpoint e = endpoint_for(d, n, true);
            if (e.component >= 0)
                drivers.push_back(e);
        }
        for (Component* l : n->outputs())
        {
            Endpoint e = endpoint_for(l, n, false);
            if (e.component >= 0)
                loads.push_back(e);
        }
        for (const Endpoint& d : drivers)
            for (const Endpoint& l : loads)
                def.wires.push_back(SubWire {d, l});

        int inSub = -1, outSub = -1;
        for (const Endpoint& e : drivers)
            if (e.isSubPin && !e.isOutput)
                inSub = e.component;
        for (const Endpoint& e : loads)
            if (e.isSubPin && e.isOutput)
                outSub = e.component;

        auto boundary = [&](Component* outside, bool driver, bool outputSide) {
            BoundaryWire bw;
            bw.outside = outside;
            bw.outsidePin =
                driver ? subcircuit_detail::pin_of(outside->outputs(), n)
                       : subcircuit_detail::pin_of(outside->inputs(), n);
            bw.subPinIndex = outputSide ? outSub : inSub;
            bw.isOutput = outputSide;
            result.boundary.push_back(bw);
        };
        for (Component* d : n->inputs())
            if (!isSelected.count(d))
            {
                if (inSub >= 0)
                    boundary(d, true, false);
                else if (outSub >= 0)
                    boundary(d, true, true);
            }
        for (Component* l : n->outputs())
            if (!isSelected.count(l))
            {
                if (inSub >= 0)
                    boundary(l, false, false);
                else if (outSub >= 0)
                    boundary(l, false, true);
            }
    }

    return result;
}

/****************************************************************************
 * @brief Builds a fresh instance of a definition inside target
 * @param[in] def Definition to instantiate (cloned internally)
 * @param[in] inNets Nets supplied as the input ports
 * @param[in] outNets Nets supplied as the output ports
 * @param[in,out] target Circuit that owns the new nets and gates
 * @details
 * Wire ends that share a net are grouped together. Each group becomes one
 * port net when it touches a port, otherwise a fresh internal net made with
 * target.add_net(). Gates are then created with target.add() using those
 * nets, so every instance owns its own nets and gates.
 ****************************************************************************/
inline void instantiate(const SubcircuitDef& definition,
                        std::vector<Component*> inNets,
                        std::vector<Component*> outNets, Circuit& target)
{
    const SubcircuitDef def = clone_definition(definition);

    struct UnionFind
    {
        std::vector<int> parent;
        int add()
        {
            parent.push_back(static_cast<int>(parent.size()));
            return static_cast<int>(parent.size()) - 1;
        }
        int find(int x)
        {
            while (parent[x] != x)
            {
                parent[x] = parent[parent[x]];
                x = parent[x];
            }
            return x;
        }
        void unite(int a, int b)
        {
            a = find(a);
            b = find(b);
            if (a != b)
                parent[b] = a;
        }
    } uf;

    std::vector<Endpoint> nodes;
    std::map<subcircuit_detail::EndpointKey, int> nodeIndex;
    auto node = [&](const Endpoint& e) -> int {
        subcircuit_detail::EndpointKey key = subcircuit_detail::key_of(e);
        auto it = nodeIndex.find(key);
        if (it != nodeIndex.end())
            return it->second;
        int index = uf.add();
        nodeIndex.emplace(key, index);
        nodes.push_back(e);
        return index;
    };
    for (const SubWire& w : def.wires)
        uf.unite(node(w.from), node(w.to));

    std::map<int, std::vector<Endpoint>> groups;
    for (int i = 0; i < static_cast<int>(nodes.size()); ++i)
        groups[uf.find(i)].push_back(nodes[i]);

    std::vector<int> nIn(def.components.size()), nOut(def.components.size());
    for (int j = 0; j < static_cast<int>(def.components.size()); ++j)
    {
        auto counts = subcircuit_detail::pin_counts(def.components[j].kind);
        nIn[j] = counts.first;
        nOut[j] = counts.second;
    }
    for (const auto& group : groups)
        for (const Endpoint& e : group.second)
        {
            if (e.isSubPin || e.component < 0 ||
                e.component >= static_cast<int>(def.components.size()))
                continue;
            if (e.isOutput)
                nOut[e.component] = std::max(nOut[e.component], e.pin + 1);
            else
                nIn[e.component] = std::max(nIn[e.component], e.pin + 1);
        }

    // A serial keeps internal net labels unique across calls on one target.
    static std::size_t serial = 0;
    const std::string prefix = "sub" + std::to_string(serial++) + "_";

    std::vector<std::vector<Component*>> ins(def.components.size());
    std::vector<std::vector<Component*>> outs(def.components.size());
    for (int j = 0; j < static_cast<int>(def.components.size()); ++j)
    {
        for (int k = 0; k < nIn[j]; ++k)
            ins[j].push_back(target.add_net(prefix + "c" + std::to_string(j) +
                                            "i" + std::to_string(k)));
        for (int k = 0; k < nOut[j]; ++k)
            outs[j].push_back(target.add_net(prefix + "c" + std::to_string(j) +
                                             "o" + std::to_string(k)));
    }

    int anonymous = 0;
    for (const auto& group : groups)
    {
        const std::vector<Endpoint>& ends = group.second;
        int inSub = -1, outSub = -1;
        for (const Endpoint& e : ends)
        {
            if (!e.isSubPin)
                continue;
            if (e.isOutput)
                outSub = e.component;
            else
                inSub = e.component;
        }

        Component* net = nullptr;
        if (inSub >= 0 && inSub < static_cast<int>(inNets.size()))
            net = inNets[inSub];
        else if (outSub >= 0 && outSub < static_cast<int>(outNets.size()))
            net = outNets[outSub];
        else
            net = target.add_net(prefix + "n" + std::to_string(anonymous++));

        // A port-to-port wire becomes a buffer between the two port nets.
        if (inSub >= 0 && inSub < static_cast<int>(inNets.size()) &&
            outSub >= 0 && outSub < static_cast<int>(outNets.size()))
            target.add({inNets[inSub]}, {outNets[outSub]},
                       prefix + "pass" + std::to_string(anonymous++),
                       BasicComponents::BUFFER);

        for (const Endpoint& e : ends)
        {
            if (e.isSubPin || e.component < 0 ||
                e.component >= static_cast<int>(def.components.size()))
                continue;
            auto& slots = e.isOutput ? outs[e.component] : ins[e.component];
            if (e.pin >= 0 && e.pin < static_cast<int>(slots.size()))
                slots[e.pin] = net;
        }
    }

    for (int j = 0; j < static_cast<int>(def.components.size()); ++j)
    {
        const SubComponent& s = def.components[j];
        target.add(ins[j], outs[j], s.label, s.kind, s.state);
    }
}
