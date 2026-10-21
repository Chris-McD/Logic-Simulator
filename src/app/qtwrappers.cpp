// File: qtwrappers.cpp
#include "qtwrappers.h"
#include "theme.h"

#include <QPainter>
#include <QGraphicsSceneMouseEvent>
#include <QPainterPathStroker>
#include <QStyleOptionGraphicsItem>
#include <cmath>


QtComponent::QtComponent(BasicComponents kind, std::string label) 
    : BasicComponent(kind, {}, {}, label)
{
    // Without these the item can't be selected or dragged, and Qt never
    // delivers ItemPositionChange (needed for grid snapping / wire updates).
    setFlags(ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges);

    if (kind == BasicComponents::NOT) {
        addInput({0, 20});
    } 
    else {
        addInput({0, 10});
        addInput({0, 30});
    }
    addOutput({80, 20});
    // TODO:
    //setToolTip(kindName(kind) + QStringLiteral(" gate"));
}


QtComponent::~QtComponent()
{
    // Wires detach themselves from both pins in their destructor,
    // so iterate over a copy.
    for (QtPin *pin : pins()) 
    {
        const QList<QtWire *> ws = pin->wires();
        qDeleteAll(ws);
    }
}


QRectF QtComponent::boundingRect() const
{
    // TODO: Add bounding boxes for each kind
    switch(kind())
    {
    default:
        return {-8, -22, 76, 70};
    }
}


QtPin *QtComponent::addInput(const QPointF &pos)
{
    auto *p = new QtPin(QtPin::Input, this, pos);
    in_pins_.append(p);
    return p;
}

QtPin *QtComponent::addOutput(const QPointF &pos)
{
    auto *p = new QtPin(QtPin::Output, this, pos);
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
    p->setPen(QPen(Theme::signal(v), Theme::WireWidth, Qt::SolidLine, Qt::RoundCap));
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
    case BasicComponents::AND:
        path.moveTo(15, 0);
        path.lineTo(40, 0);
        path.arcTo(QRectF(20, 0, 40, 40), 90, -180);
        path.lineTo(15, 40);
        path.closeSubpath();
        break;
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
    }
    return path;
}

// Where input leads meet the curved back of the gate (at y = 10 / 30)
double QtComponent::inputLeadEnd() const
{
    switch (kind()) {
    case BasicComponents::OR:  return 19.5;
    case BasicComponents::XOR: return 17.5;
    default:  return 15.0;
    }
}

double QtComponent::outputLeadStart() const
{
    switch (kind()) {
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
    p->setBrush(Theme::Body);
    p->drawPath(bodyPath());

    if (kind() == BasicComponents::XOR) {            // extra input curve
        QPainterPath extra;
        extra.moveTo(13, 0);
        extra.quadTo(25, 20, 13, 40);
        p->setBrush(Qt::NoBrush);
        p->drawPath(extra);
    }
    // TODO: Not class & draw circle after all not gates
    if (kind() == BasicComponents::NOT) {            // inversion bubble
        p->setBrush(Theme::Body);
        p->drawEllipse(QPointF(59, 20), 4, 4);
    }
    // TODO draw rest of gates
}

// ===========================================================================
// QtPin
// ===========================================================================
QtPin::QtPin(Direction dir, QtComponent *owner, const QPointF &pos)
    : dir_(dir), owner_(owner)
{
    // Child of the component: moves with it, is drawn/hit-tested in its
    // coordinates, and is deleted by Qt along with it.
    setParentItem(owner);
    setPos(pos);
    setAcceptHoverEvents(true);
    setZValue(1);
    setCursor(Qt::CrossCursor);
    setToolTip(dir == Input ? QStringLiteral("Input pin") : QStringLiteral("Output pin"));
}

QRectF QtPin::boundingRect() const { return {-8, -8, 16, 16}; }

QPainterPath QtPin::shape() const
{
    QPainterPath path;
    path.addEllipse(QPointF(0, 0), 7, 7);
    return path;
}

void QtPin::paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *)
{
    p->setRenderHint(QPainter::Antialiasing);
    const QColor c = Theme::signal(state_);

    if (hover_ || highlight_) {
        p->setPen(QPen(Theme::Accent, 2));
        p->setBrush(Qt::NoBrush);
        p->drawEllipse(QPointF(0, 0), 6.5, 6.5);
    }

    const bool filled = dir_ == Output || !wires_.isEmpty();
    p->setPen(QPen(c, 1.5));
    p->setBrush(filled ? c : Theme::Background);
    p->drawEllipse(QPointF(0, 0), 3.5, 3.5);
}

