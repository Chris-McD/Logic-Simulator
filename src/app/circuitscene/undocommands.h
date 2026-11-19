/****************************************************************************
 *
 * @file undocommands.h
 * @date 2026-11-03
 * @author Ninjune
 *
 * @details
 * QUndoCommand subclasses for every undoable edit of the CircuitScene:
 * add, remove, connect, disconnect, toggle switch, rename label, drag,
 * and the properties panel edits *facing, input count, input negation).
 *
 * Rules the commands follow:
 *  - They never touch scene internals; they only call the do* operations
 *    on CircuitScene.
 *  - They never keep a QtWire pointer (wires are destroyed and recreated).
 *    A wire is identified by the two pins it joins.
 *  - A component that is out of the scene is owned by the command that
 *    removed it, and is deleted by that command's destructor.
 *
 ****************************************************************************/
// File: undocommands.h
#pragma once
#include <QList>
#include <QPointF>
#include <QString>
#include <QUndoCommand>

#include "circuitscene.h"

/*****************************************************************************
 * @brief Adds a component to the scene. Owns the component until the first
 *        redo, and again whenever the add is undone.
 *****************************************************************************/
class AddComponentCommand : public QUndoCommand
{
public:
    AddComponentCommand(CircuitScene *scene, QtComponent *comp,
                        const QPointF &pos);
    ~AddComponentCommand() override;

    void undo() override;
    void redo() override;
private:
    CircuitScene *scene;
    QtComponent *comp;
    QPointF pos;
    bool owned; // true while the component is outside the scene
};

/*****************************************************************************
 * @brief Removes a component and every wire attached to it. Undo puts the
 *        same component object back and recreates the wires.
 *****************************************************************************/
class RemoveComponentCommand : public QUndoCommand
{
public:
    RemoveComponentCommand(CircuitScene *scene, QtComponent *comp);
    ~RemoveComponentCommand() override;

    void undo() override;
    void redo() override;
private:
    CircuitScene *scene;
    QtComponent *comp;
    QPointF pos;
    QList<WireEnds> wires; // wires that were attached when removed
    bool owned;            // true while the component is outside the scene
};

/*****************************************************************************
 * @brief Wires an output pin to an input pin. If the input was already
 *        driven, the old wire is remembered and restored on undo.
 *****************************************************************************/
class ConnectCommand : public QUndoCommand
{
public:
    /// @param replacedOut Output pin that used to drive @p in, or nullptr
    ConnectCommand(CircuitScene *scene, QtPin *out, QtPin *in,
                   QtPin *replacedOut);

    void undo() override;
    void redo() override;

private:
    CircuitScene *scene;
    QtPin *out;
    QtPin *in;
    QtPin *replacedOut;
};

/*****************************************************************************
 * @brief Removes one wire (used when a wire is selected and deleted). Undo
 *        recreates it.
 *****************************************************************************/
class DisconnectCommand : public QUndoCommand
{
public:
    DisconnectCommand(CircuitScene *scene, QtPin *out, QtPin *in);

    void undo() override;
    void redo() override;

private:
    CircuitScene *scene;
    QtPin *out;
    QtPin *in;
};

/*****************************************************************************
 * @brief Changes the state of a switch.
 *****************************************************************************/
class ToggleSwitchCommand : public QUndoCommand
{
public:
    ToggleSwitchCommand(CircuitScene *scene, QtSwitch *sw, State before);

    void undo() override;
    void redo() override;
private:
    CircuitScene *scene;
    QtSwitch *sw;
    State before;
};

/*****************************************************************************
 * @brief Changes the label of a component.
 *****************************************************************************/
class RenameLabelCommand : public QUndoCommand
{
public:
    RenameLabelCommand(CircuitScene *scene, QtComponent *comp,
                       const QString &before, const QString &after);

    void undo() override;
    void redo() override;
private:
    CircuitScene *scene;
    QtComponent *comp;
    QString before;
    QString after;
};

/*****************************************************************************
 * @brief Drags a QtComponent from one position to another.
 *****************************************************************************/
class DragCommand : public QUndoCommand
{
public:
    DragCommand(CircuitScene *scene, QtComponent *comp,
                       const QPointF &before, const QPointF &after);

    void undo() override;
    void redo() override;
private:
    CircuitScene *scene;
    QtComponent *comp;
    QPointF before;
    QPointF after;
};


/*****************************************************************************
 * @brief Turns a component to face a new direction.
 *****************************************************************************/
class SetFacingCommand : public QUndoCommand
{
public:
    SetFacingCommand(CircuitScene *scene, QtComponent *comp,
                     Facing before, Facing after);

    void undo() override;
    void redo() override;
private:
    CircuitScene *scene;
    QtComponent *comp;
    Facing before;
    Facing after;
};

/*****************************************************************************
 * @brief Changes how many inputs a component has. When inputs are removed,
 *        their wires and negation flags are remembered and restored on undo.
 *****************************************************************************/
class SetInputCountCommand : public QUndoCommand
{
public:
    SetInputCountCommand(CircuitScene *scene, QtComponent *comp,
                         int before, int after);

    void undo() override;
    void redo() override;
private:
    CircuitScene *scene;
    QtComponent *comp;
    int before;
    int after;
    QList<WireEnds> wires;  // wires on the removed inputs
    QList<bool> negated;    // negation of the removed inputs, from index after
};

/*****************************************************************************
 * @brief Negates or un-negates one input of a component.
 *****************************************************************************/
class SetInputNegatedCommand : public QUndoCommand
{
public:
    SetInputNegatedCommand(CircuitScene *scene, QtComponent *comp,
                           int index, bool negated);

    void undo() override;
    void redo() override;
private:
    CircuitScene *scene;
    QtComponent *comp;
    int index;
    bool negated;
};
