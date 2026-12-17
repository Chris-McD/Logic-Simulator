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
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "core/circuit.h"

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
        int nested = -1;          ///< Index into nested, or -1 for a plain gate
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
    ValueField<std::vector<Subcircuit>> nested; ///< Embedded definitions

    /************************************************************************
     * @brief Looks up the definition embedded behind a selected component
     * @return The definition to embed, or nullptr to keep the component a
     *         plain gate
     ************************************************************************/
    using NestedProvider = std::function<const Subcircuit*(BasicComponent*)>;

    /************************************************************************
     * @brief Extracts a definition and its boundary wires from a selection
     * @param[in] selected Components with their drawn positions
     * @param[in] name Name of the new definition
     * @param[in] nested_provider Optional lookup of embedded definitions;
     *            when it returns a definition for a selected component, that
     *            component becomes an embedded instance instead of a stub
     * @return The definition plus the wires crossing its boundary
     * @details
     * Selected switches become input pins and selected LEDs become output
     * pins, each sorted ascending by (y, then x) with ties kept in creation
     * order. Other selected components become internal gates. Nets touching
     * the selection turn into Wires; nets that also touch unselected
     * components produce BoundaryWires so the caller can reconnect them.
     ************************************************************************/
    static Extraction extract(const std::vector<SelectedComponent>& selected,
                              std::string name,
                              const NestedProvider& nested_provider = nullptr);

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
    void instantiate(std::vector<Component*> in_nets,
                     std::vector<Component*> out_nets, Circuit& target) const;

    /************************************************************************
     * @brief Deep-copies this definition
     * @return An independent definition sharing no storage with this one
     ************************************************************************/
    [[nodiscard]] Subcircuit clone() const { return *this; }
private:
    /************************************************************************
     * @brief Deepest nesting chain instantiate() accepts
     ************************************************************************/
    static constexpr int K_MAX_NESTING_DEPTH = 32;

    /************************************************************************
     * @brief Builds a fresh instance at a given nesting depth
     * @details Same as the public instantiate(), plus a depth counter:
     * embedded definitions are instantiated recursively into the same
     * target, and a chain deeper than K_MAX_NESTING_DEPTH is rejected.
     ************************************************************************/
    void instantiate(std::vector<Component*> in_nets,
                     std::vector<Component*> out_nets, Circuit& target,
                     int depth) const;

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
                                const std::map<Component*, int>& in_index,
                                const std::map<Component*, int>& out_index,
                                const std::map<Component*, int>& comp_index);
    static void collectNet(Component* p, std::vector<Net*>& nets,
                           std::set<Net*>& seen);
    static void captureBoundary(Extraction& result, Component* outside,
                                Net* net, bool driver, bool output_side,
                                int sub_pin_index);
};

/****************************************************************************
 * @brief Name used by consumers for the definition type
 ****************************************************************************/
