// File: qtled.h
#pragma once
#include "../qtcomponent.h"
#include "../qtpin/qtpin.h"


class QtLed : public QtComponent
{
public:
    explicit QtLed(std::string label);
    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override;
};

