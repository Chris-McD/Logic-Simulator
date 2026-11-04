/****************************************************************************
 *
 * @file undocommands.cpp
 * @date 2026-11-03
 *
 * @details
 * Implementation of the undo commands declared in undocommands.h.
 *
 ****************************************************************************/
// File: undocommands.cpp
#include "undocommands.h"

#include <QObject> // QObject::tr for command texts

// ---------------------------------------------------------------------------
// AddComponentCommand
// ---------------------------------------------------------------------------
AddComponentCommand::AddComponentCommand(CircuitScene *scene, QtComponent *comp,
                                         const QPointF &pos)
    : scene(scene), comp(comp), pos(pos), owned(true)
{
    setText(QObject::tr("Add component"));
}

AddComponentCommand::~AddComponentCommand()
{
    if (owned)
        delete comp;
}

void AddComponentCommand::redo()
{
    scene->doAddComponent(comp, pos);
    owned = false;
}

void AddComponentCommand::undo()
{
    scene->doRemoveComponent(comp); // later commands were already undone
    owned = true;
}

// ---------------------------------------------------------------------------
// RemoveComponentCommand
// ---------------------------------------------------------------------------
RemoveComponentCommand::RemoveComponentCommand(CircuitScene *scene,
                                               QtComponent *comp)
    : scene(scene), comp(comp), owned(false)
{
    setText(QObject::tr("Delete component"));
}

RemoveComponentCommand::~RemoveComponentCommand()
{
    if (owned)
        delete comp;
}

void RemoveComponentCommand::redo()
{
    pos = comp->pos();
    wires = scene->doRemoveComponent(comp);
    owned = true;
}

void RemoveComponentCommand::undo()
{
    // The component first, so its pins exist again, then its wires. The far
    // end of every wire still exists: commands are undone newest-first, so
    // whatever removed it was already undone.
    scene->doAddComponent(comp, pos);
    owned = false;
    for (const WireEnds &e : wires)
        scene->doConnect(e.out, e.in);
}

// ---------------------------------------------------------------------------
// ConnectCommand
// ---------------------------------------------------------------------------
ConnectCommand::ConnectCommand(CircuitScene *scene, QtPin *out, QtPin *in,
                               QtPin *replacedOut)
    : scene(scene), out(out), in(in), replacedOut(replacedOut)
{
    setText(QObject::tr("Connect pins"));
}

void ConnectCommand::redo()
{
    scene->doConnect(out, in);
}

void ConnectCommand::undo()
{
    if (replacedOut)
        scene->doConnect(replacedOut, in); // swaps the old wire back in
    else
        scene->doDisconnect(out, in);
}

// ---------------------------------------------------------------------------
// DisconnectCommand
// ---------------------------------------------------------------------------
DisconnectCommand::DisconnectCommand(CircuitScene *scene, QtPin *out,
                                     QtPin *in)
    : scene(scene), out(out), in(in)
{
    setText(QObject::tr("Delete wire"));
}

void DisconnectCommand::redo()
{
    scene->doDisconnect(out, in);
}

void DisconnectCommand::undo()
{
    scene->doConnect(out, in);
}

// ---------------------------------------------------------------------------
// ToggleSwitchCommand
// ---------------------------------------------------------------------------
ToggleSwitchCommand::ToggleSwitchCommand(CircuitScene *scene, QtSwitch *sw,
                                         State before)
    : scene(scene), sw(sw), before(before)
{
    setText(QObject::tr("Toggle switch"));
}

void ToggleSwitchCommand::redo()
{
    scene->doToggleSwitch(sw, before == State::ON ? State::OFF : State::ON);
}

void ToggleSwitchCommand::undo()
{
    scene->doToggleSwitch(sw, before);
}

// ---------------------------------------------------------------------------
// RenameLabelCommand
// ---------------------------------------------------------------------------
RenameLabelCommand::RenameLabelCommand(CircuitScene *scene, QtComponent *comp,
                                       const QString &before,
                                       const QString &after)
    : scene(scene), comp(comp), before(before), after(after)
{
    setText(QObject::tr("Rename \"%1\" to \"%2\"").arg(before, after));
}

void RenameLabelCommand::redo()
{
    scene->doSetLabel(comp, after);
}

void RenameLabelCommand::undo()
{
    scene->doSetLabel(comp, before);
}

// ---------------------------------------------------------------------------
// DragCommand
// save the before position on mousepress, call the dragcommand on mouserelease 
// w/ the after command & redo should do nothing
// ---------------------------------------------------------------------------
DragCommand::DragCommand(CircuitScene *scene, QtComponent *comp,
                                       const QPointF &before,
                                       const QPointF &after)
    : scene(scene), comp(comp), before(before), after(after)
{
    setText(QObject::tr("Drag Component"));
}

void DragCommand::redo()
{
    scene->doDragComponent(comp, after);
}

void DragCommand::undo()
{
    scene->doDragComponent(comp, before);
}