void QtPin::setValue(State v)
{
    if (state_ == v)
        return;
    state_ = v;
    update();
    if (owner_)
        owner_->update();          // leads are drawn by the owner
}

void QtPin::addWire(QtWire *w)
{
    if (!wires_.contains(w))
        wires_.append(w);
    update();
}

void QtPin::removeWire(QtWire *w)
{
    wires_.removeAll(w);
    update();
}

bool QtPin::canConnectTo(const QtPin *other) const
{
    return other && other != this
        && other->dir_ != dir_
        && other->owner_ != owner_;
}

void QtPin::setHighlighted(bool on)
{
    if (highlight_ == on)
        return;
    highlight_ = on;
    update();
}

void QtPin::hoverEnterEvent(QGraphicsSceneHoverEvent *) { hover_ = true;  update(); }
void QtPin::hoverLeaveEvent(QGraphicsSceneHoverEvent *) { hover_ = false; update(); }


// ===========================================================================
// QtWire
// ===========================================================================
QtWire::QtWire(QtPin *from, QtPin *to) : from_(from), to_(to)
{
    setFlag(ItemIsSelectable);
    setZValue(-1);
    // Transparent wide pen only so boundingRect() covers the selection halo.
    setPen(QPen(Qt::transparent, 9));
    from_->addWire(this);
    to_->addWire(this);
    updatePath();
}

QtWire::~QtWire()
{
    from_->removeWire(this);
    to_->removeWire(this);
}

static double snap(double v)
{
    return std::round(v / Theme::GridSize) * Theme::GridSize;
}

QPainterPath QtWire::route(const QPointF &a, const QPointF &b)
{
    QPainterPath path(a);
    const double stub = 20;

    if (b.x() >= a.x() + stub) {
        // Normal left-to-right: out, across at the midpoint, in.
        const double midX = snap((a.x() + b.x()) / 2);
        path.lineTo(midX, a.y());
        path.lineTo(midX, b.y());
    } else {
        // Target is behind the source: loop around.
        const double midY = snap((a.y() + b.y()) / 2);
        path.lineTo(a.x() + stub, a.y());
        path.lineTo(a.x() + stub, midY);
        path.lineTo(b.x() - stub, midY);
        path.lineTo(b.x() - stub, b.y());
    }
    path.lineTo(b);
    return path;
}

void QtWire::updatePath()
{
    setPath(route(from_->scenePos(), to_->scenePos()));
    for (QtWire *sibling : from_->wires())   // junction dots may have moved
        sibling->update();
}

QPainterPath QtWire::shape() const
{
    QPainterPathStroker s;
    s.setWidth(10);
    return s.createStroke(path());
}

