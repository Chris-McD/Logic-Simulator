/****************************************************************************
 *
 * @file qtcircuit.cpp
 * @date 2026-11-25
 *
 * @details
 * Implements the QtCircuit item: variable pins, an instance-owned inner
 * circuit, non-driving evaluation and scheduler-aware teardown.
 *
 ****************************************************************************/
#include "ui/qtwrappers/qtcircuit/qtcircuit.h"
#include <QFont>
#include <QFontMetrics>
#include <QString>
#include <algorithm>
#include <utility>
#include "ui/qtwrappers/qtpin/qtpin.h"

namespace
{
/*****************************************************************************
 * @brief Font of the pin labels, shared by paint() and boundingRect()
 *****************************************************************************/
QFont pinLabelFont()
{
    QFont f;
    f.setPointSizeF(9);
    f.setBold(true);
    return f;
}

/*****************************************************************************
 * @brief Text box painted next to a pin: inputs left, outputs right
 * @param[in] pin The pin whose label box to compute
 * @param[in] fm Metrics of the pin-label font
 * @return The box the label is drawn in, in item coordinates
 *****************************************************************************/
QRectF pinLabelBox(const QtPin* pin, const QFontMetrics& fm)
{
    const double w = fm.horizontalAdvance(pin->label()) + 2;
    const double h = fm.height();
    QRectF box(0, pin->pos().y() - h / 2.0, w, h);
    if (pin->direction() == QtPin::INPUT)
        box.moveRight(pin->pos().x() - 6);
    else
        box.moveLeft(pin->pos().x() + 6);
    return box;
}
} // namespace

QtCircuit::QtCircuit(const SubcircuitDef& def, QGraphicsItem* parent)
    : QtComponent(BasicComponents::QTCIRCUIT, def.outputs.size(), def.name),
      p_def_(def),
      p_inner_(std::make_unique<Circuit>(def.name))
{
    if (parent)
        setParentItem(parent);

    for (std::size_t i = 0; i < def.inputs.size(); ++i)
    {
        auto net = std::make_unique<Net>(def.name + ".in" +
                                         std::to_string(p_in_nets_.size()));
        // The inner gates read this port net; the wrapper drives it from
        // whatever net the pin is currently wired to (see evaluate()).
        p_in_slots_.push_back(net->add_driver(this));
        p_inputs_.push_back(net.get());
        p_in_nets_.push_back(std::move(net));
        addInput(canonicalPinPos(QtPin::INPUT, i, def.inputs.size(),
                                 def.outputs.size()));
    }
    for (std::size_t j = 0; j < def.outputs.size(); ++j)
        addOutput(canonicalPinPos(QtPin::OUTPUT, j, def.inputs.size(),
                                  def.outputs.size()));

    applyPinLabels();
    setToolTip(QString::fromStdString(def.name));
}

/*****************************************************************************
 * @brief Copies each definition port label onto its pin
 * @details The pin lists and the definition ports have the same order and
 *          counts (rebuild() checks this before calling here).
 *****************************************************************************/
void QtCircuit::applyPinLabels()
{
    prepareGeometryChange(); // boundingRect() encloses the pin labels
    for (int i = 0; i < in_pins_.size(); ++i)
        in_pins_[i]->setLabel(
            QString::fromStdString(p_def_.inputs[std::size_t(i)].label));
    for (int j = 0; j < out_pins_.size(); ++j)
        out_pins_[j]->setLabel(
            QString::fromStdString(p_def_.outputs[std::size_t(j)].label));
}

/*****************************************************************************
 * @brief Maps a definition port to its canonical local position
 *****************************************************************************/
// index/input_count are distinct pin counters
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QPointF QtCircuit::canonicalPinPos(QtPin::Direction dir, std::size_t index,
                                   std::size_t input_count,
                                   std::size_t output_count)
{
    if (dir == QtPin::INPUT)
        return {0, 10 + 20 * static_cast<double>(index)};

    // Centre a smaller output set against the taller input column.
    const double offset =
        (static_cast<double>(std::max(input_count, output_count)) -
         static_cast<double>(output_count)) /
        2.0;
    return {80, 10 + 20 * (static_cast<double>(index) + offset)};
}

/*****************************************************************************
 * @brief Re-applies the canonical layout and re-routes all attached wires
 *****************************************************************************/
void QtCircuit::applyCanonicalLayout()
{
    prepareGeometryChange(); // the body is derived from the pin positions
    const std::size_t inputs = p_def_.inputs.size();
    const std::size_t outputs = p_def_.outputs.size();
    for (int i = 0; i < in_pins_.size(); ++i)
        in_pins_[i]->setPos(
            canonicalPinPos(QtPin::INPUT, std::size_t(i), inputs, outputs));
    for (int j = 0; j < out_pins_.size(); ++j)
        out_pins_[j]->setPos(
            canonicalPinPos(QtPin::OUTPUT, std::size_t(j), inputs, outputs));
    for (QtPin* pin : pins())
        pin->refreshWires();
}

