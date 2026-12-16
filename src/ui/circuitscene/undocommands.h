/****************************************************************************
 *
 * @file undocommands.h
 * @date 2026-11-03
 * @author Ninjune
 *
 * @details
 * QUndoCommand subclasses for every undoable edit of the CircuitScene:
 * add, remove, connect, disconnect, toggle switch, rename label, drag,
 * the properties panel edits *facing, input count, input negation), and
 * subcircuit definition edits (instance and library fan-out).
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
#pragma once
#include <QList>
#include <QPointF>
#include <QString>
#include <QUndoCommand>
#include <string>
#include "ui/circuitscene/circuitscene.h"
#include "ui/subcircuit/subcircuitlibrary.h"

class CircuitSync;

/*****************************************************************************
 * @brief Adds a component to the scene. Owns the component until the first
 *        redo, and again whenever the add is undone.
 *****************************************************************************/
class AddComponentCommand : public QUndoCommand
{
public:
    AddComponentCommand(CircuitScene* scene, QtComponent* comp,
                        const QPointF& pos);
    ~AddComponentCommand() override;

    void undo() override;
    void redo() override;
private:
    CircuitScene* scene_;
    QtComponent* comp_;
    QPointF pos_;
    bool owned_ {true}; // true while the component is outside the scene
};

/*****************************************************************************
 * @brief Removes a component and every wire attached to it. Undo puts the
 *        same component object back and recreates the wires.
 *****************************************************************************/
class RemoveComponentCommand : public QUndoCommand
{
public:
    RemoveComponentCommand(CircuitScene* scene, QtComponent* comp);
    ~RemoveComponentCommand() override;

    void undo() override;
    void redo() override;
private:
    CircuitScene* scene_;
    QtComponent* comp_;
    QPointF pos_;
    QList<WireEnds> wires_; // wires that were attached when removed
    bool owned_ {false};    // true while the component is outside the scene
};

/*****************************************************************************
 * @brief Wires an output pin to an input pin. If the input was already
 *        driven, the old wire is remembered and restored on undo.
 *****************************************************************************/
class ConnectCommand : public QUndoCommand
{
public:
    /// @param scene Scene the wire is made in
    /// @param out Output pin the wire starts at
    /// @param in Input pin the wire drives
    /// @param replaced_out Output pin that used to drive @p in, or nullptr
    ConnectCommand(CircuitScene* scene, QtPin* out, QtPin* in,
                   QtPin* replaced_out);

    void undo() override;
    void redo() override;
private:
    CircuitScene* scene_;
    QtPin* out_;
    QtPin* in_;
    QtPin* replaced_out_;
};

/*****************************************************************************
 * @brief Removes one wire (used when a wire is selected and deleted). Undo
 *        recreates it.
 *****************************************************************************/
class DisconnectCommand : public QUndoCommand
{
public:
    DisconnectCommand(CircuitScene* scene, QtPin* out, QtPin* in);

    void undo() override;
    void redo() override;
private:
    CircuitScene* scene_;
    QtPin* out_;
    QtPin* in_;
};

/*****************************************************************************
 * @brief Changes the state of a switch.
 *****************************************************************************/
class ToggleSwitchCommand : public QUndoCommand
{
public:
    ToggleSwitchCommand(CircuitScene* scene, QtSwitch* sw, State before);

    void undo() override;
    void redo() override;
private:
    CircuitScene* scene_;
    QtSwitch* sw_;
    State before_;
};

/*****************************************************************************
 * @brief Changes the label of a component.
 *****************************************************************************/
class RenameLabelCommand : public QUndoCommand
{
public:
    RenameLabelCommand(CircuitScene* scene, QtComponent* comp,
                       const QString& before, const QString& after);

    void undo() override;
    void redo() override;
private:
    CircuitScene* scene_;
    QtComponent* comp_;
    QString before_;
    QString after_;
};

/*****************************************************************************
 * @brief Drags a QtComponent from one position to another.
 *****************************************************************************/
class DragCommand : public QUndoCommand
{
public:
    DragCommand(CircuitScene* scene, QtComponent* comp, const QPointF& before,
                const QPointF& after);

    void undo() override;
    void redo() override;
private:
    CircuitScene* scene_;
    QtComponent* comp_;
    QPointF before_;
    QPointF after_;
};


/*****************************************************************************
 * @brief Turns a component to face a new direction.
 *****************************************************************************/
class SetFacingCommand : public QUndoCommand
{
public:
    SetFacingCommand(CircuitScene* scene, QtComponent* comp, Facing before,
                     Facing after);

