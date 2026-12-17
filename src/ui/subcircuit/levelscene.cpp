/****************************************************************************
 *
 * @file levelscene.cpp
 * @author Ninjune
 * @date 2026-12-16
 *
 * @details
 * Defines the drill-down level machinery: converts a SubcircuitDef into
 * a CircuitScene of port, gate and wire items, and converts such a
 * scene back into a definition. Extraction is UI-side; the core
 * extract() is untouched.
 *
 ****************************************************************************/
#include "ui/subcircuit/levelscene.h"
#include <QGraphicsItem>
#include <QString>
#include <algorithm>
#include <cstddef>
#include <map>
#include <vector>
#include "ui/circuitscene/circuitscene.h"
#include "ui/qtwrappers/qtcircuit/qtcircuit.h"
#include "ui/qtwrappers/qtgate/qtgate.h"
#include "ui/qtwrappers/qtled/qtled.h"
#include "ui/qtwrappers/qtport/qtport.h"
#include "ui/qtwrappers/qtswitch/qtswitch.h"
#include "ui/qtwrappers/qtwire/qtwire.h"

namespace
{
/*****************************************************************************
 * @brief Builds the scene item for one component definition
 * @param[in] def Definition the component belongs to
 * @param[in] comp The component definition to project
 * @return The new item; the scene takes ownership
 *****************************************************************************/
QtComponent* makeItem(const SubcircuitDef& def,
                      const SubcircuitDef::ComponentDef& comp)
{
    if (comp.nested >= 0)
    {
        auto* circuit =
            new QtCircuit(def.nested[static_cast<std::size_t>(comp.nested)]);
        // The instance carries its own label, not the nested def's name.
        circuit->setLabel(QString::fromStdString(comp.label));
        return circuit;
    }

    switch (comp.kind)
    {
    case BasicComponents::SWITCH: return new QtSwitch(comp.label);
    case BasicComponents::LED:    return new QtLed(comp.label);
    default:                      return new QtGate(comp.kind, comp.label);
    }
}

/*****************************************************************************
 * @brief Orders two ports the way the core extract() does: by (y, x)
 *****************************************************************************/
bool portLess(const QtPort* a, const QtPort* b)
{
    if (a->pos().y() != b->pos().y())
        return a->pos().y() < b->pos().y();
    return a->pos().x() < b->pos().x();
}

/*****************************************************************************
 * @brief Comparable identity of one wire end for the canonical wire order:
 *        sub-pin ends first (input ports before output ports), then by
 *        index, pin and side -- the order Subcircuit::EndpointKey uses.
 *****************************************************************************/
struct EndKey
{
    bool is_sub;
    int index;
    int pin;
    bool is_output;

    bool operator<(const EndKey& o) const
    {
        if (is_sub != o.is_sub)
            return is_sub < o.is_sub;
        if (index != o.index)
            return index < o.index;
        if (pin != o.pin)
            return pin < o.pin;
        return is_output < o.is_output;
    }
};

EndKey keyOf(const SubcircuitDef::Endpoint& e)
{
    return EndKey {e.isSubPin, e.component, e.pin, e.isOutput};
}
} // namespace

/*****************************************************************************
 * @brief buildLevelScene converts a definition into a level scene
 * @param[in] def Definition to convert
 * @return The new scene, owned by the caller
 *****************************************************************************/
std::unique_ptr<CircuitScene> buildLevelScene(const SubcircuitDef& def)
{
    auto scene = std::make_unique<CircuitScene>(def.name);

    // Ports first, at their stored positions, so the wires can find them.
    std::vector<QtPort*> input_ports, output_ports;
    for (const SubcircuitDef::Pin& pin : def.inputs)
    {
        auto* port = new QtPort(QtPin::INPUT, pin.label);
        input_ports.push_back(port);
        scene->addComponent(port, QPointF(pin.x, pin.y));
    }
    for (const SubcircuitDef::Pin& pin : def.outputs)
    {
        auto* port = new QtPort(QtPin::OUTPUT, pin.label);
        output_ports.push_back(port);
        scene->addComponent(port, QPointF(pin.x, pin.y));
    }

    std::vector<QtComponent*> items;
    for (const SubcircuitDef::ComponentDef& comp : def.components)
    {
        auto* item = makeItem(def, comp);
        items.push_back(item);
        scene->addComponent(item, QPointF(comp.x, comp.y));
    }

    auto pin_for = [&](const SubcircuitDef::Endpoint& e) -> QtPin* {
        if (e.isSubPin)
        {
            // A sub_pin endpoint indexes the port series isOutput selects.
            const std::vector<QtPort*>& ports =
                e.isOutput ? output_ports : input_ports;
            QtPort* port = ports[static_cast<std::size_t>(e.component)];
            return e.isOutput ? port->inputPin(0) : port->outputPin(0);
        }
        QtComponent* comp = items[static_cast<std::size_t>(e.component)];
        return e.isOutput ? comp->outputPin(e.pin) : comp->inputPin(e.pin);
    };
    for (const SubcircuitDef::Wire& wire : def.wires)
        scene->connectPins(pin_for(wire.from), pin_for(wire.to));

    return scene;
}

