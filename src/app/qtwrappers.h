// File: graphicscomponent.h
#pragma once
#include <qgraphicsitem.h>
#include "../component.h"
#include "../pin.h"
#include "../net.h"
#include "../basic-component.h"
#include "../utils.h"

class QtWire;
class CircuitScene;
class QtComponent : public QGraphicsItem, public BasicComponent
{
public:
    QtComponent(BasicComponents kind, std::string label = "") : BasicComponent(kind, {}, {}, label) {}
    ~QtComponent() override;

    QRectF boundingRect() const override;
    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override;

    int type() const override { return Type; }
protected:
    Pin *addInput(const QPointF &pos);
    Pin *addOutput(const QPointF &pos);

    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;

    // Shared drawing helpers
    void drawLead(QPainter *p, const QPointF &a, const QPointF &b, State v) const;
    void drawSelection(QPainter *p, const QRectF &r) const;
    void drawLabel(QPainter *p, const QRectF &r) const;

    QPainterPath bodyPath() const;
    double inputLeadEnd() const;
    double outputLeadStart() const;
};

class QtPin : public QtComponent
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

    QtPin* from() const { return from_; }
    QtPin* to() const { return to_; }

    void updatePath();
    QPainterPath shape() const override;
    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override;

    // Orthogonal route from an output point a to an input point b.
    static QPainterPath route(const QPointF &a, const QPointF &b);

private:
    QtPin *from_;
    QtPin *to_;
};


// ---------------------------------------------------------------------------
// InputSwitch: click to toggle between 0 and 1. One output pin.
// ---------------------------------------------------------------------------
class InputSwitch : public QtComponent
{
public:
    explicit InputSwitch(std::string label);

    QRectF boundingRect() const override;
    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override;
    void evaluate() override;

    bool isOn() const { return m_on; }
    void setOn(bool on);
protected:
    void mousePressEvent(QGraphicsSceneMouseEvent *e) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *e) override;

private:
    static QRectF bodyRect() { return {0, 0, 40, 40}; }
    bool m_on = false;
    QPointF m_pressPos;
};

// ---------------------------------------------------------------------------
// OutputLed: lamp that lights when its single input is 1.
// ---------------------------------------------------------------------------
class OutputLed : public QtComponent
{
public:
    explicit OutputLed(std::string label);

    void evaluate() override;

    QRectF boundingRect() const override;
    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override;
};
