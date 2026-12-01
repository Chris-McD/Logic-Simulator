/****************************************************************************
 *
 * @file subcircuit.h
 * @date 2026-11-25
 *
 * @details
 * Plain-data subcircuit definitions, extraction and instantiation. This
 * header is header-only and Qt free: a definition is a value that can be
 * cloned into any number of independent live circuits. Every call to
 * instantiate() creates fresh nets and gates, so no two instances share
 * simulation state. Named member functions replace the old free-function
 * and lambda-based implementation; legacy spellings remain as wrappers.
 *
 ****************************************************************************/
#pragma once

#include <algorithm>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "circuit.h"

/****************************************************************************
 * @brief A stored definition value that is also its own const accessor
 * @details Existing consumers read and write definition fields directly
 *          (def.name, def.inputs); the Subcircuit API exposes the same values
 *          as name(), inputs() and so on. Deriving from the stored type keeps
 *          both spellings valid with a single copy of the data.
 ****************************************************************************/
template <typename T> class ValueField : public T
{
public:
    using T::T;
    using T::operator=;

    /************************************************************************
     * @brief Returns the stored value
     ************************************************************************/
    const T& operator()() const { return *this; }
};

/****************************************************************************
 * @brief A subcircuit definition and all operations on it
 * @details
 * Holds only values: ports, internal gate descriptions and their wires.
 * extract() builds one from a selection, instantiate() builds a fresh live
 * circuit from it, and clone() copies it without sharing storage.
 ****************************************************************************/
class Subcircuit
{
public:
    /************************************************************************
     * @brief One selected component and its position in the drawn circuit
     ************************************************************************/
    struct SelectedComponent
    {
        Component* component = nullptr; ///< Component being selected
        double x = 0, y = 0;            ///< Position used to order pins
    };

    /************************************************************************
     * @brief One port of a subcircuit definition
     ************************************************************************/
    struct Pin
    {
        std::string label;    ///< Label copied from the switch or LED
        double x = 0, y = 20; ///< Position copied from that component
    };

    /************************************************************************
     * @brief One internal gate of a subcircuit definition
     ************************************************************************/
    struct ComponentDef
    {
        BasicComponents kind = BasicComponents::BUFFER; ///< Gate type
        std::string label;        ///< Label copied from the source gate
        double x = 0, y = 0;      ///< Position of the source gate
        State state = State::OFF; ///< Starting state of the source gate
    };

    /************************************************************************
     * @brief One end of a wire inside a definition
     * @details
     * If isSubPin is false, component indexes components and pin is an index
     * into that gate's inputs() or outputs(), chosen by isOutput. If isSubPin
     * is true, component indexes inputs (isOutput false) or outputs (isOutput
     * true) and pin is unused.
     ************************************************************************/
    struct Endpoint
    {
        int component = -1;    ///< Gate index, or port index when isSubPin
        int pin = 0;           ///< Pin index within that gate
        bool isSubPin = false; ///< True when the endpoint is a subcircuit port
        bool isOutput = false; ///< Output side (driver) rather than input side
    };

    /************************************************************************
     * @brief A connection between a driver endpoint and a load endpoint
     ************************************************************************/
    struct Wire
    {
        Endpoint from, to;
    };

    /************************************************************************
     * @brief A wire that crossed the selection boundary
     * @details outside is the component left in the parent circuit,
     * outsidePin its pin on that net, and subPinIndex/side identify the new
     * port to attach.
     ************************************************************************/
    struct BoundaryWire
    {
        Component* outside = nullptr; ///< Component remaining outside the block
        int outsidePin = 0;           ///< Its input/output pin on the net
        int subPinIndex = 0;          ///< Port index to reconnect to
        bool isOutput = false;        ///< True for an output port
    };

    /************************************************************************
     * @brief Result of extracting a definition from a selection
     ************************************************************************/
    struct Extraction;

    ValueField<std::string> name;                 ///< Name of the definition
    ValueField<std::vector<Pin>> inputs, outputs; ///< Ordered ports
    ValueField<std::vector<ComponentDef>> components; ///< Internal gates
    ValueField<std::vector<Wire>> wires; ///< Internal and port-to-gate links

