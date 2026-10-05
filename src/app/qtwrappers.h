// File: graphicscomponent.h
#pragma once
#include <qgraphicsitem.h>
#include "../component.h"
#include "../pin.h"
#include "../net.h"
#include "../gate.h"
#include "../utils.h"

class QtWire;
class QtComponent : public QGraphicsItem, public Component 
{
public:
    QtComponent(std::string label) : Component({}, {}, label, State::U) {}
    ~QtComponent() override;

    int type() const override { return Type; }

    const QList<Pin *> &inputs() const { return p_inputs_; }
    const QList<Pin *> &outputs() const { return p_outputs_; }
    QList<Pin *> pins() const { return m_inputs + m_outputs; }

    // Compute outputs from current input values.
    virtual void evaluate() = 0;

    void setLabel(const QString &l) { m_label = l; update(); }
    QString label() const { return m_label; }

protected:
    Pin *addInput(const QPointF &pos);
    Pin *addOutput(const QPointF &pos);

    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;

    // Shared drawing helpers
    void drawLead(QPainter *p, const QPointF &a, const QPointF &b, bool v) const;
    void drawSelection(QPainter *p, const QRectF &r) const;
    void drawLabel(QPainter *p, const QRectF &r) const;
};

class QtPin : public QGraphicsItem
{
public:
    enum Direction { Input, Output };
    enum { Type = UserType + 1 };

    QtPin(Direction dir, QtComponent *owner, const QPointF &pos);

    int type() const override { return Type; }
    QRectF boundingRect() const override;
    QPainterPath shape() const override;
    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override;

    Direction direction() const { return m_dir; }
    QtComponent *owner() const { return m_owner; }

    State state() const { return m_state; }
    void setValue(State v);

    void addWire(QtWire *w);
    void removeWire(QtWire *w);
    const QList<QtWire *> &wires() const { return m_wires; }

    bool canConnectTo(const QtPin *other) const;
    void setHighlighted(bool on);

protected:
    void hoverEnterEvent(QGraphicsSceneHoverEvent *) override;
    void hoverLeaveEvent(QGraphicsSceneHoverEvent *) override;

private:
    Direction m_dir;
    QtComponent *m_owner;
    QList<QtWire *> m_wires;
    State m_state = State::OFF;
    bool m_hover = false;
    bool m_highlight = false;

};

// A wire always runs from an output pin to an input pin and is drawn
// with orthogonal (Manhattan) routing. Its colour follows the signal.
class QtWire : public QGraphicsPathItem
{
public:
    enum { Type = UserType + 3 };

    QtWire(QtPin *from, QtPin *to);
    ~QtWire() override;

    int type() const override { return Type; }

    QtPin* from() const { return m_from; }
    QtPin* to() const { return m_to; }

    void updatePath();
    QPainterPath shape() const override;
    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override;

    // Orthogonal route from an output point a to an input point b.
    static QPainterPath route(const QPointF &a, const QPointF &b);

private:
    QtPin *m_from;
    QtPin *m_to;
};
