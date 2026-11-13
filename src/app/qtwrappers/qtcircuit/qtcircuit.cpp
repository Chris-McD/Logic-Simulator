// File: qtcircuit.cpp
#include "qtcircuit.h"

QtCircuit::QtCircuit(std::string label)
    : QGraphicsItem
{
    setToolTip(QStringLiteral("Circuit"));
}
