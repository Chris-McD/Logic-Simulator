// File: qtcomponent.cpp
#include "qtwrappers.h"
#include "../circuitscene/circuitscene.h"

#include <QPainter>
#include <QGraphicsSceneMouseEvent>
#include <QPainterPathStroker>
#include <QStyleOptionGraphicsItem>
#include <cmath>


std::vector<Component *> QtComponent::makeOutputNets(BasicComponents kind,
                                                     const std::string &label)
{
    std::vector<Component *> nets;

    // Every kind except an LED drives exactly one output net.
    if(kind != BasicComponents::LED)
        nets.push_back(new Net(label + ".out"));

    return nets;
}


QtComponent::QtComponent(BasicComponents kind, std::string label) 
: BasicComponent(kind, {}, makeOutputNets(kind, label), label)
{
    // without these the item can't be selected or dragged, and Qt never
    // delivers ItemPositionChange (needed for grid snapping / wire updates).
    setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges);

    switch(kind)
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
            //TODO: parity gates
            break;
    }

    if(kind == BasicComponents::SWITCH)
        addOutput({60, 20});
    else if(kind != BasicComponents::LED)
        addOutput({80, 20});

    // BasicComponent registered us as a driver of the nets from
    // makeOutputNets(); we are now the owner of those nets.
    for (Component *c : p_outputs_)
    out_nets_.emplace_back(static_cast<Net *>(c));
    Q_ASSERT(out_nets_.size() == std::size_t(out_pins_.size()));

    // A single shared net for all unwired input pins: it stays U until a
    // pin is wired, at which point inputWiresChanged() repoints that pin
    // at the source net (dropping the load). One net per component, not
    // one per input pin -- it is not part of any wire group. The component
    // owns it (deletes it in its destructor, like out_nets_).
    floating_ = new Net(label_ + ".in");
    floating_->add_load(this);
    for (int i = 0; i < in_pins_.size(); ++i)
        p_inputs_.push_back(floating_);

    // TODO:
    //setToolTip(kindName(kind) + QStringLiteral(" gate"));
}


void QtComponent::setLabel(const QString &label)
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
    for (QtPin *pin : pins())
    {
        const QList<QtWire *> ws = pin->wires();
        qDeleteAll(ws);
    }
    // Own the shared floating net (like out_nets_): release it here, the
    // pins are already gone so nothing else references it.
    delete floating_;
}


void QtComponent::queueAll(Scheduler *s)
{
    s->schedule_eval(this);
    for (Component *n : p_outputs_)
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
    if (kind() == BasicComponents::LED)
        // BasicComponent has no LED rule, an LED just shows its input net
        state_ = p_inputs_.empty() ? State::U : p_inputs_[0]->get_state();
    else
        BasicComponent::evaluate();
    update();
}


Net* QtComponent::netOf(const QtPin *pin) const
{
    const auto i = static_cast<std::size_t>(pin->index());

    if (pin->direction() == QtPin::Output)
        return out_nets_[i].get();

    return static_cast<Net *>(as_net(p_inputs_[i]));
}


