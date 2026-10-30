// File: qtwire.h
#pragma once
#include "../qtpin/qtpin.h"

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
