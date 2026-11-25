/****************************************************************************
 *
 * @file qtcomponent.cpp
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the QtComponent class implementation of the GUI.
 * Implements the component drawing, pin creation, net lookup, wire-change
 * handling, and simulation hook methods used by the scene and pins.
 *
 ****************************************************************************/
// File: qtcomponent.cpp
#include <QGraphicsSceneMouseEvent>
#include <QPainter>
#include <QPainterPathStroker>
#include <QStyleOptionGraphicsItem>
#include <cmath>
#include "../circuitscene/circuitscene.h"
#include "qtwrappers.h"


std::vector<Component*> QtComponent::makeOutputNets(BasicComponents kind,
                                                    const std::string& label,
                                                    std::size_t count)
{
    std::vector<Component*> nets;

    // An LED drives nothing; other kinds drive `count` nets (one for
    // ordinary gates, one per declared output for a QtCircuit).
    if (kind == BasicComponents::LED)
        return nets;

    for (std::size_t i = 0; i < count; ++i)
        nets.push_back(new Net(count == 1
                                   ? label + ".out"
                                   : label + ".out" + std::to_string(i)));

    return nets;
}

QtComponent::QtComponent(BasicComponents kind, std::string label)
    : QtComponent(kind, kind == BasicComponents::LED ? 0 : 1, std::move(label))
{}

QtComponent::QtComponent(BasicComponents kind, std::size_t outputCount,
                         std::string label)
    : BasicComponent(kind, {}, makeOutputNets(kind, label, outputCount), label)
{
    // without these the item can't be selected or dragged, and Qt never
    // delivers ItemPositionChange (needed for grid snapping / wire updates).
    setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges);

    // A QtCircuit adds one pin per declared port itself; no default pins.
    if (kind != BasicComponents::QTCIRCUIT)
    {
        switch (kind)
        {
        case BasicComponents::LED:
            addInput({10, 20});
            break;
        case BasicComponents::NOT:
        case BasicComponents::BUFFER:
            addInput({0, 20});
            break;
        case BasicComponents::CONTROLLED_BUFFER:
        case BasicComponents::AND:
        case BasicComponents::NAND:
        case BasicComponents::OR:
        case BasicComponents::XOR:
        case BasicComponents::NOR:
        case BasicComponents::XNOR:
        case BasicComponents::CONTROLLED_INVERTER:
            addInput({0, 10});
            addInput({0, 30});
            break;
        case BasicComponents::EVEN_PARITY:
        case BasicComponents::ODD_PARITY:
        case BasicComponents::SWITCH:
            // TODO: parity gates
            break;
        case BasicComponents::QTCIRCUIT:
            break;
        }

        if (kind == BasicComponents::SWITCH)
            addOutput({60, 20});
        else if (kind != BasicComponents::LED)
            addOutput({80, 20});
    }

    // BasicComponent registered us as a driver of the nets from
    // makeOutputNets(); we are now the owner of those nets.
    for (Component* c : p_outputs_)
        out_nets_.emplace_back(static_cast<Net*>(c));

    // A single shared net for all unwired input pins: it stays U until a
    // pin is wired, at which point inputWiresChanged() repoints that pin
    // at the source net (dropping the load). One net per component, not
    // one per input pin -- it is not part of any wire group. The component
    // owns it (deletes it in its destructor, like out_nets_).
    floating_ = new Net(label_ + ".in");
    floating_->add_load(this);

    for (int i = 0; i < in_pins_.size(); ++i)
        p_inputs_.push_back(floating_);

    setToolTip(QString::fromStdString(label_));
}


// project the circuit into a QtComponent (BasicComponent)
QtComponent::QtComponent(Circuit* circuit)
    : BasicComponent(BasicComponents::QTCIRCUIT, circuit->inputs(),
                     circuit->outputs(), circuit->label())
{
    setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges);

    setToolTip(QString::fromStdString(label_));
}


void QtComponent::setLabel(const QString& label)
{
    label_ = label.toStdString();
    update();
}


QtComponent::~QtComponent()
{
    // Wires detach themselves from both pins in their destructor (which also
    // unhooks the simulator nets), so iterate over a copy.
    // Must not touch the scheduler here: during scene teardown it may
    // already be gone. The scene clears the queues before deleting.
    for (QtPin* pin : pins())
    {
        const QList<QtWire*> ws = pin->wires();
        qDeleteAll(ws);
    }
    // Own the shared floating net (like out_nets_): release it here, the
    // pins are already gone so nothing else references it.
    delete floating_;
}


