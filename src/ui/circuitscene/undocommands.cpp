/****************************************************************************
 *
 * @file undocommands.cpp
 * @date 2026-11-03
 *
 * @details
 * Implementation of the undo commands declared in undocommands.h.
 *
 ****************************************************************************/
#include "ui/circuitscene/undocommands.h"
#include <QObject> // QObject::tr for command texts
#include <utility>
#include "ui/circuitsync/circuitsync.h"
#include "ui/qtwrappers/qtcircuit/qtcircuit.h"

// ---------------------------------------------------------------------------
// AddComponentCommand
// ---------------------------------------------------------------------------
AddComponentCommand::AddComponentCommand(CircuitScene* scene, QtComponent* comp,
                                         const QPointF& pos)
    : scene_(scene), comp_(comp), pos_(pos)
{
    setText(QObject::tr("Add component"));
}

AddComponentCommand::~AddComponentCommand()
{
    if (owned_)
        delete comp_;
}

void AddComponentCommand::redo()
{
    scene_->doAddComponent(comp_, pos_);
    owned_ = false;
}

void AddComponentCommand::undo()
{
    scene_->doRemoveComponent(comp_); // later commands were already undone
    owned_ = true;
}

// ---------------------------------------------------------------------------
// RemoveComponentCommand
// ---------------------------------------------------------------------------
RemoveComponentCommand::RemoveComponentCommand(CircuitScene* scene,
                                               QtComponent* comp)
    : scene_(scene), comp_(comp)
{
    setText(QObject::tr("Delete component"));
}

RemoveComponentCommand::~RemoveComponentCommand()
{
    if (owned_)
        delete comp_;
}

void RemoveComponentCommand::redo()
{
    pos_ = comp_->pos();
    wires_ = scene_->doRemoveComponent(comp_);
    owned_ = true;
}

void RemoveComponentCommand::undo()
{
    // The component first, so its pins exist again, then its wires. The far
    // end of every wire still exists: commands are undone newest-first, so
    // whatever removed it was already undone.
    scene_->doAddComponent(comp_, pos_);
    owned_ = false;
    for (const WireEnds& e : wires_)
        scene_->doConnect(e.out, e.in);
}

// ---------------------------------------------------------------------------
// ConnectCommand
// ---------------------------------------------------------------------------
// out/in/replaced_out are semantic pin roles
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
ConnectCommand::ConnectCommand(CircuitScene* scene, QtPin* out, QtPin* in,
                               QtPin* replaced_out)
    : scene_(scene), out_(out), in_(in), replaced_out_(replaced_out)
{
    setText(QObject::tr("Connect pins"));
}

void ConnectCommand::redo()
{
    scene_->doConnect(out_, in_);
}

void ConnectCommand::undo()
{
    if (replaced_out_)
        scene_->doConnect(replaced_out_, in_); // swaps the old wire back in
    else
        scene_->doDisconnect(out_, in_);
}

// ---------------------------------------------------------------------------
// DisconnectCommand
// ---------------------------------------------------------------------------
// out/in are semantic pin roles
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
DisconnectCommand::DisconnectCommand(CircuitScene* scene, QtPin* out, QtPin* in)
    : scene_(scene), out_(out), in_(in)
{
    setText(QObject::tr("Delete wire"));
}

void DisconnectCommand::redo()
{
    scene_->doDisconnect(out_, in_);
}

void DisconnectCommand::undo()
{
    scene_->doConnect(out_, in_);
}

// ---------------------------------------------------------------------------
// ToggleSwitchCommand
// ---------------------------------------------------------------------------
ToggleSwitchCommand::ToggleSwitchCommand(CircuitScene* scene, QtSwitch* sw,
                                         State before)
    : scene_(scene), sw_(sw), before_(before)
{
    setText(QObject::tr("Toggle switch"));
}

void ToggleSwitchCommand::redo()
{
    scene_->doToggleSwitch(sw_, before_ == State::ON ? State::OFF : State::ON);
}

void ToggleSwitchCommand::undo()
{
    scene_->doToggleSwitch(sw_, before_);
}

// ---------------------------------------------------------------------------
// RenameLabelCommand
// ---------------------------------------------------------------------------
RenameLabelCommand::RenameLabelCommand(CircuitScene* scene, QtComponent* comp,
                                       const QString& before,
                                       const QString& after)
    : scene_(scene), comp_(comp), before_(before), after_(after)
{
    setText(QObject::tr(R"(Rename "%1" to "%2")").arg(before, after));
}

void RenameLabelCommand::redo()
{
    scene_->doSetLabel(comp_, after_);
}

void RenameLabelCommand::undo()
{
    scene_->doSetLabel(comp_, before_);
}

// ---------------------------------------------------------------------------
// DragCommand
// save the before position on mousepress, call the dragcommand on mouserelease
// w/ the after command & redo should do nothing
// ---------------------------------------------------------------------------
DragCommand::DragCommand(CircuitScene* scene, QtComponent* comp,
                         // before/after are undo positions
                         // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
                         const QPointF& before, const QPointF& after)
    : scene_(scene), comp_(comp), before_(before), after_(after)
{
    setText(QObject::tr("Drag Component"));
}

void DragCommand::redo()
{
    scene_->doDragComponent(comp_, after_);
}

void DragCommand::undo()
{
    scene_->doDragComponent(comp_, before_);
}

