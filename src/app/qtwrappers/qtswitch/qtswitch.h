// File: qtswitch.h
#pragma once
#include "../qtpin/qtpin.h"


class QtSwitch : public QtComponent
{
public:
    explicit QtSwitch(std::string label);
    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override;
protected:
    void mousePressEvent(QGraphicsSceneMouseEvent *e) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *e) override;
private:
    static QRectF bodyRect() { return {0, 0, 40, 40}; }
    QPointF pressPos_;
};
