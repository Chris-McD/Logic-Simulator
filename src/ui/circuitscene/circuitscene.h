/****************************************************************************
 *
 * @file circuitscene.h
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the CircuitScene class of the GUI.
 * Owns the circuit: draws the grid, handles drag-to-wire, deletion, and
 * propagates the simulation through the gates. Every edit of the circuit
 * goes through an undo stack.
 *
 ****************************************************************************/
#pragma once
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QHash>
#include <QList>
#include <QPainter>
#include <QString>
#include <QUndoStack>
#include <optional>
#include "core/circuit.h"
#include "core/subcircuit.h"
#include "ui/qtwrappers/facing.h"
#include "ui/qtwrappers/qtwrappers.h"

class QtCircuit;

class QGraphicsPathItem;

class CircuitSync;

class SubcircuitLibrary;

/*****************************************************************************
 * @brief The two pins a wire joins. Wires are identified by their pins
 *        because wire objects are destroyed and recreated by undo/redo.
 *****************************************************************************/
struct WireEnds
{
    QtPin* out = nullptr;
    QtPin* in = nullptr;
};

/*****************************************************************************
 * @brief CircuitScene Class. Graphic scene that owns the circuit and its
 *        drag/wire interaction.
 * @details
 * Combines QGraphicsScene with the Circuit base so it is both a Qt
 * graphics item container and a full simulator. Draws the grid background,
 * handles drag-to-wire and pin connections, deletion, and propagation of
 * the simulation through the gates.
 *
 * Undo/redo: the "user level" methods (addComponent, connectPins,
 * deleteSelected, clearCircuit, toggleSwitch, renameLabel) push a command
 * on the undo stack. The do* methods are the raw operations those commands
 * call; do not call them from UI code.
 *****************************************************************************/
class CircuitScene : public QGraphicsScene, public Circuit
{
    Q_OBJECT
public:
    /*************************************************************************
     * @brief CircuitScene constructor, creates the scene with a label
     * @param[in] label Label for the scene/circuit
     * @param[in] parent Parent object for the scene
     *************************************************************************/
    explicit CircuitScene(std::string label, QObject* parent = nullptr);
    /*************************************************************************
     * @brief CircuitScene destructor, clears the circuit before cleanup
     * @details
     * Runs resetCircuit() so the scheduler and nets are gone before the
     * base Circuit is destroyed.
     *************************************************************************/
    ~CircuitScene() override;

    /*************************************************************************
     * @brief The undo stack, for creating the Undo/Redo actions and a
     *        QUndoView. Use createUndoAction()/createRedoAction() on it.
     *************************************************************************/
    QUndoStack* undoStack() { return &undo_stk_; }

    // ----- Undoable edits (call these from the UI) -------------------------

    /*************************************************************************
     * @brief Places a component in the scene and in the simulation (undoable)
     * @param[in] c Component, the scene takes ownership
     * @param[in] pos Where to put it (snapped to the grid)
     *************************************************************************/
    void addComponent(QtComponent* c, const QPointF& pos);

    /*************************************************************************
     * @brief Wires an output pin to an input pin, either order (undoable)
     * @param[in] a First pin
     * @param[in] b Second pin
     * @return false if the pins can't be connected (same direction, same
     *         component, null). An input already wired is re-wired.
     *************************************************************************/
    bool connectPins(QtPin* a, QtPin* b);

    /*************************************************************************
     * @brief Deletes the selected wires and components (one undo step)
     *************************************************************************/
    void deleteSelected();

    /*************************************************************************
     * @brief Replaces the selected components with one subcircuit item
     * @param[in] name Name of the extracted definition
     * @return The definition used, so the caller can register it in a library;
     *         std::nullopt when no component was selected
     * @details
     * Selected switches/LEDs become the new item's input/output pins. The
     * whole collapse is a single undo macro: remove the components, add the
     * instance, and reattach the wires that crossed the selection boundary.
     *************************************************************************/
    std::optional<SubcircuitDef> createSubcircuit(const std::string& name);

    /*************************************************************************
     * @brief Replaces one instance's definition and marks it diverged
     *        (undoable, one step)
     * @param[in] instance The instance to edit
     * @param[in] def Replacement definition
     * @details
     * Redo applies the definition and sets the diverged flag; undo restores
     * the previous definition and flag. A diverged instance keeps its def
     * when a library definition edit fans out.
     *************************************************************************/
    void applyInstanceEdit(QtCircuit* instance, const SubcircuitDef& def);

