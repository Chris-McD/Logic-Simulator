// File: qtpin.h
#pragma once
#include "../qtcomponent.h"


class QtPin : public QGraphicsItem
{
public:
    enum Direction { Input, Output };
    enum { Type = UserType + 1 };

    QtPin(Direction dir, QtComponent *owner, const QPointF &pos, int index);

    int type() const override { return Type; }
    QRectF boundingRect() const override;
    QPainterPath shape() const override;
    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override;

    Direction direction() const { return dir_; }
    QtComponent *owner() const { return owner_; }
    int index() const { return index_; }       // position in owner's in/out pin list

    // The simulator net on this pin (output: the net it drives,
    // input: the net it reads, or its private floating net).
    Net *net() const;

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
    int index_;
    QList<QtWire *> wires_;
    State state_ = State::OFF;
    bool hover_ = false;
    bool highlight_ = false;

};