void QtComponent::inputWiresChanged(QtPin *pin)
{
    const auto i = static_cast<std::size_t>(pin->index());

    // An input has one source: the first wire, otherwise the component's
    // shared floating net.
    Net *want = pin->wires().isEmpty()
        ? floating_
        : pin->wires().first()->from()->net();
    Net *have = static_cast<Net *>(as_net(p_inputs_[i]));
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


void QtComponent::requestSimulate()
{
    if (auto *cs = qobject_cast<CircuitScene *>(scene()))
        cs->simulate();
}


QRectF QtComponent::boundingRect() const
{
    // TODO: Add bounding boxes for each kind
    switch(kind())
    {
        default:
            return {-8, -8, 96, 56};
        case BasicComponents::LED:
        case BasicComponents::SWITCH:
            return {-8, -22, 76, 70};
    }
}


QtPin *QtComponent::addInput(const QPointF &pos)
{
    auto *p = new QtPin(QtPin::Input, this, pos, int(in_pins_.size()));
    in_pins_.append(p);
    return p;
}

QtPin *QtComponent::addOutput(const QPointF &pos)
{
    auto *p = new QtPin(QtPin::Output, this, pos, int(out_pins_.size()));
    out_pins_.append(p);
    return p;
}

QVariant QtComponent::itemChange(GraphicsItemChange change, const QVariant &value)
{
    if (change == ItemPositionChange && scene()) {
        // Snap to grid so pins always land on grid points.
        const QPointF p = value.toPointF();
        const double g = Theme::GridSize;
        return QPointF(std::round(p.x() / g) * g, std::round(p.y() / g) * g);
    }

    if (change == ItemPositionHasChanged) {
        for (QtPin *pin : pins())
        for (QtWire *w : pin->wires())
        w->updatePath();
    }

    return QGraphicsItem::itemChange(change, value);
}


void QtComponent::drawLead(QPainter *p, const QPointF &a, const QPointF &b, State v) const
{
    p->setPen(QPen(Theme::stateColor(v), Theme::WireWidth, Qt::SolidLine, Qt::RoundCap));
    p->drawLine(a, b);
}

void QtComponent::drawSelection(QPainter *p, const QRectF &r) const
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

void QtComponent::drawLabel(QPainter *p, const QRectF &r) const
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

// Body outlines, all inside x ∈ [10, 65], y ∈ [0, 40]
QPainterPath QtComponent::bodyPath() const
{
    QPainterPath path;
    // TOOD: other kinds

    switch (kind()) {
        case BasicComponents::NOT:
            path.moveTo(15, 0);
            path.lineTo(55, 20);
            path.lineTo(15, 40);
            path.closeSubpath();
            break;
        case BasicComponents::NAND:
        case BasicComponents::AND:
            path.moveTo(15, 0);
            path.lineTo(40, 0);
            path.arcTo(QRectF(20, 0, 40, 40), 90, -180);
            path.lineTo(15, 40);
            path.closeSubpath();
            break;
        case BasicComponents::NOR:
        case BasicComponents::OR:
            path.moveTo(15, 0);
            path.quadTo(45, 0, 65, 20);
            path.quadTo(45, 40, 15, 40);
            path.quadTo(27, 20, 15, 0);
            break;
        case BasicComponents::XOR:
            path.moveTo(20, 0);
            path.quadTo(47, 0, 65, 20);
            path.quadTo(47, 40, 20, 40);
            path.quadTo(32, 20, 20, 0);
            break;
        default:   // TODO: other kinds
            break;
    }
    return path;
}

// Where input leads meet the curved back of the gate (at y = 10 / 30)
double QtComponent::inputLeadEnd() const
{
    switch (kind()) {
        case BasicComponents::NOR:  return 19.5;
        case BasicComponents::OR:  return 19.5;
        case BasicComponents::XOR: return 17.5;
        default:  return 15.0;
    }
}

double QtComponent::outputLeadStart() const
{
    switch (kind()) {
        case BasicComponents::NAND: return 63.0;
        case BasicComponents::NOT: return 63.0;   // after the inversion bubble
        case BasicComponents::AND: return 60.0;
        default:  return 65.0;
    }
}

void QtComponent::paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *)
{
    p->setRenderHint(QPainter::Antialiasing);

    drawSelection(p, QRectF(-4, -6, 88, 52));

    for (QtPin *in : in_pins_)
    drawLead(p, in->pos(), QPointF(inputLeadEnd(), in->pos().y()), in->state());

    QtPin *out = out_pins_.first();
    drawLead(p, QPointF(outputLeadStart(), 20), out->pos(), out->state());

    QPen body(Theme::Outline, Theme::BodyPen);
    body.setJoinStyle(Qt::RoundJoin);
    p->setPen(body);
    p->setBrush(Theme::stateColor(get_state()));
    p->drawPath(bodyPath());

    if (kind() == BasicComponents::XOR) { // extra input curve
        QPainterPath extra;
        extra.moveTo(13, 0);
        extra.quadTo(25, 20, 13, 40);
        p->setBrush(Qt::NoBrush);
        p->drawPath(extra);
    }
    p->setBrush(Theme::Body);
    switch(kind())
    {
        case BasicComponents::NAND:
            p->drawEllipse(QPointF(65, 20), 4, 4);
            break;
        case BasicComponents::NOR:
            p->drawEllipse(QPointF(68, 20), 4, 4);
            break;
        case BasicComponents::NOT:
            p->drawEllipse(QPointF(59, 20), 4, 4);
            break;
        default:
            break;
    }
    // TODO draw rest of gates
}