    /************************************************************************
     * @brief Extracts a definition and its boundary wires from a selection
     * @param[in] selected Components with their drawn positions
     * @param[in] name Name of the new definition
     * @return The definition plus the wires crossing its boundary
     * @details
     * Selected switches become input pins and selected LEDs become output
     * pins, each sorted ascending by (y, then x) with ties kept in creation
     * order. Other selected components become internal gates. Nets touching
     * the selection turn into Wires; nets that also touch unselected
     * components produce BoundaryWires so the caller can reconnect them.
     ************************************************************************/
    static Extraction extract(std::vector<SelectedComponent> selected,
                              std::string name);

    /************************************************************************
     * @brief Builds a fresh instance of this definition inside target
     * @param[in] inNets Nets supplied as the input ports
     * @param[in] outNets Nets supplied as the output ports
     * @param[in,out] target Circuit that owns the new nets and gates
     * @details
     * Wire ends that share a net are grouped together. Each group becomes one
     * port net when it touches a port, otherwise a fresh internal net made
     * with target.add_net(). Gates are then created with target.add(), so
     * every instance owns its own nets and gates.
     ************************************************************************/
    void instantiate(std::vector<Component*> inNets,
                     std::vector<Component*> outNets, Circuit& target) const;

    /************************************************************************
     * @brief Deep-copies this definition
     * @return An independent definition sharing no storage with this one
     ************************************************************************/
    Subcircuit clone() const { return *this; }
private:
    /************************************************************************
     * @brief Comparable identity of an endpoint, for grouping wire ends
     ************************************************************************/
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

    /************************************************************************
     * @brief Disjoint sets used to merge wire ends into one net
     ************************************************************************/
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
    };

    /************************************************************************
     * @brief Interns wire ends and groups those joined by wires
     ************************************************************************/
    class NodeBuilder
    {
    public:
        int intern(const Endpoint& e)
        {
            EndpointKey key = keyOf(e);
            auto it = p_index_.find(key);
            if (it != p_index_.end())
                return it->second;
            int i = p_sets_.add();
            p_index_.emplace(key, i);
            p_nodes_.push_back(e);
            return i;
        }
        void join(const Endpoint& from, const Endpoint& to)
        {
            p_sets_.unite(intern(from), intern(to));
        }
        std::map<int, std::vector<Endpoint>> groups()
        {
            std::map<int, std::vector<Endpoint>> result;
            for (int i = 0; i < static_cast<int>(p_nodes_.size()); ++i)
                result[p_sets_.find(i)].push_back(p_nodes_[i]);
            return result;
        }
    private:
        UnionFind p_sets_;
        std::vector<Endpoint> p_nodes_;
        std::map<EndpointKey, int> p_index_;
    };

    static bool byPosition(const SelectedComponent& a,
                           const SelectedComponent& b);
    static int pinOf(const std::vector<Component*>& pins, Component* net);
    static std::pair<int, int> pinCounts(BasicComponents kind);
    static EndpointKey keyOf(const Endpoint& e);
    static Endpoint endpointFor(Component* c, Net* net, bool driver,
                                const std::map<Component*, int>& inIndex,
                                const std::map<Component*, int>& outIndex,
                                const std::map<Component*, int>& compIndex);
    static void collectNet(Component* p, std::vector<Net*>& nets,
                           std::set<Net*>& seen);
    static void captureBoundary(Extraction& result, Component* outside,
                                Net* net, bool driver, bool outputSide,
                                int subPinIndex);
};

/****************************************************************************
 * @brief One-line compatibility type for existing consumers
 * @details Subcircuit is the implementation. A derived type is used instead
 *          of an alias because consumers forward-declare it as a struct.
 ****************************************************************************/
struct SubcircuitDef : Subcircuit
{
};

/****************************************************************************
 * @brief Result of extracting a definition from a selection
 ****************************************************************************/
struct Subcircuit::Extraction
{
    SubcircuitDef def; ///< Definition produced by extract()
    ValueField<std::vector<BoundaryWire>> boundary; ///< Cross-boundary wires
};

/****************************************************************************
 * @brief Orders selected pins ascending by y, then x
 ****************************************************************************/
inline bool Subcircuit::byPosition(const SelectedComponent& a,
                                   const SelectedComponent& b)
{
    if (a.y != b.y)
        return a.y < b.y;
    return a.x < b.x;
}

/****************************************************************************
 * @brief Finds where a net attaches in a component's pin vector
 ****************************************************************************/
