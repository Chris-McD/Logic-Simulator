// File: graphicscomponent.h
#pragma once
#include <qgraphicsitem.h>
#include "../basic-component.h"
#include "../utils.h"

class QtWire;
class CircuitScene;
class QtPin;

class QtComponent : public QGraphicsItem, public BasicComponent
{
public:
    enum { Type = UserType + 2 };

    QtComponent(BasicComponents kind, std::string label = "");
    ~QtComponent() override;

    QRectF boundingRect() const override;
    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override;
    QList<QtPin *> pins() const { return in_pins_ + out_pins_; }
    const QList<QtPin *> &inputPins() const  { return in_pins_; }
    const QList<QtPin *> &outputPins() const { return out_pins_; }

    // Shared with wires; 0 until the scene assigns one. Same ids as the
    // collab protocol, so logs and saved files line up with server traffic.
    qint64 id() const       { return id_; }
    void setId(qint64 id)   { id_ = id; }

    int type() const override { return Type; }
protected:
    QtPin* addInput(const QPointF &pos);
    QtPin* addOutput(const QPointF &pos);

    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;

    // Shared drawing helpers
    void drawLead(QPainter *p, const QPointF &a, const QPointF &b, State v) const;
    void drawSelection(QPainter *p, const QRectF &r) const;
    void drawLabel(QPainter *p, const QRectF &r) const;

    QPainterPath bodyPath() const;
    double inputLeadEnd() const;
    double outputLeadStart() const;

    QList<QtPin*> in_pins_;
    QList<QtPin*> out_pins_;
    qint64 id_ = 0;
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

    Direction direction() const { return dir_; }
    QtComponent *owner() const { return owner_; }

    State state() const { return state_; }
    void setValue(State v);

    void addWire(QtWire *w);
    void removeWire(QtWire *w);
    const QList<QtWire *> &wires() const { return wires_; }

    bool canConnectTo(const QtPin *other) const;
    void setHighlighted(bool on);

protected:
    void hoverEnterEvent(QGraphicsSceneHoverEvent *) override;
    void hoverLeaveEvent(QGraphicsSceneHoverEvent *) override;

private:
    Direction dir_;
    QtComponent *owner_;
    QList<QtWire *> wires_;
    State state_ = State::OFF;
    bool hover_ = false;
    bool highlight_ = false;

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
    qint64 id() const       { return id_; }
    void setId(qint64 id)   { id_ = id; }

    void updatePath();
    QPainterPath shape() const override;
    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override;

    // Orthogonal route from an output point a to an input point b.
    static QPainterPath route(const QPointF &a, const QPointF &b);

private:
    QtPin *from_;
    QtPin *to_;
    qint64 id_ = 0;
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
