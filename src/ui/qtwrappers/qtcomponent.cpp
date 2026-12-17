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

#include <QGraphicsSceneMouseEvent>
#include <QPainter>
#include <QPainterPathStroker>
#include <QStyleOptionGraphicsItem>
#include <cmath>
#include "ui/circuitscene/circuitscene.h"
#include "ui/qtwrappers/qtwrappers.h"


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
        nets.push_back(new Net(
            count == 1 ? label + ".out" : label + ".out" + std::to_string(i)));

    return nets;
}

QtComponent::QtComponent(BasicComponents kind, const std::string& label)
    : QtComponent(kind, kind == BasicComponents::LED ? 0 : 1, label)
{}

QtComponent::QtComponent(BasicComponents kind, std::size_t output_count,
                         const std::string& label)
    : BasicComponent(kind, {}, makeOutputNets(kind, label, output_count), label)
{
    // without these the item can't be selected or dragged, and Qt never
    // delivers ItemPositionChange (needed for grid snapping / wire updates).
    setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges);

    // A QtCircuit adds one pin per declared port itself; no default pins.
    if (kind != BasicComponents::QTCIRCUIT)
    {
        switch (kind)
        {
        case BasicComponents::LED:    addInput({10, 20}); break;
        case BasicComponents::NOT:
        case BasicComponents::BUFFER: addInput({0, 20}); break;
        case BasicComponents::CONTROLLED_BUFFER:
        case BasicComponents::AND:
        case BasicComponents::NAND:
        case BasicComponents::OR:
        case BasicComponents::XOR:
        case BasicComponents::NOR:
        case BasicComponents::XNOR:
        case BasicComponents::CONTROLLED_INVERTER:
        case BasicComponents::EVEN_PARITY:
        case BasicComponents::ODD_PARITY:
            addInput({0, 10});
            addInput({0, 30});
            break;
        case BasicComponents::SWITCH:
        case BasicComponents::QTCIRCUIT: break;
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
    const std::string text = label.toStdString();
    if (label_ == text)
        return;
    // The boundingRect covers the label extent, so it grows or shrinks
    // with the label: tell the scene before the geometry changes.
    prepareGeometryChange();
    label_ = text;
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

// ===========================================================================
// Properties
// ===========================================================================

QString QtComponent::typeName() const
{
    switch (kind())
    {
    case BasicComponents::LED:    return QStringLiteral("LED");
    case BasicComponents::SWITCH: return QStringLiteral("Switch");
    case BasicComponents::NOT:    return QStringLiteral("NOT");
    case BasicComponents::BUFFER: return QStringLiteral("Buffer");
    case BasicComponents::CONTROLLED_BUFFER:
        return QStringLiteral("Controlled buffer");
    case BasicComponents::AND:  return QStringLiteral("AND");
    case BasicComponents::NAND: return QStringLiteral("NAND");
    case BasicComponents::OR:   return QStringLiteral("OR");
    case BasicComponents::XOR:  return QStringLiteral("XOR");
    case BasicComponents::NOR:  return QStringLiteral("NOR");
    case BasicComponents::XNOR: return QStringLiteral("XNOR");
    case BasicComponents::CONTROLLED_INVERTER:
        return QStringLiteral("Controlled inverter");
    case BasicComponents::EVEN_PARITY: return QStringLiteral("Even parity");
    case BasicComponents::ODD_PARITY:  return QStringLiteral("Odd parity");
    case BasicComponents::QTCIRCUIT:   return QStringLiteral("Circuit");
    }
    return QStringLiteral("Component");
}

int QtComponent::minInputs() const
{
    switch (kind())
    {
    case BasicComponents::SWITCH: return 0;
    case BasicComponents::LED:
    case BasicComponents::NOT:
    case BasicComponents::BUFFER: return 1;
    default:                      return 2;
    }
}

int QtComponent::maxInputs() const
{
    switch (kind())
    {
    // compute() folds any number of inputs for these
    case BasicComponents::AND:
    case BasicComponents::NAND:
    case BasicComponents::OR:
    case BasicComponents::NOR:
    case BasicComponents::XOR:
    case BasicComponents::XNOR:
    case BasicComponents::EVEN_PARITY:
    case BasicComponents::ODD_PARITY:  return 8;
    default:                           return minInputs();
    }
}

bool QtComponent::canNegateInputs() const
{
    return kind() != BasicComponents::SWITCH && kind() != BasicComponents::LED;
}

void QtComponent::setInputNegated(int i, bool negated)
{
    set_input_negated(std::size_t(i), negated);
    update();
}

void QtComponent::setInputCount(int n)
{
    n = qBound(minInputs(), n, maxInputs());
    if (n == in_pins_.size())
        return;

    prepareGeometryChange(); // the body may grow or shrink with the pins

    // Shrink: park the last pins. The scene already deleted their wires, so
    // they read the floating net. Their negation is cleared so a later grow
    // starts clean (SetInputCountCommand restores it on undo).
    while (in_pins_.size() > n)
    {
        QtPin* pin = in_pins_.takeLast();
        set_input_negated(std::size_t(pin->index()), false);
        p_inputs_.pop_back();
        pin->hide();
        parked_in_pins_.append(pin);
    }

    // Grow: reuse parked pins (the most recently parked has the lowest
    // index, which is the next one needed), else make new ones.
    const double x = in_pins_.isEmpty() ? 0.0 : in_pins_.first()->pos().x();
    while (in_pins_.size() < n)
    {
        QtPin* pin;
        if (!parked_in_pins_.isEmpty())
        {
            pin = parked_in_pins_.takeLast();
            pin->show();
            in_pins_.append(pin);
        }
        else
            pin = addInput({x, 0});
        Q_ASSERT(pin->index() == in_pins_.size() - 1);
        p_inputs_.push_back(floating_);
    }

    // Spread the pins 20 apart, centred on the middle of the body (y = 20),
    // so every pin stays on the grid and the layout stays symmetric.
    for (int i = 0; i < n; ++i)
        in_pins_[i]->setPos(x, 20.0 + 20.0 * (i - (n - 1) / 2.0));

    updateWires();
    update();
}

void QtComponent::setFacing(Facing f)
{
    facing_ = f;
    // Turn about the snapped centre: every pin offset from it is a
    // multiple of the grid, so pins stay on grid points after the turn.
    // The centre excludes the label, so its length cannot move the pivot.
    const QPointF c = rotationCenter();
    const double g = Theme::GRID_SIZE;
    setTransformOriginPoint(std::round(c.x() / g) * g,
                            std::round(c.y() / g) * g);
    setRotation(rotationDegrees(f));
    updateWires();
    update();
}

void QtComponent::updateWires()
{
    for (QtPin* pin : pins())
        for (QtWire* w : pin->wires())
            w->updatePath();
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
    // May run on a simulation worker thread (Scheduler::step()), so it must
    // not touch the scene. CircuitScene::refreshPins() repaints afterwards.
    BasicComponent::evaluate();
}


Net* QtComponent::netOf(const QtPin* pin) const
{
    const auto i = static_cast<std::size_t>(pin->index());

    if (pin->direction() == QtPin::OUTPUT)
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
    auto* p = new QtPin(QtPin::INPUT, this, pos, int(in_pins_.size()));
    in_pins_.append(p);
    return p;
}

QtPin* QtComponent::addOutput(const QPointF& pos)
{
    auto* p = new QtPin(QtPin::OUTPUT, this, pos, int(out_pins_.size()));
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
        const double g = Theme::GRID_SIZE;
        return QPointF(std::round(p.x() / g) * g, std::round(p.y() / g) * g);
    }
    if (change == ItemPositionHasChanged || change == ItemRotationHasChanged ||
        change == ItemTransformOriginPointHasChanged)
        updateWires();

    return QGraphicsItem::itemChange(change, value);
}


void QtComponent::drawLead(QPainter* p, const QPointF& a, const QPointF& b,
                           State v) const
{
    p->setPen(QPen(Theme::stateColor(v), Theme::WIRE_WIDTH, Qt::SolidLine,
                   Qt::RoundCap));
    p->drawLine(a, b);
}

void QtComponent::setRemoteLock(const QColor& color)
{
    if (color == lock_color_)
        return;
    lock_color_ = color;
    const bool locked = color.isValid();
    if (locked)
        setSelected(false);
    // Movable too: an unselected item can still be dragged by clicking it
    setFlag(ItemIsSelectable, !locked);
    setFlag(ItemIsMovable, !locked);
    update();
}

void QtComponent::drawSelection(QPainter* p, const QRectF& r) const
{
    if (!isSelected() && !lock_color_.isValid())
        return;
    const QColor color = isSelected() ? QColor(Theme::ACCENT) : lock_color_;
    QPen pen(color, isSelected() ? 1.2 : 1.6, Qt::DashLine);
    p->setPen(pen);
    QColor fill = color;
    fill.setAlpha(28);
    p->setBrush(fill);
    p->drawRoundedRect(r, 4, 4);
}

QFont QtComponent::labelFont()
{
    QFont f;
    f.setPointSizeF(9);
    f.setBold(true);
    return f;
}

QSizeF QtComponent::labelSize() const
{
    const QFontMetrics fm(labelFont());
    const QString text = QString::fromStdString(label_);
    // A little padding keeps glyph side bearings inside the rect.
    constexpr qreal PADDING = 8;
    const qreal h = fm.height();
    return {fm.horizontalAdvance(text) + PADDING, h};
}

QRectF QtComponent::labelRect(const QPointF& center) const
{
    if (label_ == "")
        return {};
    const QSizeF s = labelSize();
    return {center.x() - s.width() / 2, center.y() - s.height() / 2, s.width(),
            s.height()};
}

QRectF QtComponent::labelRectAbove(const QRectF& body) const
{
    if (label_ == "")
        return {};
    const QSizeF s = labelSize();
    // Bottom edge on the body top, horizontally centred on the body.
    return {body.center().x() - s.width() / 2, body.top() - s.height(),
            s.width(), s.height()};
}

void QtComponent::drawLabel(QPainter* p, const QRectF& r) const
{
    if (label_ == "")
        return;
    p->setFont(labelFont());
    p->setPen(Theme::TEXT);
    drawUprightText(p, r, Qt::AlignCenter, QString::fromStdString(label_));
}

void QtComponent::drawUprightText(QPainter* p, const QRectF& r, int flags,
                                  const QString& text) const
{
    // Undo the item's rotation around the box centre so text reads
    // left-to-right whichever way the component faces.
    p->save();
    p->translate(r.center());
    p->rotate(-rotation());
    QRectF box(QPointF(0, 0), r.size());
    box.moveCenter(QPointF(0, 0));
    p->drawText(box, flags, text);
    p->restore();
}