inline int Subcircuit::pinOf(const std::vector<Component*>& pins,
                             Component* net)
{
    for (int i = 0; i < static_cast<int>(pins.size()); ++i)
        if (pins[i] == net)
            return i;
    return 0;
}

/****************************************************************************
 * @brief Default input/output pin counts for a gate kind
 ****************************************************************************/
inline std::pair<int, int> Subcircuit::pinCounts(BasicComponents kind)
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
 * @brief Builds the comparable identity of a wire end
 ****************************************************************************/
inline Subcircuit::EndpointKey Subcircuit::keyOf(const Endpoint& e)
{
    return EndpointKey {e.isSubPin, e.component, e.isSubPin ? 0 : e.pin,
                        e.isOutput};
}

/****************************************************************************
 * @brief Finds the definition endpoint attached to a component pin
 ****************************************************************************/
inline Subcircuit::Endpoint Subcircuit::endpointFor(
    Component* c, Net* net, bool driver,
    const std::map<Component*, int>& inIndex,
    const std::map<Component*, int>& outIndex,
    const std::map<Component*, int>& compIndex)
{
    if (driver)
    {
        auto it = inIndex.find(c);
        if (it != inIndex.end())
            return Endpoint {it->second, 0, true, false};
        auto jt = compIndex.find(c);
        if (jt != compIndex.end())
            return Endpoint {jt->second, pinOf(c->outputs(), net), false, true};
    }
    else
    {
        auto it = outIndex.find(c);
        if (it != outIndex.end())
            return Endpoint {it->second, 0, true, true};
        auto jt = compIndex.find(c);
        if (jt != compIndex.end())
            return Endpoint {jt->second, pinOf(c->inputs(), net), false, false};
    }
    return Endpoint {}; // belongs to an unselected component
}

/****************************************************************************
 * @brief Adds a net discovered on a selected component pin
 ****************************************************************************/
inline void Subcircuit::collectNet(Component* p, std::vector<Net*>& nets,
                                   std::set<Net*>& seen)
{
    Net* n = dynamic_cast<Net*>(p);
    if (n && seen.insert(n).second)
        nets.push_back(n);
}

/****************************************************************************
 * @brief Records a wire crossing the selection boundary
 ****************************************************************************/
inline void Subcircuit::captureBoundary(Extraction& result, Component* outside,
                                        Net* net, bool driver, bool outputSide,
                                        int subPinIndex)
{
    BoundaryWire bw;
    bw.outside = outside;
    bw.outsidePin =
        driver ? pinOf(outside->outputs(), net) : pinOf(outside->inputs(), net);
    bw.subPinIndex = subPinIndex;
    bw.isOutput = outputSide;
    result.boundary.push_back(bw);
}

/****************************************************************************
 * @brief Extracts a definition from a selection
 ****************************************************************************/