void QtComponent::queueAll(Scheduler* s)
{
    s->schedule_eval(this);
    for (Component* n : p_outputs_)
        s->mark_dirty(as_net(n));
}


void QtComponent::set(State s)
{
    if (p_scheduler_)
        BasicComponent::set(s); // drives + commits the output nets
    else
        state_ = s; // not in a scene yet
    update();
}


void QtComponent::evaluate()
{
    BasicComponent::evaluate();
    update();
}


Net* QtComponent::netOf(const QtPin* pin) const
{
    const auto i = static_cast<std::size_t>(pin->index());

    if (pin->direction() == QtPin::Output)
        return out_nets_[i].get();

    return static_cast<Net*>(as_net(p_inputs_[i]));
}


void QtComponent::inputWiresChanged(QtPin* pin)
{
    const auto i = static_cast<std::size_t>(pin->index());

    // An input has one source: the first wire, otherwise the component's
    // shared floating net.
    Net* want = pin->wires().isEmpty() ? floating_
                                       : pin->wires().first()->from()->net();
    Net* have = static_cast<Net*>(as_net(p_inputs_[i]));
    if (want == have)
        return;

    have->remove_load(this);
    p_inputs_[i] = want;
    want->add_load(this);
    // No scheduling here: this also runs from destructors. The scene queues
    // the affected component after it edits wires.
}


void QtComponent::syncPins()
{
    for (int i = 0; i < in_pins_.size(); ++i)
        in_pins_[i]->setValue(p_inputs_[std::size_t(i)]->get_state());
    for (int i = 0; i < out_pins_.size(); ++i)
        out_pins_[i]->setValue(p_outputs_[std::size_t(i)]->get_state());
}


QtPin* QtComponent::addInput(const QPointF& pos)
{
    auto* p = new QtPin(QtPin::Input, this, pos, int(in_pins_.size()));
    in_pins_.append(p);
    return p;
}

QtPin* QtComponent::addOutput(const QPointF& pos)
{
    auto* p = new QtPin(QtPin::Output, this, pos, int(out_pins_.size()));
    out_pins_.append(p);
    return p;
}

QVariant QtComponent::itemChange(GraphicsItemChange change,
                                 const QVariant& value)
{
    if (change == ItemPositionChange && scene())
    {
        // Snap to grid so pins always land on grid points.
        const QPointF p = value.toPointF();
        const double g = Theme::GridSize;
        return QPointF(std::round(p.x() / g) * g, std::round(p.y() / g) * g);
    }

    if (change == ItemPositionHasChanged)
    {
        for (QtPin* pin : pins())
            for (QtWire* w : pin->wires())
                w->updatePath();
    }

    return QGraphicsItem::itemChange(change, value);
}


void QtComponent::drawLead(QPainter* p, const QPointF& a, const QPointF& b,
                           State v) const
{
    p->setPen(QPen(Theme::stateColor(v), Theme::WireWidth, Qt::SolidLine,
                   Qt::RoundCap));
    p->drawLine(a, b);
}

void QtComponent::drawSelection(QPainter* p, const QRectF& r) const
{
    if (!isSelected())
        return;
    QPen pen(Theme::Accent, 1.2, Qt::DashLine);
    p->setPen(pen);
    QColor fill = Theme::Accent;
    fill.setAlpha(28);
    p->setBrush(fill);
    p->drawRoundedRect(r, 4, 4);
}

void QtComponent::drawLabel(QPainter* p, const QRectF& r) const
{
    if (label_ == "")
        return;
    QFont f = p->font();

    f.setPointSizeF(9);
    f.setBold(true);

    p->setFont(f);
    p->setPen(Theme::Text);
    p->drawText(r, Qt::AlignCenter, QString::fromStdString(label_));
}

void QtComponent::mousePressEvent(QGraphicsSceneMouseEvent* event)
{
    dragBefore = scenePos();
    QGraphicsItem::mousePressEvent(event);
}


void QtComponent::mouseReleaseEvent(QGraphicsSceneMouseEvent* event)
{
    if (auto* cs = qobject_cast<CircuitScene*>(scene()))
        cs->dragComponent(this, dragBefore);
    QGraphicsItem::mouseReleaseEvent(event);
}