    /*************************************************************************
     * @brief Replaces a library definition and rebuilds every non-diverged
     *        instance of that name (undoable, one step)
     * @param[in] name Name of the edited definition
     * @param[in] def Replacement definition
     * @param[in] library Library whose entry is replaced
     * @details
     * The targets are enumerated once when the edit is made; targets that
     * leave the scene before the undo are skipped. Diverged instances keep
     * their own definition.
     *************************************************************************/
    void applyDefinitionEdit(const std::string& name, const SubcircuitDef& def,
                             SubcircuitLibrary& library);

    /*************************************************************************
     * @brief Sets the session sync the definition fan-out notifies
     * @param[in] sync Session sync, or nullptr when not collaborating
     * @details
     * The fan-out command sends the library entry it replaces through
     * the session; the instance rebuilds travel through the
     * definitionChanged signal on their own.
     *************************************************************************/
    void setSync(CircuitSync* sync);

    /*************************************************************************
     * @brief Deletes everything (one undo step)
     *************************************************************************/
    void clearCircuit();

    // ----- Clipboard ---------------------------------------------------------

    /*************************************************************************
     * @brief Copies the selected components, and the wires between them,
     *        to the system clipboard
     * @details
     * Copy REPLACES the clipboard: when no component is selected (e.g. a
     * lone wire) the clipboard is cleared, so a following paste pastes
     * nothing instead of previously copied components.
     * @return false if no component was selected
     *************************************************************************/
    bool copySelection();

    /*************************************************************************
     * @brief Copies the selection, then deletes it (one undo step)
     *************************************************************************/
    void cutSelection();

    /*************************************************************************
     * @brief Pastes components copied by copySelection() (one undo step).
     *        The pasted items are offset from the originals and selected.
     *************************************************************************/
    void paste();

    /*************************************************************************
     * @brief Whether the clipboard holds components that paste() can use
     *************************************************************************/
    static bool canPaste();

    /*************************************************************************
     * @brief Flips a switch (undoable). Call this from the switch's click
     *        handler instead of changing the state directly.
     * @param[in] sw The switch component
     *************************************************************************/
    void toggleSwitch(QtSwitch* sw);

    /*************************************************************************
     * @brief Renames a component label (undoable). Call this once when the
     *        edit is finished, not on every keystroke.
     * @param[in] c Component
     * @param[in] text New label
     *************************************************************************/
    void renameLabel(QtComponent* c, const QString& text);

    /*************************************************************************
     * @brief Records a finished drag of one component (undoable)
     * @param[in] c Component, already at its new position
     * @param[in] before Where it was when the drag started
     *************************************************************************/
    void dragComponent(QtComponent* c, QPointF before);
    /*************************************************************************
     * @brief Turns a component to face a new direction (undoable)
     * @param[in] c Component
     * @param[in] f New facing
     *************************************************************************/
    void setFacing(QtComponent* c, Facing f);

    /*************************************************************************
     * @brief Changes how many inputs a component has (undoable)
     * @param[in] c Component
     * @param[in] n New input count, clamped to c's minInputs()..maxInputs()
     * @details
     * Wires on inputs that are removed are deleted, and come back on undo.
     *************************************************************************/
    void setInputCount(QtComponent* c, int n);

    /*************************************************************************
     * @brief Negates or un-negates one input of a component (undoable)
     * @param[in] c Component
     * @param[in] index Input index
     * @param[in] negated true to invert the input
     *************************************************************************/
    void setInputNegated(QtComponent* c, int index, bool negated);

    /*************************************************************************
     * @brief Deletes everything WITHOUT undo and wipes the undo history.
     *        Use for "new circuit" / "load file" and in the destructor.
     *************************************************************************/
    void resetCircuit();

    /*************************************************************************
     * @brief Every QtComponent in the scene (not their pins or wires)
     *************************************************************************/
    [[nodiscard]] QList<QtComponent*> components() const;

    /*************************************************************************
     * @brief Selects every selectable item in the scene (Ctrl+A)
     * @details
     * Sets the selected flag on all items carrying ItemIsSelectable, which
     * covers components and wires (including QtCircuit) but skips pins and
     * the wire preview. Selection is not undoable.
     *************************************************************************/
    void selectAllItems();

    // ----- Simulation control (not undoable) --------------------------------

    /*************************************************************************
     * @brief Where the simulation stands, for the status bar
     *************************************************************************/
    enum class SimStatus {
        SETTLED, ///< nothing changing, nothing waiting
        PENDING, ///< work queued: step or run to see it propagate
        UNSTABLE ///< settle() hit its pass limit (oscillation?)
    };