using SubcircuitDef = Subcircuit;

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
    case BasicComponents::CONTROLLED_INVERTER:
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
    const std::map<Component*, int>& in_index,
    const std::map<Component*, int>& out_index,
    const std::map<Component*, int>& comp_index)
{
    if (driver)
    {
        auto it = in_index.find(c);
        if (it != in_index.end())
            return Endpoint {it->second, 0, true, false};
        auto jt = comp_index.find(c);
        if (jt != comp_index.end())
            return Endpoint {jt->second, pinOf(c->outputs(), net), false, true};
    }
    else
    {
        auto it = out_index.find(c);
        if (it != out_index.end())
            return Endpoint {it->second, 0, true, true};
        auto jt = comp_index.find(c);
        if (jt != comp_index.end())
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
                                        Net* net, bool driver, bool output_side,
                                        int sub_pin_index)
{
    BoundaryWire bw;
    bw.outside = outside;
    bw.outsidePin =
        driver ? pinOf(outside->outputs(), net) : pinOf(outside->inputs(), net);
    bw.subPinIndex = sub_pin_index;
    bw.isOutput = output_side;
    result.boundary.push_back(bw);
}

/****************************************************************************
 * @brief Extracts a definition from a selection
 ****************************************************************************/
inline Subcircuit::Extraction Subcircuit::extract(
    const std::vector<SelectedComponent>& selected, std::string name,
    const Subcircuit::NestedProvider& nested_provider)
{
    Extraction result;
    Subcircuit& def = result.def;
    def.name = std::move(name);

    // Gather pins in creation order, then sort them (stably) by (y, x).
    std::vector<SelectedComponent> in_cands, out_cands;
    for (const SelectedComponent& sc : selected)
    {
        auto* bc = dynamic_cast<BasicComponent*>(sc.component);
        if (!bc)
            continue;
        if (bc->kind() == BasicComponents::SWITCH)
            in_cands.push_back(sc);
        else if (bc->kind() == BasicComponents::LED)
            out_cands.push_back(sc);
    }
    std::stable_sort(in_cands.begin(), in_cands.end(), byPosition);
    std::stable_sort(out_cands.begin(), out_cands.end(), byPosition);

    for (const SelectedComponent& c : in_cands)
    {
        auto* bc = dynamic_cast<BasicComponent*>(c.component);
        def.inputs.push_back(Pin {bc->label(), c.x, c.y});
    }
    for (const SelectedComponent& c : out_cands)
    {
        auto* bc = dynamic_cast<BasicComponent*>(c.component);
        def.outputs.push_back(Pin {bc->label(), c.x, c.y});
    }

    std::map<Component*, int> in_index, out_index, comp_index;
    for (int i = 0; i < static_cast<int>(in_cands.size()); ++i)
        in_index[in_cands[i].component] = i;
    for (int i = 0; i < static_cast<int>(out_cands.size()); ++i)
        out_index[out_cands[i].component] = i;

    std::map<Component*, bool> is_selected;
    for (const SelectedComponent& sc : selected)
        is_selected[sc.component] = true;

    for (const SelectedComponent& sc : selected)
    {
        auto* bc = dynamic_cast<BasicComponent*>(sc.component);
        if (!bc || bc->kind() == BasicComponents::SWITCH ||
            bc->kind() == BasicComponents::LED)
            continue;
        ComponentDef sub;
        sub.kind = bc->kind();
        sub.label = bc->label();
        sub.x = sc.x;
        sub.y = sc.y;
        sub.state = bc->state();
        if (nested_provider)
        {
            const Subcircuit* embedded = nested_provider(bc);
            if (embedded)
            {
                sub.nested = static_cast<int>(def.nested.size());
                def.nested.push_back(*embedded);
            }
        }
        comp_index[bc] = static_cast<int>(def.components.size());
        def.components.push_back(sub);
    }

    // Nets are discovered from the pins of the selected components.
    std::vector<Net*> nets;
    std::set<Net*> seen_net;
    for (const SelectedComponent& sc : selected)
    {
        if (!sc.component)
            continue;
        for (Component* p : sc.component->inputs())
            collectNet(p, nets, seen_net);
        for (Component* p : sc.component->outputs())
            collectNet(p, nets, seen_net);
    }

    for (Net* n : nets)
    {
        std::vector<Endpoint> drivers, loads;
        for (Component* d : n->inputs())
        {
            Endpoint e =
                endpointFor(d, n, true, in_index, out_index, comp_index);
            if (e.component >= 0)
                drivers.push_back(e);
        }
        for (Component* l : n->outputs())
        {
            Endpoint e =
                endpointFor(l, n, false, in_index, out_index, comp_index);
            if (e.component >= 0)
                loads.push_back(e);
        }
        for (const Endpoint& d : drivers)
            for (const Endpoint& l : loads)
                def.wires.push_back(Wire {d, l});

        int in_sub = -1, out_sub = -1;
        for (const Endpoint& e : drivers)
            if (e.isSubPin && !e.isOutput)
                in_sub = e.component;
        for (const Endpoint& e : loads)
            if (e.isSubPin && e.isOutput)
                out_sub = e.component;

        for (Component* d : n->inputs())
            if (!is_selected.count(d))
            {
                if (in_sub >= 0)
                    captureBoundary(result, d, n, true, false, in_sub);
                else if (out_sub >= 0)
                    captureBoundary(result, d, n, true, true, out_sub);
            }
        for (Component* l : n->outputs())
            if (!is_selected.count(l))
            {
                if (in_sub >= 0)
                    captureBoundary(result, l, n, false, false, in_sub);
                else if (out_sub >= 0)
                    captureBoundary(result, l, n, false, true, out_sub);
            }
    }

    return result;
}

/****************************************************************************
 * @brief Builds a fresh instance of this definition inside target
 ****************************************************************************/
inline void Subcircuit::instantiate(std::vector<Component*> in_nets,
                                    std::vector<Component*> out_nets,
                                    Circuit& target) const
{
    instantiate(std::move(in_nets), std::move(out_nets), target, 0);
}

/****************************************************************************
 * @brief Builds a fresh instance at a given nesting depth
 ****************************************************************************/
inline void Subcircuit::instantiate(std::vector<Component*> in_nets,
                                    std::vector<Component*> out_nets,
                                    Circuit& target, int depth) const
{
    if (depth > K_MAX_NESTING_DEPTH)
        throw InvalidArgumentError();

    const Subcircuit def = clone();

    NodeBuilder nodes;
    for (const Wire& w : def.wires)
        nodes.join(w.from, w.to);
    const std::map<int, std::vector<Endpoint>> groups = nodes.groups();

    std::vector<int> n_in(def.components.size()), n_out(def.components.size());
    for (int j = 0; j < static_cast<int>(def.components.size()); ++j)
    {
        if (def.components[j].nested >= 0)
        {
            // An embedded instance has exactly the ports of its definition.
            const Subcircuit& embedded = def.nested[def.components[j].nested];
            n_in[j] = static_cast<int>(embedded.inputs.size());
            n_out[j] = static_cast<int>(embedded.outputs.size());
        }
        else
        {
            auto counts = pinCounts(def.components[j].kind);
            n_in[j] = counts.first;
            n_out[j] = counts.second;
        }
    }
    for (const auto& group : groups)
        for (const Endpoint& e : group.second)
        {
            if (e.isSubPin || e.component < 0 ||
                e.component >= static_cast<int>(def.components.size()))
                continue;
            if (def.components[e.component].nested >= 0)
                continue; // embedded ports are fixed by the definition
            if (e.isOutput)
                n_out[e.component] = std::max(n_out[e.component], e.pin + 1);
            else
                n_in[e.component] = std::max(n_in[e.component], e.pin + 1);
        }

    // A serial keeps internal net labels unique across calls on one target.
    static std::size_t serial = 0;
    const std::string prefix = "sub" + std::to_string(serial++) + "_";

    std::vector<std::vector<Component*>> ins(def.components.size());
    std::vector<std::vector<Component*>> outs(def.components.size());
    for (int j = 0; j < static_cast<int>(def.components.size()); ++j)
    {
        for (int k = 0; k < n_in[j]; ++k)
            ins[j].push_back(target.add_net(prefix + "c" + std::to_string(j) +
                                            "i" + std::to_string(k)));
        for (int k = 0; k < n_out[j]; ++k)
            outs[j].push_back(target.add_net(prefix + "c" + std::to_string(j) +
                                             "o" + std::to_string(k)));
    }

    int anonymous = 0;
    for (const auto& group : groups)
    {
        const std::vector<Endpoint>& ends = group.second;
        int in_sub = -1, out_sub = -1;
        for (const Endpoint& e : ends)
        {
            if (!e.isSubPin)
                continue;
            if (e.isOutput)
                out_sub = e.component;
            else
                in_sub = e.component;
        }

        Component* net = nullptr;
        if (in_sub >= 0 && in_sub < static_cast<int>(in_nets.size()))
            net = in_nets[in_sub];
        else if (out_sub >= 0 && out_sub < static_cast<int>(out_nets.size()))
            net = out_nets[out_sub];
        else
            net = target.add_net(prefix + "n" + std::to_string(anonymous++));

        // A port-to-port wire becomes a buffer between the two port nets.
        if (in_sub >= 0 && in_sub < static_cast<int>(in_nets.size()) &&
            out_sub >= 0 && out_sub < static_cast<int>(out_nets.size()))
            target.add({in_nets[in_sub]}, {out_nets[out_sub]},
                       prefix + "pass" + std::to_string(anonymous++),
                       BasicComponents::BUFFER);

        for (const Endpoint& e : ends)
        {
            if (e.isSubPin || e.component < 0 ||
                e.component >= static_cast<int>(def.components.size()))
                continue;
            auto& port_nets = e.isOutput ? outs[e.component] : ins[e.component];
            if (e.pin >= 0 && e.pin < static_cast<int>(port_nets.size()))
                port_nets[e.pin] = net;
        }
    }

    for (int j = 0; j < static_cast<int>(def.components.size()); ++j)
    {
        const ComponentDef& s = def.components[j];
        if (s.nested >= 0)
        {
            // The embedded instance's ports are the nets the group loop just
            // bound; its definition is instantiated into the same target.
            def.nested[s.nested].instantiate(ins[j], outs[j], target,
                                             depth + 1);
            continue;
        }
        target.add(ins[j], outs[j], s.label, s.kind, s.state);
    }
}

/*==========================================================================*
 *                     CONVENIENCE NAMES AND WRAPPERS                        *
 *==========================================================================*/

using SelectedComponent = Subcircuit::SelectedComponent;
using SubComponent = Subcircuit::ComponentDef;
using BoundaryWire = Subcircuit::BoundaryWire;
using Extraction = Subcircuit::Extraction;

/****************************************************************************
 * @brief Extracts a definition (compatibility wrapper)
 ****************************************************************************/
inline Extraction extract_definition(
    const std::vector<SelectedComponent>& selected, std::string name,
    const Subcircuit::NestedProvider& nested_provider = nullptr)
{
    return Subcircuit::extract(selected, std::move(name), nested_provider);
}

/****************************************************************************
 * @brief Instantiates a definition (compatibility wrapper)
 ****************************************************************************/
inline void instantiate(const SubcircuitDef& definition,
                        std::vector<Component*> in_nets,
                        std::vector<Component*> out_nets, Circuit& target)
{
    definition.instantiate(std::move(in_nets), std::move(out_nets), target);
}