QtCircuit::~QtCircuit()
{
    // Do not touch the scheduler here: it may already be gone during scene
    // teardown. Only the loads on nets that outlive us need unregistering.
    unregisterInnerGates();
}

/*****************************************************************************
 * @brief Drops inner gates as loads of nets that outlive the inner circuit
 *****************************************************************************/
void QtCircuit::unregisterInnerGates()
{
    // BasicComponent never unregisters from a net. The scheduler commits dirty
    // nets by scheduling every load, so a stale load pointer would be used
    // after these gates are destroyed.
    for (BasicComponent* gate : p_gates_)
        for (Component* in : gate->inputs())
            as_net(in)->remove_load(gate);
}

/*****************************************************************************
 * @brief Rebuilds this instance's inner circuit without replacing its ports
 *****************************************************************************/
bool QtCircuit::rebuild(const SubcircuitDef& def)
{
    if (def.inputs.size() != p_def_.inputs.size() ||
        def.outputs.size() != p_def_.outputs.size())
        return false;

    if (p_scheduler_)
    {
        // Drop queued work for the gates being replaced.
        p_scheduler_->clear();
        // Port nets outlive their drivers. Leave a Z in each old driver slot
        // so a stale value cannot win the next commit.
        for (BasicComponent* gate : p_gates_)
            gate->set(State::Z);
        p_scheduler_->clear(); // set() requeued those gates
    }

    unregisterInnerGates();
    // Net has no unregister-driver API, so the old drivers must stay alive on
    // the surviving port nets. They are retained by p_inner_ but never queued.
    p_retired_gates_.insert(p_retired_gates_.end(), p_gates_.begin(),
                            p_gates_.end());
    p_gates_.clear();
    p_inner_nets_.clear();
    p_def_ = def;
    applyPinLabels();
    applyCanonicalLayout();

    if (p_scheduler_)
    {
        buildInner(p_scheduler_);
        queueAll(p_scheduler_);
    }
    update();
    return true;
}

/*****************************************************************************
 * @brief Walks the net graph to cache the gates and nets instantiate() made
 *****************************************************************************/
void QtCircuit::cacheInnerParts()
{
    std::vector<Component*> frontier;
    frontier.reserve(p_in_nets_.size());
    for (auto& net : p_in_nets_)
        frontier.push_back(net.get());
    for (Component* net : p_outputs_)
        frontier.push_back(net);

    while (!frontier.empty())
    {
        Component* net = frontier.back();
        frontier.pop_back();
        if (dynamic_cast<Net*>(net) == nullptr)
            continue;
        if (std::find(p_inner_nets_.begin(), p_inner_nets_.end(),
                      static_cast<Net*>(net)) != p_inner_nets_.end())
            continue;
        p_inner_nets_.push_back(static_cast<Net*>(net));

        auto visit = [&](Component* c) {
            if (c == this || dynamic_cast<Net*>(c) != nullptr)
                return;
            // Loads on our output port nets include outside components (LEDs,
            // other gates). They are not part of this instance's inner circuit.
            if (dynamic_cast<QtComponent*>(c) != nullptr)
                return;
            // Retired gates still hold driver slots on port nets: Net has no
            // unregister-driver API, so they stay alive but must not run.
            if (std::find(p_retired_gates_.begin(), p_retired_gates_.end(),
                          c) != p_retired_gates_.end())
                return;
            if (std::find(p_gates_.begin(), p_gates_.end(), c) !=
                p_gates_.end())
                return;
            p_gates_.push_back(static_cast<BasicComponent*>(c));
            for (Component* n : c->inputs())
                frontier.push_back(n);
            for (Component* n : c->outputs())
                frontier.push_back(n);
        };
        for (Component* c : net->inputs())
            visit(c);
        for (Component* c : net->outputs())
            visit(c);
    }
}

/*****************************************************************************
 * @brief Builds the inner gates against the instance port nets
 * @details
 * Must run after attachScheduler(): instantiate() creates nets and gates with
 * the Circuit's current scheduler, so the scene scheduler has to be installed
 * first. Building only once keeps undo remove/re-add from cloning again.
 *****************************************************************************/
void QtCircuit::buildInner(Scheduler* s)
{
    p_inner_->attachScheduler(s);

    std::vector<Component*> ins, outs;
    for (auto& net : p_in_nets_)
        ins.push_back(net.get());
    for (Component* net : p_outputs_)
        outs.push_back(net);
    instantiate(p_def_, std::move(ins), std::move(outs), *p_inner_);

    cacheInnerParts();
    p_built_ = true;
}

void QtCircuit::attachScheduler(Scheduler* s)
{
    QtComponent::attachScheduler(s);
    if (!p_inner_)
        return;
    if (!p_built_)
        buildInner(s);
    queueAll(s);
}