    /*************************************************************************
     * @brief Whether edits are simulated right away (default on)
     *************************************************************************/
    [[nodiscard]] bool autoRun() const { return auto_run_; }

    /*************************************************************************
     * @brief Turns AutoRun on or off. Turning it on runs the simulation.
     * @details
     * With AutoRun off, edits (adding, wiring, toggling a switch...) only
     * queue work and mark the scene pending; nothing propagates until
     * simulate() settles it, or stepSimulation() advances exactly one
     * scheduler pass per call.
     *************************************************************************/
    void setAutoRun(bool on);

    /*************************************************************************
     * @brief The component in the scene with this netId(), or nullptr
     *************************************************************************/
    [[nodiscard]] QtComponent* componentById(quint64 id) const
    {
        return by_id_.value(id);
    }

    // ----- Collaboration: what other people have selected -------------------

    /// A wire, named by the input pin it drives: (component id, pin index)
    using WireKey = QPair<quint64, int>;

    /*************************************************************************
     * @brief Replaces what another collaborator has selected. Those items
     *        are drawn in @p color and can't be selected or moved here.
     * @param[in] user Their id; an empty selection unlocks everything of theirs
     * @details
     * Locks are kept by id, not by item, so they still apply to components
     * and wires created later (remote edits, undo/redo). Anything we had
     * selected that they now hold is deselected.
     *************************************************************************/
    void setRemoteSelection(quint16 user, const QColor& color,
                            const QList<quint64>& comps,
                            const QList<WireKey>& wires);

    /*************************************************************************
     * @brief Unlocks everything (the session ended)
     *************************************************************************/
    void clearRemoteSelections();

    /*************************************************************************
     * @brief The wire driving an input pin, or nullptr
     *************************************************************************/
    [[nodiscard]] QtWire* wireAt(const WireKey& key) const;

    /*************************************************************************
     * @brief Runs the simulator until the circuit settles, then syncs pins
     * @return true if it settled, false if settle() hit its pass limit
     * @details
     * Calls settle() on the circuit, copies the committed net values back
     * onto the pins (so wires change colour), and repaints.
     *************************************************************************/
    bool simulate();

    /*************************************************************************
     * @brief Runs one simulation pass, then syncs pins
     * @return true if more work is waiting (not yet settled)
     *************************************************************************/
    bool stepSimulation();

    /*************************************************************************
     * @brief Puts every gate output, net and LED back to U
     * @details
     * Switches keep their positions and are driven again, so the circuit
     * recomputes from them: at once with AutoRun, or pass by pass with
     * Step; simulation time resets to 0. Not undoable: it changes
     * simulation state, not the circuit.
     *************************************************************************/
    void resetSimulation();

    [[nodiscard]] SimStatus simStatus() const { return sim_status_; }

    // ----- Raw operations, called by the undo commands only ----------------

    /*************************************************************************
     * @brief Puts a component in the scene and the simulation
     *************************************************************************/
    void doAddComponent(QtComponent* c, const QPointF& pos);

    /*************************************************************************
     * @brief Takes a component out of the scene WITHOUT deleting it. Its
     *        wires are deleted first.
     * @return The wires that were attached, so they can be recreated
     *************************************************************************/
    QList<WireEnds> doRemoveComponent(QtComponent* c);

    /*************************************************************************
     * @brief Creates a wire out -> in, replacing any wire already on in
     *************************************************************************/
    void doConnect(QtPin* out, QtPin* in);

    /*************************************************************************
     * @brief Deletes the wire out -> in if it exists
     *************************************************************************/
    void doDisconnect(QtPin* out, QtPin* in);

    /*************************************************************************
     * @brief Sets a switch state and re-runs the simulation
     *************************************************************************/
    void doToggleSwitch(QtSwitch* sw, State on);

    /*************************************************************************
     * @brief Sets a component label
     *************************************************************************/
    void doSetLabel(QtComponent* c, const QString& text);

    void doDragComponent(QtComponent* c, const QPointF& point);

    /*************************************************************************
     * @brief Sets a component's facing and re-routes its wires
     *************************************************************************/
    void doSetFacing(QtComponent* c, Facing f);

    /*************************************************************************
     * @brief Sets a component's input count. Wires on removed inputs are
     *        deleted first.
     * @return The wires that were deleted, so they can be recreated
     *************************************************************************/
    QList<WireEnds> doSetInputCount(QtComponent* c, int n);

    /*************************************************************************
     * @brief Sets whether one input is negated and re-runs the simulation
     *************************************************************************/
    void doSetInputNegated(QtComponent* c, int index, bool negated);