    void undo() override;
    void redo() override;
private:
    CircuitScene* scene_;
    QtComponent* comp_;
    Facing before_;
    Facing after_;
};

/*****************************************************************************
 * @brief Changes how many inputs a component has. When inputs are removed,
 *        their wires and negation flags are remembered and restored on undo.
 *****************************************************************************/
class SetInputCountCommand : public QUndoCommand
{
public:
    SetInputCountCommand(CircuitScene* scene, QtComponent* comp, int before,
                         int after);

    void undo() override;
    void redo() override;
private:
    CircuitScene* scene_;
    QtComponent* comp_;
    int before_;
    int after_;
    QList<WireEnds> wires_; // wires on the removed inputs
    QList<bool> negated_;   // negation of the removed inputs, from index after
};

/*****************************************************************************
 * @brief Negates or un-negates one input of a component.
 *****************************************************************************/
class SetInputNegatedCommand : public QUndoCommand
{
public:
    SetInputNegatedCommand(CircuitScene* scene, QtComponent* comp, int index,
                           bool negated);

    void undo() override;
    void redo() override;
private:
    CircuitScene* scene_;
    QtComponent* comp_;
    int index_;
    bool negated_;
};

/*****************************************************************************
 * @brief Applies a subcircuit definition edit, in two modes:
 *        instance mode replaces one instance's definition and marks it
 *        diverged; definition mode replaces the library entry and rebuilds
 *        every non-diverged instance of that name.
 * @details
 * Instances are recorded by netId, never by pointer: a target that left the
 * scene is looked up at apply/undo time and skipped when missing. A target
 * that is diverged keeps its own definition. The definition fan-out is
 * pushed as one macro, so the whole rebuild undoes in a single step.
 *****************************************************************************/
class ApplySubcircuitEdit : public QUndoCommand
{
public:
    /*************************************************************************
     * @brief One instance a definition edit may rebuild
     *************************************************************************/
    struct Target
    {
        quint64 id = 0;        ///< netId of the instance
        SubcircuitDef def;     ///< definition it carried before the edit
        bool diverged = false; ///< its diverged flag before the edit
    };

    /*************************************************************************
     * @brief Instance mode: edits one instance
     * @param[in] scene Scene the instance lives in
     * @param[in] instance_id netId of the instance being edited
     * @param[in] old_def Definition the instance carried before the edit
     * @param[in] old_diverged Its diverged flag before the edit
     * @param[in] new_def Replacement definition
     *************************************************************************/
    ApplySubcircuitEdit(CircuitScene* scene, quint64 instance_id,
                        const SubcircuitDef& old_def, bool old_diverged,
                        const SubcircuitDef& new_def);

    /*************************************************************************
     * @brief Definition mode: edits the library entry and its fan-out
     * @param[in] scene Scene the instances live in
     * @param[in] library Library whose entry is replaced
     * @param[in] lib_name Name of the edited definition
     * @param[in] old_lib_def Library entry before the edit
     * @param[in] old_lib_def_existed Whether the name was in the library
     * @param[in] targets Instances of that name, recorded up front
     * @param[in] new_def Replacement definition
     * @param[in] sync Session the library entry is shared with, or nullptr
     *************************************************************************/
    ApplySubcircuitEdit(CircuitScene* scene, SubcircuitLibrary* library,
                        const std::string& lib_name,
                        const SubcircuitDef& old_lib_def,
                        bool old_lib_def_existed, const QList<Target>& targets,
                        const SubcircuitDef& new_def,
                        CircuitSync* sync = nullptr);

    void undo() override;
    void redo() override;
private:
    enum class Mode { Instance, Definition };

    /*************************************************************************
     * @brief Looks an instance up by its recorded id
     * @return The instance, or nullptr when it left the scene
     *************************************************************************/
    [[nodiscard]] QtCircuit* find(quint64 id) const;

    Mode mode_;
    CircuitScene* scene_;
    SubcircuitLibrary* library_ = nullptr; ///< definition mode only
    std::string lib_name_;                 ///< definition mode only
    SubcircuitDef old_lib_def_;            ///< definition mode only
    bool old_lib_def_existed_ = false;     ///< definition mode only
    QList<Target> targets_;                ///< definition mode only
    CircuitSync* sync_ = nullptr;          ///< definition mode only
    quint64 instance_id_ = 0;              ///< instance mode only
    SubcircuitDef old_def_;                ///< instance mode only
    bool old_diverged_ = false;            ///< instance mode only
    SubcircuitDef new_def_;
};
