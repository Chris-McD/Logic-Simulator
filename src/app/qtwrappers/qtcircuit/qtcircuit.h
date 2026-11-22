// File: qtcircuit.h
#pragma once
#include "../qtcomponent.h"


class QtCircuit : public QtComponent
{
public:
    enum { Type = UserType + 4 };
    QtCircuit(Circuit* c, std::string label);

    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override;

    QRectF boundingRect() const override { return {-8, -22, 76, 70}; }
protected:
    void mousePressEvent(QGraphicsSceneMouseEvent *e) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *e) override;
private:
    static QRectF bodyRect() { return {0, 0, 40, 40}; }
};
