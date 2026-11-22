// File: qtcircuit.cpp
#include "qtcircuit.h"
#include "../../../circuit.h"


// circuit: variable number of ins/outs
QtCircuit::QtCircuit(Circuit* c)
    : QtComponent(c, c->label())
{
    c->outputs().size() // TODO: create the object based on this
    
    for(const QPointF& pos : in_pos)
        addInput(pos);

    for(const QPointF& pos : out_pos)
        addOutput(pos);

}