    /*************************************************************************
     * @brief Replaces a subcircuit instance's internal gates and re-runs the
     *        simulation. Not undoable.
     * @return false if the definition's port counts differ from the
     *         instance's (nothing changes then)
     *************************************************************************/
    bool doSetDefinition(QtCircuit* c, const SubcircuitDef& def);

signals:
    // Emitted by the raw operations above, so they fire for edits, undo,
    // redo, file loads and remote edits alike. Collaboration (circuitsync.h)
    // turns them into network ops.
    void componentAdded(QtComponent* c);
    void componentRemoved(quint64 id);
    void wireConnected(QtPin* out, QtPin* in);
    void wireDisconnected(QtPin* out, QtPin* in);
    void componentMoved(QtComponent* c);
    void labelChanged(QtComponent* c);
    void facingChanged(QtComponent* c);
    void inputsChanged(QtComponent* c);   // input count or negation
    void definitionChanged(QtCircuit* c); // subcircuit instance edited
    void switchChanged(QtSwitch* sw);
    void circuitReset();

    /*************************************************************************
     * @brief Emitted after any property of c changes (label, facing,
     *        inputs, negation), whether by an edit, undo or redo
     *************************************************************************/
    void componentChanged(QtComponent* c);

    /*************************************************************************
     * @brief Emitted after the simulation runs, steps, resets, or has work
     *        queued, and when AutoRun changes. Read simStatus() and time().
     *************************************************************************/
    void simulationChanged();
protected:
    /*************************************************************************
     * @brief Draws the background for the CircuitScene
     * @param[in] p Painter
     * @param[in] rect Rect
     *************************************************************************/
    void drawBackground(QPainter* p, const QRectF& rect) override;
    void mousePressEvent(QGraphicsSceneMouseEvent* e) override;
    void mouseMoveEvent(QGraphicsSceneMouseEvent* e) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent* e) override;
private:
    /*************************************************************************
     * @brief Fetches pin at the given scene position
     * @param[in] scenePos Clicked position
     * @return The pin at the position scenePos or nullptr.
     *************************************************************************/
    [[nodiscard]] QtPin* pinAt(const QPointF& scene_pos) const;

    /*************************************************************************
     * @brief Finds the wire joining two pins
     * @return The wire or nullptr
     *************************************************************************/
    QtWire* findWire(QtPin* out, QtPin* in) const;

    /*************************************************************************
     * @brief Updates the preview of where a wire will go
     * @param[in] scenePos Mouse position
     *************************************************************************/
    void updatePreview(const QPointF& scene_pos);
    void setTarget(QtPin* p);

    /*************************************************************************
     * @brief Queues every component and net so the whole circuit is
     *        recomputed
     *************************************************************************/
    void requeueAll();
    /*************************************************************************
     * @brief Called after every raw edit: simulates if AutoRun is on,
     *        otherwise just shows the queued state
     *************************************************************************/
    void afterEdit();

    /*************************************************************************
     * @brief Copies net values onto every pin, repaints, and announces it
     *************************************************************************/
    void refreshPins();

    /*************************************************************************
     * @brief deleteSelected() with the undo text given
     *************************************************************************/
    void deleteSelectedAs(const QString& undo_text);

    /*************************************************************************
     * @brief Makes a new, unplaced component of the right class for a kind
     *************************************************************************/
    static QtComponent* makeComponent(BasicComponents kind,
                                      const std::string& label);

    bool auto_run_ = true;
    SimStatus sim_status_ = SimStatus::SETTLED;
    QtPin* drag_pin_ = nullptr; // pin where the wire drag started
    QtPin* target_ = nullptr;   // valid pin under cursor while dragging
    QGraphicsPathItem* wire_preview_ = nullptr;
    QUndoStack undo_stk_;
    QHash<quint64, QtComponent*> by_id_; // components in the scene by netId()
    quint64 next_id_ = 0;                // low half of the next new netId()
    int paste_count_ = 0;                // pastes since the last copy
    struct RemoteSelection
    {
        QList<quint64> comps;
        QList<WireKey> wires;
    };
    QHash<quint16, RemoteSelection> remote_sel_; // user -> what they hold
    CircuitSync* sync_ = nullptr;                // session the fan-out notifies
    QHash<quint64, QColor> comp_lock_;           // locked component -> color
    QHash<WireKey, QColor> wire_lock_;           // locked wire -> color
    QHash<quint64, QPointF> drag_start_; // netId -> pos of each component
                                         // being dragged, at mouse press
};