void QtCircuit::queueAll(Scheduler* s)
{
    QtComponent::queueAll(s);
    for (BasicComponent* gate : p_gates_)
        s->schedule_eval(gate);
    for (Net* net : p_inner_nets_)
        s->mark_dirty(net);
}

void QtCircuit::evaluate()
{
    // QTCIRCUIT has no compute() case, so BasicComponent::evaluate() would
    // drive State::U onto the output nets that the inner gates drive. Instead
    // bridge each pin's net onto the port net its inner gates read. The pin's
    // net follows the wiring (QtComponent::inputWiresChanged); only these
    // input port nets get extra drivers - the output nets stay gate-owned.
    // Never call inner->settle() here: the scheduler queues are shared.
    // May run on a simulation worker thread, so no update() either;
    // CircuitScene::refreshPins() repaints afterwards.
    if (p_scheduler_)
        for (std::size_t i = 0; i < p_in_nets_.size(); ++i)
            p_scheduler_->drive(p_in_nets_[i].get(), p_in_slots_[i],
                                p_inputs_[i]->get_state());
}

QRectF QtCircuit::pinBounds() const
{
    QRectF r(0, 0, 1, 1);
    const QFontMetrics fm(pinLabelFont());
    for (QtPin* pin : pins())
    {
        r |= QRectF(pin->pos(), QSizeF(1, 1));
        if (!pin->label().isEmpty())
            r |= pinLabelBox(pin, fm); // long labels must not be clipped
    }
    return r.adjusted(-12, -14, 14, 14);
}

QRectF QtCircuit::boundingRect() const
{
    const QRectF pins = pinBounds();
    // The name label sits above the body but never resizes it: the
    // bounding rect is the pin rect plus whatever label extent it needs.
    // The anchor matches paint(), which seats the name label above
    // bodyRect().
    const QRectF label = labelRectAbove(bodyRect());
    return label.isEmpty() ? pins : pins.united(label);
}

void QtCircuit::paint(QPainter* p, const QStyleOptionGraphicsItem*, QWidget*)
{
    p->setRenderHint(QPainter::Antialiasing);
    const QRectF outer = boundingRect();
    const QRectF body = bodyRect();
    p->setPen(QPen(Theme::OUTLINE, Theme::BODY_PEN));
    p->setBrush(Theme::BODY);
    p->drawRoundedRect(body, 6, 6);
    drawSelection(p, outer);
    drawPinLabels(p);
    // The name label keeps issue #31's font-metric sizing so a long name is
    // never clipped, and seats above the body issue #32 seats the pins on so
    // it clears the body and the pin labels.
    drawLabel(p, labelRectAbove(body));
}

/*****************************************************************************
 * @brief The body rectangle derived from the pin positions
 * @details The body spans the pin columns so the pins sit on the left and
 *          right edges of the box instead of floating inside it: wires
 *          attach at the edge pins and the pin labels paint outside the
 *          body. The vertical margin past the outermost pins keeps their
 *          dots (and highlight rings) inside the outline. boundingRect()
 *          always encloses it.
 *****************************************************************************/
QRectF QtCircuit::bodyRect() const
{
    const QList<QtPin*> all_pins = pins();
    if (all_pins.isEmpty())
        return QRectF(0, 0, 1, 1).adjusted(0, -8, 0, 8); // no pins: thin body

    // QRectF::united() swaps zero-size rects out, so the pin-point bounds
    // are tracked explicitly instead of uniting point rects.
    qreal left = all_pins.first()->pos().x();
    qreal right = left;
    qreal top = all_pins.first()->pos().y();
    qreal bottom = top;
    for (QtPin* pin : all_pins)
    {
        left = qMin(left, pin->pos().x());
        right = qMax(right, pin->pos().x());
        top = qMin(top, pin->pos().y());
        bottom = qMax(bottom, pin->pos().y());
    }
    // The vertical margin past the outermost pins keeps their dots (and
    // highlight rings) inside the outline.
    return QRectF(left, top, right - left, bottom - top).adjusted(0, -8, 0, 8);
}

/*****************************************************************************
 * @brief Draws each pin's label next to the pin, upright whatever the facing
 *****************************************************************************/
void QtCircuit::drawPinLabels(QPainter* p) const
{
    const QFont font = pinLabelFont();
    const QFontMetrics fm(font);
    p->setFont(font);
    p->setPen(Theme::TEXT);
    for (QtPin* pin : pins())
    {
        if (pin->label().isEmpty())
            continue;
        const int align =
            pin->direction() == QtPin::INPUT ? Qt::AlignRight : Qt::AlignLeft;
        drawUprightText(p, pinLabelBox(pin, fm), align | Qt::AlignVCenter,
                        pin->label());
    }
}