/*****************************************************************************
 * @brief extractLevelScene converts a level scene back into a definition
 * @param[in] scene Scene built by buildLevelScene(), or edited in it
 * @return The definition the scene now holds
 *****************************************************************************/
SubcircuitDef extractLevelScene(const CircuitScene& scene)
{
    SubcircuitDef def;
    def.name = scene.label();

    // Collect the top-level items; pins are child items and stay out.
    std::vector<QtPort*> ports;
    std::vector<QtComponent*> gates;
    std::vector<QtWire*> wires;
    for (QGraphicsItem* item : scene.items())
    {
        if (auto* wire = qgraphicsitem_cast<QtWire*>(item))
            wires.push_back(wire);
        else if (item->parentItem() != nullptr)
            continue;
        else if (auto* port = dynamic_cast<QtPort*>(item))
            ports.push_back(port);
        else if (auto* comp = dynamic_cast<QtComponent*>(item))
            gates.push_back(comp);
    }

    // Ports: by direction, then (y, x) like the core extract().
    std::vector<QtPort*> inputs, outputs;
    for (QtPort* port : ports)
        (port->direction() == QtPin::INPUT ? inputs : outputs).push_back(port);
    std::sort(inputs.begin(), inputs.end(), portLess);
    std::sort(outputs.begin(), outputs.end(), portLess);

    std::map<QtPort*, int> in_index, out_index;
    for (std::size_t i = 0; i < inputs.size(); ++i)
    {
        in_index[inputs[i]] = static_cast<int>(i);
        def.inputs.push_back(SubcircuitDef::Pin {
            inputs[i]->label(), inputs[i]->pos().x(), inputs[i]->pos().y()});
    }
    for (std::size_t i = 0; i < outputs.size(); ++i)
    {
        out_index[outputs[i]] = static_cast<int>(i);
        def.outputs.push_back(SubcircuitDef::Pin {
            outputs[i]->label(), outputs[i]->pos().x(), outputs[i]->pos().y()});
    }

    // Gates and nested instances: the builder assigned net ids in
    // definition order, so ascending net id recovers that order.
    std::sort(gates.begin(), gates.end(),
              [](const QtComponent* a, const QtComponent* b) {
                  return a->netId() < b->netId();
              });

    std::map<QtComponent*, int> comp_index;
    for (std::size_t i = 0; i < gates.size(); ++i)
    {
        QtComponent* comp = gates[i];
        comp_index[comp] = static_cast<int>(i);

        SubcircuitDef::ComponentDef c;
        c.kind = comp->kind();
        c.label = comp->label();
        c.x = comp->pos().x();
        c.y = comp->pos().y();
        c.state = State::OFF; // transient sim state, not part of the drawing
        if (auto* circuit = dynamic_cast<QtCircuit*>(comp))
        {
            c.nested = static_cast<int>(def.nested.size());
            def.nested.push_back(circuit->definition());
        }
        else
            c.nested = -1;
        def.components.push_back(c);
    }

    // Wires: endpoints first, then the canonical order of both ends.
    auto endpoint_for = [&](const QtPin* pin) -> SubcircuitDef::Endpoint {
        auto* owner = pin->owner();
        if (auto* port = dynamic_cast<QtPort*>(owner))
        {
            if (port->direction() == QtPin::INPUT)
                return SubcircuitDef::Endpoint {in_index.at(port), 0, true,
                                                false};
            return SubcircuitDef::Endpoint {out_index.at(port), 0, true, true};
        }
        return SubcircuitDef::Endpoint {comp_index.at(owner), pin->index(),
                                        false,
                                        pin->direction() == QtPin::OUTPUT};
    };

    struct OrderedWire
    {
        SubcircuitDef::Endpoint from, to;
        EndKey from_key, to_key;
    };
    std::vector<OrderedWire> ordered;
    ordered.reserve(wires.size());
    for (QtWire* wire : wires)
    {
        const SubcircuitDef::Endpoint from = endpoint_for(wire->from());
        const SubcircuitDef::Endpoint to = endpoint_for(wire->to());
        ordered.push_back(OrderedWire {from, to, keyOf(from), keyOf(to)});
    }
    std::sort(ordered.begin(), ordered.end(),
              [](const OrderedWire& a, const OrderedWire& b) {
                  if (a.from_key < b.from_key)
                      return true;
                  if (b.from_key < a.from_key)
                      return false;
                  return a.to_key < b.to_key;
              });
    for (const OrderedWire& w : ordered)
        def.wires.push_back(SubcircuitDef::Wire {w.from, w.to});

    return def;
}