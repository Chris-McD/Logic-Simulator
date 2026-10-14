// File: qtwrappers.cpp
#include "qtwrappers.h"
#include "theme.h"

#include <QPainter>
#include <QGraphicsSceneMouseEvent>
#include <QPainterPathStroker>
#include <QStyleOptionGraphicsItem>
#include <cmath>

// ===========================================================================
// QtPin
// ===========================================================================
QtPin::QtPin(Direction dir, QtComponent *owner, const QPointF &pos)
// TODO fix label here
    : QtComponent(owner->label() + " pin"), m_dir(dir), m_owner(owner)
{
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
    const QColor c = Theme::signal(m_state);

    if (m_hover || m_highlight) {
        p->setPen(QPen(Theme::Accent, 2));
        p->setBrush(Qt::NoBrush);
        p->drawEllipse(QPointF(0, 0), 6.5, 6.5);
    }

    const bool filled = m_dir == Output || !m_wires.isEmpty();
    p->setPen(QPen(c, 1.5));
    p->setBrush(filled ? c : Theme::Background);
    p->drawEllipse(QPointF(0, 0), 3.5, 3.5);
}

void QtPin::setValue(State v)
{
    if (m_state == v)
        return;
    m_state = v;
    update();
    if (m_owner)
        m_owner->update();          // leads are drawn by the owner
}

void QtPin::addWire(QtWire *w)
{
    if (!m_wires.contains(w))
        m_wires.append(w);
    update();
}

void QtPin::removeWire(QtWire *w)
{
    m_wires.removeAll(w);
    update();
}

bool QtPin::canConnectTo(const QtPin *other) const
{
    return other && other != this
        && other->m_dir != m_dir
        && other->m_owner != m_owner;
}

void QtPin::setHighlighted(bool on)
{
    if (m_highlight == on)
        return;
    m_highlight = on;
    update();
}

void QtPin::hoverEnterEvent(QGraphicsSceneHoverEvent *) { m_hover = true;  update(); }
void QtPin::hoverLeaveEvent(QGraphicsSceneHoverEvent *) { m_hover = false; update(); }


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
    : QtComponent(, label)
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
    p_outputs_[0]->set_state(m_on ? State::ON : State::OFF);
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
    : QtComponent(label)
{
    addInput({0, 20});
    setToolTip(QStringLiteral("Output"));
}

QRectF OutputLed::boundingRect() const { return {-8, -22, 76, 70}; }

void OutputLed::paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *)
{
    p->setRenderHint(QPainter::Antialiasing);
    const bool on = p_inputs_[0]->get_state() == State::ON;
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