void QtWire::paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *)
{
    p->setRenderHint(QPainter::Antialiasing);
    p->setBrush(Qt::NoBrush);

    if (isSelected()) {
        QColor halo = Theme::Accent;
        halo.setAlpha(120);
        p->setPen(QPen(halo, 8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->drawPath(path());
    }

    const QColor c = Theme::signal(from_->state());

    p->setPen(QPen(c, Theme::WireWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->drawPath(path());

    // Junction dots: where wires fanning out from_ the same output share a
    // vertical trunk, mark the branch points so joins read differently
    // from_ plain crossings.
    const QPointF a = from_->scenePos(), b = to_->scenePos();

    if (from_->wires().size() < 2 || b.x() < a.x() + 20)
        return;
    const double midX = snap((a.x() + b.x()) / 2);

    double yMin = a.y(), yMax = a.y();
    for (QtWire *w : from_->wires()) {
        const QPointF wb = w->to_->scenePos();
        if (wb.x() < a.x() + 20 || !qFuzzyCompare(snap((a.x() + wb.x()) / 2) + 1, midX + 1))
            continue;
        yMin = qMin(yMin, wb.y());
        yMax = qMax(yMax, wb.y());
    }

    p->setPen(Qt::NoPen);
    p->setBrush(c);

    if (b.y() > yMin && b.y() < yMax) p->drawEllipse(QPointF(midX, b.y()), 4, 4);
    if (a.y() > yMin && a.y() < yMax) p->drawEllipse(QPointF(midX, a.y()), 4, 4);
}


// ===========================================================================
// InputSwitch
// ===========================================================================
InputSwitch::InputSwitch(std::string label)
    : QtComponent(BasicComponents::SWITCH, label)
{
    addOutput({60, 20});
    setToolTip(QStringLiteral("Input — click to toggle"));
    setCursor(Qt::PointingHandCursor);
}

QRectF InputSwitch::boundingRect() const { return {-8, -22, 76, 70}; }

void InputSwitch::paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *)
{
    p->setRenderHint(QPainter::Antialiasing);
    const QRectF r = bodyRect();

    drawSelection(p, QRectF(-4, -20, 72, 64));
    drawLabel(p, QRectF(r.left(), -20, r.width(), 16));
    //drawLead(p, QPointF(r.right(), 20), p_outputs_[0]->pos(), m_on);

    // Square body
    p->setPen(QPen(m_on ? Theme::On : Theme::Outline, Theme::BodyPen));
    p->setBrush(Theme::Body);
    p->drawRoundedRect(r, 5, 5);

    // Inner indicator
    const QRectF inner = r.adjusted(7, 7, -7, -7);
    QColor fill = m_on ? Theme::On : Theme::Background;
    p->setPen(Qt::NoPen);
    p->setBrush(fill);
    p->drawRoundedRect(inner, 3, 3);

    QFont f = p->font();
    f.setPointSizeF(12);
    f.setBold(true);
    p->setFont(f);
    p->setPen(m_on ? Theme::Background : Theme::Off);
    p->drawText(inner, Qt::AlignCenter, m_on ? QStringLiteral("1") : QStringLiteral("0"));
}

void InputSwitch::evaluate()
{
    // Same empty-vector issue as OutputLed::paint: use the Qt pin, not p_outputs_.
    if (!out_pins_.isEmpty())
        out_pins_.last()->setValue(m_on ? State::ON : State::OFF);
}

void InputSwitch::setOn(bool on)
{
    if (m_on == on)
        return;
    m_on = on;
    update();
    // simulate()
}

void InputSwitch::mousePressEvent(QGraphicsSceneMouseEvent *e)
{
    m_pressPos = scenePos();
    QtComponent::mousePressEvent(e);
}

void InputSwitch::mouseReleaseEvent(QGraphicsSceneMouseEvent *e)
{
    QtComponent::mouseReleaseEvent(e);
    // A click (not a drag) on the body toggles the switch.
    if (e->button() == Qt::LeftButton && scenePos() == m_pressPos
        && bodyRect().contains(e->pos()))
        setOn(!m_on);
}

// ===========================================================================
// OutputLed
// ===========================================================================
OutputLed::OutputLed(std::string label)
    : QtComponent(BasicComponents::LED, label)
{
    addInput({0, 20});
    setToolTip(QStringLiteral("Output"));
}

QRectF OutputLed::boundingRect() const { return {-8, -22, 76, 70}; }

void OutputLed::paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *)
{
    p->setRenderHint(QPainter::Antialiasing);
    // p_inputs_ (the simulator-side vector) is empty for Qt components;
    // the LED's own pin lives in in_pins_ (it is the last one added).
    const bool on = !in_pins_.isEmpty() && in_pins_.last()->state() == State::ON;
    const QPointF c(40, 20);
    const double r = 18;

    drawSelection(p, QRectF(-4, -20, 68, 64));
    drawLabel(p, QRectF(c.x() - 30, -20, 60, 16));
    //drawLead(p, p_inputs_[0]->pos(), QPointF(c.x() - r, 20), on);

    if (on) {                        // soft glow
        QRadialGradient glow(c, r + 10);
        QColor g = Theme::On;
        g.setAlpha(110);
        glow.setColorAt(0.55, g);
        g.setAlpha(0);
        glow.setColorAt(1.0, g);
        p->setPen(Qt::NoPen);
        p->setBrush(glow);
        p->drawEllipse(c, r + 10, r + 10);
    }

    QRadialGradient lamp(c - QPointF(5, 5), r);
    if (on) {
        lamp.setColorAt(0, QColor(0xd9, 0xff, 0xe6));
        lamp.setColorAt(1, Theme::On);
    } else {
        lamp.setColorAt(0, Theme::Body.lighter(140));
        lamp.setColorAt(1, Theme::Body);
    }
    p->setPen(QPen(on ? Theme::On.lighter(120) : Theme::Outline, Theme::BodyPen));
    p->setBrush(lamp);
    p->drawEllipse(c, r, r);

    QFont f = p->font();
    f.setPointSizeF(11);
    f.setBold(true);
    p->setFont(f);
    p->setPen(on ? Theme::Background : Theme::Off);
    p->drawText(QRectF(c.x() - r, c.y() - r, 2 * r, 2 * r), Qt::AlignCenter,
                on ? QStringLiteral("1") : QStringLiteral("0"));
}

void OutputLed::evaluate()
{
    update();
}