inline Subcircuit::Extraction Subcircuit::extract(
    std::vector<SelectedComponent> selected, std::string name)
{
    Extraction result;
    Subcircuit& def = result.def;
    def.name = std::move(name);

    // Gather pins in creation order, then sort them (stably) by (y, x).
    std::vector<SelectedComponent> inCands, outCands;
    for (const SelectedComponent& sc : selected)
    {
        BasicComponent* bc = dynamic_cast<BasicComponent*>(sc.component);
        if (!bc)
            continue;
        if (bc->kind() == BasicComponents::SWITCH)
            inCands.push_back(sc);
        else if (bc->kind() == BasicComponents::LED)
            outCands.push_back(sc);
    }
    std::stable_sort(inCands.begin(), inCands.end(), byPosition);
    std::stable_sort(outCands.begin(), outCands.end(), byPosition);

    for (const SelectedComponent& c : inCands)
    {
        BasicComponent* bc = dynamic_cast<BasicComponent*>(c.component);
        def.inputs.push_back(Pin {bc->label(), c.x, c.y});
    }
    for (const SelectedComponent& c : outCands)
    {
        BasicComponent* bc = dynamic_cast<BasicComponent*>(c.component);
        def.outputs.push_back(Pin {bc->label(), c.x, c.y});
    }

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
        ComponentDef sub;
        sub.kind = bc->kind();
        sub.label = bc->label();
        sub.x = sc.x;
        sub.y = sc.y;
        sub.state = bc->state();
        compIndex[bc] = static_cast<int>(def.components.size());
        def.components.push_back(sub);
    }

    // Nets are discovered from the pins of the selected components.
    std::vector<Net*> nets;
    std::set<Net*> seenNet;
    for (const SelectedComponent& sc : selected)
    {
        if (!sc.component)
            continue;
        for (Component* p : sc.component->inputs())
            collectNet(p, nets, seenNet);
        for (Component* p : sc.component->outputs())
            collectNet(p, nets, seenNet);
    }

    for (Net* n : nets)
    {
        std::vector<Endpoint> drivers, loads;
        for (Component* d : n->inputs())
        {
            Endpoint e = endpointFor(d, n, true, inIndex, outIndex, compIndex);
            if (e.component >= 0)
                drivers.push_back(e);
        }
        for (Component* l : n->outputs())
        {
            Endpoint e = endpointFor(l, n, false, inIndex, outIndex, compIndex);
            if (e.component >= 0)
                loads.push_back(e);
        }
        for (const Endpoint& d : drivers)
            for (const Endpoint& l : loads)
                def.wires.push_back(Wire {d, l});

        int inSub = -1, outSub = -1;
        for (const Endpoint& e : drivers)
            if (e.isSubPin && !e.isOutput)
                inSub = e.component;
        for (const Endpoint& e : loads)
            if (e.isSubPin && e.isOutput)
                outSub = e.component;

        for (Component* d : n->inputs())
            if (!isSelected.count(d))
            {
                if (inSub >= 0)
                    captureBoundary(result, d, n, true, false, inSub);
                else if (outSub >= 0)
                    captureBoundary(result, d, n, true, true, outSub);
            }
        for (Component* l : n->outputs())
            if (!isSelected.count(l))
            {
                if (inSub >= 0)
                    captureBoundary(result, l, n, false, false, inSub);
                else if (outSub >= 0)
                    captureBoundary(result, l, n, false, true, outSub);
            }
    }

    return result;
}

/****************************************************************************
 * @brief Builds a fresh instance of this definition inside target
 ****************************************************************************/
inline void Subcircuit::instantiate(std::vector<Component*> inNets,
                                    std::vector<Component*> outNets,
                                    Circuit& target) const
{
    const Subcircuit def = clone();

    NodeBuilder nodes;
    for (const Wire& w : def.wires)
        nodes.join(w.from, w.to);
    const std::map<int, std::vector<Endpoint>> groups = nodes.groups();

    std::vector<int> nIn(def.components.size()), nOut(def.components.size());
    for (int j = 0; j < static_cast<int>(def.components.size()); ++j)
    {
        auto counts = pinCounts(def.components[j].kind);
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
            auto& portNets = e.isOutput ? outs[e.component] : ins[e.component];
            if (e.pin >= 0 && e.pin < static_cast<int>(portNets.size()))
                portNets[e.pin] = net;
        }
    }

    for (int j = 0; j < static_cast<int>(def.components.size()); ++j)
    {
        const ComponentDef& s = def.components[j];
        target.add(ins[j], outs[j], s.label, s.kind, s.state);
    }
}

/*==========================================================================*
 *                     COMPATIBILITY NAMES AND WRAPPERS                      *
 *==========================================================================*/

using SelectedComponent = Subcircuit::SelectedComponent;
using SubPin = Subcircuit::Pin;
using SubComponent = Subcircuit::ComponentDef;
using Endpoint = Subcircuit::Endpoint;
using SubWire = Subcircuit::Wire;
using BoundaryWire = Subcircuit::BoundaryWire;
using Extraction = Subcircuit::Extraction;

/****************************************************************************
 * @brief Extracts a definition (compatibility wrapper)
 ****************************************************************************/
inline Extraction extract_definition(std::vector<SelectedComponent> selected,
                                     std::string name)
{
    return Subcircuit::extract(std::move(selected), std::move(name));
}

/****************************************************************************
 * @brief Deep-copies a definition (compatibility wrapper)
 ****************************************************************************/
inline SubcircuitDef clone_definition(const SubcircuitDef& def)
{
    return SubcircuitDef {def.clone()};
}

/****************************************************************************
 * @brief Instantiates a definition (compatibility wrapper)
 ****************************************************************************/
inline void instantiate(const SubcircuitDef& definition,
                        std::vector<Component*> inNets,
                        std::vector<Component*> outNets, Circuit& target)
{
    definition.instantiate(std::move(inNets), std::move(outNets), target);
}
