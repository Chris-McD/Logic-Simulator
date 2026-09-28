// File: graphicscomponent.h
#pragma once
#include <qgraphicsitem.h>
#include "../component.h"
#include "../pin.h"
#include "../net.h"

class QtComponent : public QGraphicsItem, public Component { };
class QtPin : public QGraphicsItem, public Pin { };
class QtWire : public QGraphicsItem
{

};