// ---------------------------------------------------------------------------
// SetFacingCommand
// ---------------------------------------------------------------------------
SetFacingCommand::SetFacingCommand(
    CircuitScene* scene, QtComponent* comp,
    // before/after are undo facings
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    Facing before, Facing after)
    : scene_(scene), comp_(comp), before_(before), after_(after)
{
    setText(QObject::tr("Turn component to %1").arg(facingName(after)));
}

void SetFacingCommand::redo()
{
    scene_->doSetFacing(comp_, after_);
}

void SetFacingCommand::undo()
{
    scene_->doSetFacing(comp_, before_);
}

// ---------------------------------------------------------------------------
// SetInputCountCommand
// ---------------------------------------------------------------------------
SetInputCountCommand::SetInputCountCommand(
    CircuitScene* scene,
    // before/after are undo counts
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    QtComponent* comp, int before, int after)
    : scene_(scene), comp_(comp), before_(before), after_(after)
{
    setText(QObject::tr("Set inputs to %1").arg(after));
}

void SetInputCountCommand::redo()
{
    // Remember the negation of inputs about to go, so undo can restore it.
    negated_.clear();
    for (int i = after_; i < before_; ++i)
        negated_ << comp_->isInputNegated(i);

    wires_ = scene_->doSetInputCount(comp_, after_);
}

void SetInputCountCommand::undo()
{
    // Inputs first, so the pins exist again, then their negation and wires.
    // The far end of every wire still exists: commands are undone
    // newest-first.
    scene_->doSetInputCount(comp_, before_);
    for (int i = 0; i < negated_.size(); ++i)
        if (negated_[i])
            scene_->doSetInputNegated(comp_, after_ + i, true);
    for (const WireEnds& e : wires_)
        scene_->doConnect(e.out, e.in);
}

// ---------------------------------------------------------------------------
// SetInputNegatedCommand
// ---------------------------------------------------------------------------
SetInputNegatedCommand::SetInputNegatedCommand(CircuitScene* scene,
                                               QtComponent* comp, int index,
                                               bool negated)
    : scene_(scene), comp_(comp), index_(index), negated_(negated)
{
    setText(negated ? QObject::tr("Negate input %1").arg(index + 1)
                    : QObject::tr("Un-negate input %1").arg(index + 1));
}

void SetInputNegatedCommand::redo()
{
    scene_->doSetInputNegated(comp_, index_, negated_);
}

void SetInputNegatedCommand::undo()
{
    scene_->doSetInputNegated(comp_, index_, !negated_);
}

// ---------------------------------------------------------------------------
// ApplySubcircuitEdit
// ---------------------------------------------------------------------------
ApplySubcircuitEdit::ApplySubcircuitEdit(CircuitScene* scene,
                                         quint64 instance_id,
                                         SubcircuitDef old_def,
                                         bool old_diverged,
                                         SubcircuitDef new_def)
    : mode_(Mode::INSTANCE),
      scene_(scene),
      instance_id_(instance_id),
      old_def_(std::move(old_def)),
      old_diverged_(old_diverged),
      new_def_(std::move(new_def))
{
    setText(QObject::tr("Edit subcircuit instance"));
}

ApplySubcircuitEdit::ApplySubcircuitEdit(
    CircuitScene* scene, SubcircuitLibrary* library, std::string lib_name,
    SubcircuitDef old_lib_def, bool old_lib_def_existed,
    const QList<Target>& targets, SubcircuitDef new_def, CircuitSync* sync)
    : mode_(Mode::DEFINITION),
      scene_(scene),
      library_(library),
      lib_name_(std::move(lib_name)),
      old_lib_def_(std::move(old_lib_def)),
      old_lib_def_existed_(old_lib_def_existed),
      targets_(targets),
      sync_(sync),
      new_def_(std::move(new_def))
{
    setText(QObject::tr("Edit subcircuit definition"));
}

QtCircuit* ApplySubcircuitEdit::find(quint64 id) const
{
    // The instance may be gone: its id is all that was recorded, so a
    // missing lookup is a skipped target, never a crash.
    return dynamic_cast<QtCircuit*>(scene_->componentById(id));
}

void ApplySubcircuitEdit::redo()
{
    if (mode_ == Mode::DEFINITION)
    {
        library_->set(new_def_);
        // The library entry itself goes out as a LIBRARY_SET; the instance
        // rebuilds below sync through definitionChanged like any instance
        // edit
        if (sync_)
            sync_->sendLibrarySet(new_def_);
        for (const Target& t : targets_)
        {
            QtCircuit* c = find(t.id);
            // A diverged instance keeps its own definition; a deleted one
            // is skipped.
            if (!c || c->diverged())
                continue;
            scene_->doSetDefinition(c, new_def_);
        }
        return;
    }

    QtCircuit* c = find(instance_id_);
    if (!c)
        return;
    if (scene_->doSetDefinition(c, new_def_))
        c->setDiverged(true);
}

void ApplySubcircuitEdit::undo()
{
    if (mode_ == Mode::DEFINITION)
    {
        if (old_lib_def_existed_)
            library_->set(old_lib_def_);
        else
            library_->remove(lib_name_);
        for (const Target& t : targets_)
        {
            QtCircuit* c = find(t.id);
            // Mirror redo: diverged targets were never rebuilt, deleted ones
            // are gone.
            if (!c || c->diverged())
                continue;
            if (scene_->doSetDefinition(c, t.def))
                c->setDiverged(t.diverged);
        }
        return;
    }

    QtCircuit* c = find(instance_id_);
    if (!c)
        return;
    if (scene_->doSetDefinition(c, old_def_))
        c->setDiverged(old_diverged_);
}
