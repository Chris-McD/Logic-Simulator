/****************************************************************************
 *
 * @file circuitscene.cpp
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the CircuitScene class implementation of the GUI.
 * Draws the grid background, handles drag-to-wire and pin connections,
 * deletion, and propagates the simulation through the gates. Every edit
 * of the circuit goes through an undo stack.
 *
 ****************************************************************************/
#include <QClipboard>
#include <QGraphicsView>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMainWindow>
#include <QMimeData>
#include <QRandomGenerator>
#include <QSignalBlocker>
#include <QStatusBar>
#include <cmath>
#include <map>
#include <memory>
#include <utility>
#include "core/utils.h"
#include "ui/circuitscene/undocommands.h"
#include "ui/circuitview/circuitview.h"
#include "ui/qtwrappers/qtcircuit/qtcircuit.h"
#include "ui/qtwrappers/qtport/qtport.h"
#include "ui/subcircuit/subcircuitlibrary.h"


/*****************************************************************************
 * @brief CircuitScene constructor, creates the scene with a label
 * @param[in] label Label for the scene/circuit
 * @param[in] parent Parent object for the scene
 *****************************************************************************/
CircuitScene::CircuitScene(std::string label, QObject* parent)
    : QGraphicsScene(parent), Circuit(std::move(label))
{
    setSceneRect(-2000, -2000, 4000, 4000);
    setBackgroundBrush(Theme::BACKGROUND);
}

/*****************************************************************************
 * @brief CircuitScene destructor, clears the circuit before cleanup
 * @details
 * Runs resetCircuit() so the scheduler and nets are gone before the base
 * Circuit is destroyed (this destructor runs before the Circuit base is
 * destroyed).
 *****************************************************************************/
CircuitScene::~CircuitScene()
{
    // Delete the items while the scheduler and nets still exist (this
    // destructor runs before the Circuit base is destroyed). Nobody needs
    // to hear about the edits of a scene that is going away.
    const QSignalBlocker quiet(this);
    resetCircuit();
}

/*****************************************************************************
 * @brief CircuitScene components() returns every QtComponent in the scene
 * @return List of QtComponent in the scene, excluding pins and wires
 *****************************************************************************/
QList<QtComponent*> CircuitScene::components() const
{
    QList<QtComponent*> comps;
    for (QGraphicsItem* it : items())
        if (auto* c = dynamic_cast<QtComponent*>(it))
            comps << c;
    return comps;
}

/*****************************************************************************
 * @brief CircuitScene selectAllItems selects every selectable scene item
 * @details
 * Components (including QtCircuit) and wires carry ItemIsSelectable, while
 * pins and the wire preview do not. Selection is a plain Qt state change, so
 * it does not push a command on the undo stack.
 *****************************************************************************/
void CircuitScene::selectAllItems()
{
    for (QGraphicsItem* it : items())
        if (it->flags() & QGraphicsItem::ItemIsSelectable)
            it->setSelected(true);
}

/*****************************************************************************
 * @brief CircuitScene requeueAll queues every component and net so the
 *        whole circuit is recomputed
 *****************************************************************************/
void CircuitScene::requeueAll()
{
    for (QtComponent* c : components())
        c->queueAll(p_scheduler_);
}


// ===========================================================================
// Undoable edits (UI level)
// ===========================================================================

/*****************************************************************************
 * @brief CircuitScene addComponent places a component in the scene and in
 *        the simulation (undoable)
 * @param[in] c Component, the scene takes ownership
 * @param[in] pos Where to put it (snapped to the grid)
 *****************************************************************************/
void CircuitScene::addComponent(QtComponent* c, const QPointF& pos)
{
    if (!c)
        return;
    undo_stk_.push(new AddComponentCommand(this, c, pos));
}

/*****************************************************************************
 * @brief CircuitScene connectPins wires an output pin to an input pin (either
 *        order), undoable
 * @param[in] a First pin
 * @param[in] b Second pin
 * @return false if the pins can't be connected (same direction, same
 *         component, null). An input already wired is re-wired.
 *****************************************************************************/
bool CircuitScene::connectPins(QtPin* a, QtPin* b)
{
    if (!a || !a->canConnectTo(b))
        return false;

    QtPin* out = a->direction() == QtPin::OUTPUT ? a : b;
    QtPin* in = a->direction() == QtPin::INPUT ? a : b;

    // An input can only be driven by one wire. Remember who drove it so
    // undo can put that wire back.
    QtPin* replaced_out = nullptr;
    const QList<QtWire*> old = in->wires();
    if (!old.isEmpty())
        replaced_out = old.first()->from();

    if (replaced_out == out)
        return true; // already wired exactly like this, nothing to undo

    undo_stk_.push(new ConnectCommand(this, out, in, replaced_out));
    return true;
}

/*****************************************************************************
 * @brief CircuitScene deleteSelected deletes the selected wires and
 *        components as a single undo step
 *****************************************************************************/
void CircuitScene::deleteSelected()
{
    deleteSelectedAs(tr("Delete selection"));
}

/*****************************************************************************
 * @brief CircuitScene deleteSelectedAs deletes the selection as one undo
 *        step with the given text ("Delete selection", "Cut")
 *****************************************************************************/
void CircuitScene::deleteSelectedAs(const QString& undo_text)
{
    // Collect first: the commands delete the items we are looking at.
    // Wires are remembered by their pins, never by pointer.
    QList<WireEnds> wires;
    QList<QtComponent*> comps;

    for (QGraphicsItem* it : selectedItems())
    {
        if (auto* w = qgraphicsitem_cast<QtWire*>(it))
            wires << WireEnds {w->from(), w->to()};
        else if (auto* c = dynamic_cast<QtComponent*>(it))
            comps << c;
    }

    if (wires.isEmpty() && comps.isEmpty())
        return;

    undo_stk_.beginMacro(undo_text);

    // Components first: each one takes its own wires with it.
    for (QtComponent* c : comps)
        undo_stk_.push(new RemoveComponentCommand(this, c));

    // Then the selected wires that are still there (the ones attached to a
    // removed component are already gone).
    for (const WireEnds& e : wires)
        if (findWire(e.out, e.in))
            undo_stk_.push(new DisconnectCommand(this, e.out, e.in));

    undo_stk_.endMacro();
}

/*****************************************************************************
 * @brief CircuitScene createSubcircuit collapses the selection into one item
 * @param[in] name Name of the extracted definition
 * @return The definition used, or nullopt if nothing was selected
 *****************************************************************************/
std::optional<SubcircuitDef> CircuitScene::createSubcircuit(
    const std::string& name)
{
    QList<QtComponent*> comps;
    QList<WireEnds> selected_wires;
    for (QGraphicsItem* it : selectedItems())
    {
        if (auto* w = qgraphicsitem_cast<QtWire*>(it))
            selected_wires << WireEnds {w->from(), w->to()};
        else if (auto* c = dynamic_cast<QtComponent*>(it))
            comps << c;
    }
    if (comps.isEmpty())
        return std::nullopt;

    std::vector<SelectedComponent> selected;
    QPointF centre;
    for (QtComponent* c : comps)
    {
        selected.push_back(SelectedComponent {static_cast<Component*>(c),
                                              c->pos().x(), c->pos().y()});
        centre += c->pos();
    }
    centre /= (float)comps.size();

    // A selected subcircuit instance embeds its definition instead of
    // degrading to a stub: the provider hands extract() a clone of each
    // QtCircuit's definition.
    std::map<BasicComponent*, std::unique_ptr<SubcircuitDef>> embedded;
    for (QtComponent* c : comps)
        if (auto* circuit = dynamic_cast<QtCircuit*>(c))
            embedded[c] =
                std::make_unique<SubcircuitDef>(circuit->definition().clone());
    const Subcircuit::NestedProvider nested_provider =
        [&embedded](BasicComponent* bc) -> const SubcircuitDef* {
        const auto found = embedded.find(bc);
        return found == embedded.end() ? nullptr : found->second.get();
    };

    // Read the net graph while the selection is still intact.
    Extraction ex = extract_definition(selected, name, nested_provider);

    undo_stk_.beginMacro(tr("Create subcircuit"));

    // Internal wires are disconnected first, so undo only recreates them
    // after the components on both ends have been put back. Wires on the
    // boundary are deleted with their selected component and come back via
    // the ConnectCommands below.
    for (const WireEnds& e : selected_wires)
        if (e.out && e.in && e.out->owner() && e.in->owner() &&
            comps.contains(e.out->owner()) && comps.contains(e.in->owner()) &&
            findWire(e.out, e.in))
            undo_stk_.push(new DisconnectCommand(this, e.out, e.in));

    for (QtComponent* c : comps)
        undo_stk_.push(new RemoveComponentCommand(this, c));

    auto* circuit = new QtCircuit(ex.def);
    undo_stk_.push(new AddComponentCommand(this, circuit, centre));

    for (const BoundaryWire& bw : ex.boundary)
    {
        QtComponent* outside = nullptr;
        for (QtComponent* c : components())
            if (static_cast<Component*>(c) == bw.outside)
            {
                outside = c;
                break;
            }
        if (!outside)
            continue;

        // An input port is a load on the boundary net (the outside driver
        // feeds it); an output port is the driver (the outside load reads it).
        QtPin* sub_pin = bw.isOutput ? circuit->outputPin(bw.subPinIndex)
                                     : circuit->inputPin(bw.subPinIndex);
        QtPin* out = bw.isOutput ? sub_pin : outside->outputPin(bw.outsidePin);
        QtPin* in = bw.isOutput ? outside->inputPin(bw.outsidePin) : sub_pin;
        if (out && in)
            undo_stk_.push(new ConnectCommand(this, out, in, nullptr));
    }

    undo_stk_.endMacro();
    return ex.def;
}

/*****************************************************************************
 * @brief CircuitScene applyInstanceEdit replaces one instance's definition
 *        and marks it diverged (undoable)
 * @param[in] instance The instance to edit
 * @param[in] def Replacement definition
 *****************************************************************************/
void CircuitScene::applyInstanceEdit(QtCircuit* instance,
                                     const SubcircuitDef& def)
{
    if (!instance)
        return;
    undo_stk_.push(new ApplySubcircuitEdit(this, instance->netId(),
                                           instance->definition(),
                                           instance->diverged(), def));
}

/*****************************************************************************
 * @brief CircuitScene applyDefinitionEdit replaces a library definition and
 *        rebuilds every non-diverged instance of that name (undoable)
 * @param[in] name Name of the edited definition
 * @param[in] def Replacement definition
 * @param[in] library Library whose entry is replaced
 *****************************************************************************/
void CircuitScene::applyDefinitionEdit(const std::string& name,
                                       const SubcircuitDef& def,
                                       SubcircuitLibrary& library)
{
    // Enumerate the fan-out targets once, by id: pointers could dangle by
    // the time the command undoes.
    QList<ApplySubcircuitEdit::Target> targets;
    for (QtComponent* c : components())
        if (auto* circuit = dynamic_cast<QtCircuit*>(c);
            circuit && circuit->definition().name == name)
            targets.append(ApplySubcircuitEdit::Target {
                circuit->netId(), circuit->definition(), circuit->diverged()});

    const bool existed = library.contains(name);
    const SubcircuitDef old_lib_def =
        existed ? library.get(name)->clone() : SubcircuitDef();

    // One macro so the whole fan-out undoes as a single step.
    undo_stk_.beginMacro(tr("Edit subcircuit definition"));
    undo_stk_.push(new ApplySubcircuitEdit(this, &library, name, old_lib_def,
                                           existed, targets, def, sync_));
    undo_stk_.endMacro();
}

/*****************************************************************************
 * @brief CircuitScene setSync sets the session the definition fan-out
 *        notifies
 *****************************************************************************/
void CircuitScene::setSync(CircuitSync* sync)
{
    sync_ = sync;
}

/*****************************************************************************
 * @brief CircuitScene clearCircuit deletes everything as a single undo step
 *****************************************************************************/
void CircuitScene::clearCircuit()
{
    const QList<QtComponent*> comps = components();
    if (comps.isEmpty())
        return;

    undo_stk_.beginMacro(tr("Clear circuit"));
    for (QtComponent* c : comps)
        undo_stk_.push(new RemoveComponentCommand(this, c));
    undo_stk_.endMacro();
}

// ----- Clipboard
// -------------------------------------------------------------- The clipboard
// holds JSON under a private MIME type:
//   { "components": [ { kind, label, pos:[x,y], facing, inputs,
//                       negated:[i...], on } ... ],
//     "wires": [ { from:[comp,pin], to:[comp,pin] } ... ] }
// Component indices refer to the "components" array. Only wires with both
// ends on copied components are kept.

namespace
{
const QString K_CLIPBOARD_MIME =
    QStringLiteral("application/x-logicsim-components");

/*****************************************************************************
 * @brief The library of the CircuitView showing this scene, or nullptr when
 *        the scene is shown nowhere
 * @details paste() rebuilds QTCIRCUIT entries from it, mirroring
 *          MainWindow::makeSubcircuit's library lookup.
 *****************************************************************************/
const SubcircuitLibrary* libraryOf(const CircuitScene& scene)
{
    for (QGraphicsView* view : scene.views())
        if (auto* circuit_view = dynamic_cast<CircuitView*>(view))
            return &circuit_view->library();
    return nullptr;
}

/*****************************************************************************
 * @brief Shows a status hint in the window's status bar
 * @details The scene has no status channel of its own, so the hint travels
 *          through the view showing the scene to its window (the run-011
 *          Copy-hint convention). Nothing happens when no window shows it.
 *****************************************************************************/
void showSceneHint(const CircuitScene& scene, const QString& text)
{
    for (QGraphicsView* view : scene.views())
        if (auto* win = qobject_cast<QMainWindow*>(view->window()))
        {
            win->statusBar()->showMessage(text);
            return;
        }
}
} // namespace

/*****************************************************************************
 * @brief CircuitScene copySelection puts the selected components and the
 *        wires between them on the clipboard
 * @return false if no component was selected
 *****************************************************************************/
bool CircuitScene::copySelection()
{
    QList<QtComponent*> comps;
    for (QGraphicsItem* it : selectedItems())
        // Boundary ports share the QTCIRCUIT kind with instances but are
        // structural level furniture: they never enter the clipboard.
        if (auto* c = dynamic_cast<QtComponent*>(it);
            c != nullptr && dynamic_cast<QtPort*>(c) == nullptr)
            comps << c;
    if (comps.isEmpty())
    {
        // Copy REPLACES the clipboard: a component-less selection (e.g. a
        // lone wire) clears it instead of leaving stale components that a
        // following paste would resurrect (QA D2).
        QGuiApplication::clipboard()->clear();
        return false;
    }

    QHash<const QtComponent*, int> index;
    QJsonArray jcomps;
    for (int i = 0; i < comps.size(); ++i)
    {
        const QtComponent* c = comps[i];
        index[c] = i;

        QJsonArray negated;
        for (int p = 0; p < int(c->inputPins().size()); ++p)
            if (c->isInputNegated(p))
                negated.append(p);

        jcomps.append(QJsonObject {
            {"kind", int(c->kind())},
            {"label", QString::fromStdString(c->label())},
            {"pos", QJsonArray {c->pos().x(), c->pos().y()}},
            {"facing", int(c->facing())},
            {"inputs", int(c->inputPins().size())},
            {"negated", negated},
            {"on", c->get_state() == State::ON},
        });
    }

    QJsonArray jwires;
    for (const QtComponent* c : comps)
        for (const QtPin* out : c->outputPins())
            for (const QtWire* w : out->wires())
            {
                const QtComponent* dst = w->to()->owner();
                if (!index.contains(dst))
                    continue;
                jwires.append(QJsonObject {
                    {"from", QJsonArray {index[c], out->index()}},
                    {"to", QJsonArray {index[dst], w->to()->index()}},
                });
            }

    auto* mime = new QMimeData;
    mime->setData(
        K_CLIPBOARD_MIME,
        QJsonDocument(QJsonObject {{"components", jcomps}, {"wires", jwires}})
            .toJson(QJsonDocument::Compact));
    QGuiApplication::clipboard()->setMimeData(mime);
    paste_count_ = 0;
    return true;
}

/*****************************************************************************
 * @brief CircuitScene cutSelection copies the selection, then deletes it
 *****************************************************************************/
void CircuitScene::cutSelection()
{
    copySelection();
    deleteSelectedAs(tr("Cut"));
    paste_count_ = -1; // the first paste after a cut goes where the cut was
}

/*****************************************************************************
 * @brief CircuitScene canPaste tells whether the clipboard holds components
 *****************************************************************************/
bool CircuitScene::canPaste()
{
    const QMimeData* mime = QGuiApplication::clipboard()->mimeData();
    return mime && mime->hasFormat(K_CLIPBOARD_MIME);
}

/*****************************************************************************
 * @brief CircuitScene paste adds the clipboard's components and wires as
 *        one undo step, offset from where they were copied, and selects them
 *****************************************************************************/
void CircuitScene::paste()
{
    const QMimeData* mime = QGuiApplication::clipboard()->mimeData();
    if (!mime || !mime->hasFormat(K_CLIPBOARD_MIME))
        return;
    const QJsonObject root =
        QJsonDocument::fromJson(mime->data(K_CLIPBOARD_MIME)).object();
    const QJsonArray jcomps = root["components"].toArray();
    if (jcomps.isEmpty())
        return;

    ++paste_count_;
    const QPointF offset(paste_count_ * Theme::GRID_SIZE * 2,
                         paste_count_ * Theme::GRID_SIZE * 2);

    undo_stk_.beginMacro(tr("Paste"));
    clearSelection();

    const SubcircuitLibrary* library = libraryOf(*this);
    bool skipped_definition = false;
    QList<QtComponent*> built;
    for (const QJsonValueConstRef& v : jcomps)
    {
        const QJsonObject e = v.toObject();
        const int kind_val = e["kind"].toInt(-1);
        if (kind_val < 0 || kind_val > int(BasicComponents::ODD_PARITY))
        {
            built.append(nullptr);
            continue;
        }
        const auto kind = BasicComponents(kind_val);
        const std::string label = e["label"].toString().toStdString();

        QtComponent* c;
        if (kind == BasicComponents::QTCIRCUIT)
        {
            // Instances rebuild from the library by label, mirroring
            // MainWindow::makeSubcircuit; a definition deleted or renamed
            // after the copy is skipped; the wire loop tolerates nullptr.
            const SubcircuitDef* def = library ? library->get(label) : nullptr;
            if (!def)
            {
                built.append(nullptr);
                skipped_definition = true;
                continue;
            }
            c = new QtCircuit(*def);
        }
        else if (kind == BasicComponents::SWITCH)
            c = new QtSwitch(label);
        else if (kind == BasicComponents::LED)
            c = new QtLed(label);
        else
            c = new QtGate(kind, label);

        const int facing = e["facing"].toInt();
        if (facing >= 0 && facing <= int(Facing::NORTH))
            c->setFacing(
                Facing(facing)); // before adding, so pins start in place

        const QJsonArray pos = e["pos"].toArray();
        addComponent(c, QPointF(pos[0].toDouble(), pos[1].toDouble()) + offset);

        const int inputs = e["inputs"].toInt(int(c->inputPins().size()));
        // A subcircuit's pins come from its definition, never from the
        // clipboard (mirrors CircuitSync::applyRemoteInputs).
        if (inputs != int(c->inputPins().size()) &&
            kind != BasicComponents::QTCIRCUIT)
            setInputCount(c, inputs);
        for (const QJsonValueConstRef& n : e["negated"].toArray())
            if (c->canNegateInputs() && n.toInt() < int(c->inputPins().size()))
                setInputNegated(c, n.toInt(), true);
        if (e["on"].toBool())
            if (auto* sw = dynamic_cast<QtSwitch*>(c))
                toggleSwitch(sw);

        c->setSelected(true);
        built.append(c);
    }

    for (const QJsonValue v : root["wires"].toArray())
    {
        const QJsonArray from = v["from"].toArray();
        const QJsonArray to = v["to"].toArray();
        const QtComponent* a = built.value(from[0].toInt(-1));
        const QtComponent* b = built.value(to[0].toInt(-1));
        if (!a || !b)
            continue;
        QtPin* out = a->outputPin(from[1].toInt());
        QtPin* in = b->inputPin(to[1].toInt());
        if (out && in)
            connectPins(out, in);
    }

    undo_stk_.endMacro();

    if (skipped_definition)
        showSceneHint(*this,
                      tr("Subcircuit missing from library; entry skipped"));
}

/*****************************************************************************
 * @brief CircuitScene toggleSwitch flips a switch, undoable
 * @param[in] sw The switch component
 *****************************************************************************/
void CircuitScene::toggleSwitch(QtSwitch* sw)
{
    if (!sw)
        return;
    const State before = sw->get_state();
    undo_stk_.push(new ToggleSwitchCommand(this, sw, before));
}

/*****************************************************************************
 * @brief CircuitScene renameLabel renames a component label, undoable
 * @param[in] c Component
 * @param[in] text New label
 *****************************************************************************/
void CircuitScene::renameLabel(QtComponent* c, const QString& text)
{
    if (!c)
        return;
    const QString before = QString::fromStdString(c->label());
    if (before == text)
        return;
    undo_stk_.push(new RenameLabelCommand(this, c, before, text));
}

void CircuitScene::dragComponent(QtComponent* c, QPointF before)
{
    if (!c)
        return;
    if (before == c->pos())
        return;
    undo_stk_.push(new DragCommand(this, c, before, c->pos()));
}

/*****************************************************************************
 * @brief CircuitScene setFacing turns a component, undoable
 * @param[in] c Component
 * @param[in] f New facing
 *****************************************************************************/
void CircuitScene::setFacing(QtComponent* c, Facing f)
{
    if (!c || c->facing() == f)
        return;
    undo_stk_.push(new SetFacingCommand(this, c, c->facing(), f));
}

/*****************************************************************************
 * @brief CircuitScene setInputCount changes a component's input count,
 *        undoable
 * @param[in] c Component
 * @param[in] n New count, clamped to the component's allowed range
 *****************************************************************************/
void CircuitScene::setInputCount(QtComponent* c, int n)
{
    if (!c)
        return;
    n = qBound(c->minInputs(), n, c->maxInputs());
    const int before = int(c->inputPins().size());
    if (n == before)
        return;
    undo_stk_.push(new SetInputCountCommand(this, c, before, n));
}

/*****************************************************************************
 * @brief CircuitScene setInputNegated negates one input, undoable
 * @param[in] c Component
 * @param[in] index Input index
 * @param[in] negated true to invert the input
 *****************************************************************************/
void CircuitScene::setInputNegated(QtComponent* c, int index, bool negated)
{
    if (!c || !c->canNegateInputs())
        return;
    if (index < 0 || index >= int(c->inputPins().size()))
        return;
    if (c->isInputNegated(index) == negated)
        return;
    undo_stk_.push(new SetInputNegatedCommand(this, c, index, negated));
}

/*****************************************************************************
 * @brief CircuitScene resetCircuit deletes everything with no undo and
 *        wipes the undo history
 * @details
 * For "new circuit", "load file" and the destructor. The history has to go
 * too: its commands point at objects that are about to disappear.
 *****************************************************************************/
void CircuitScene::resetCircuit()
{
    p_scheduler_->clear();
    undo_stk_.clear(); // deletes components held by commands
    const QList<QtComponent*> comps = components();
    by_id_.clear();
    qDeleteAll(comps); // each one deletes its own wires
    emit circuitReset();
}


// ===========================================================================
// Collaboration: other people's selections
// ===========================================================================

void CircuitScene::setRemoteSelection(quint16 user, const QColor& color,
                                      const QList<quint64>& comps,
                                      const QList<WireKey>& wires)
{
    // Unlock what they held before, then lock what they hold now, and only
    // touch the items whose lock changed
    const RemoteSelection old = remote_sel_.take(user);
    for (quint64 id : old.comps)
        comp_lock_.remove(id);
    for (const WireKey& k : old.wires)
        wire_lock_.remove(k);

    if (!comps.isEmpty() || !wires.isEmpty())
        remote_sel_.insert(user, {comps, wires});
    for (quint64 id : comps)
        comp_lock_.insert(id, color);
    for (const WireKey& k : wires)
        wire_lock_.insert(k, color);

    for (quint64 id : old.comps + comps)
        if (QtComponent* c = componentById(id))
            c->setRemoteLock(comp_lock_.value(id));
    for (const WireKey& k : old.wires + wires)
        if (QtWire* w = wireAt(k))
            w->setRemoteLock(wire_lock_.value(k));
}

void CircuitScene::clearRemoteSelections()
{
    for (const quint16 user : remote_sel_.keys())
        setRemoteSelection(user, {}, {}, {});
}

QtWire* CircuitScene::wireAt(const WireKey& key) const
{
    const QtComponent* c = componentById(key.first);
    const QtPin* in = c ? c->inputPin(key.second) : nullptr;
    return in && !in->wires().isEmpty() ? in->wires().first() : nullptr;
}

// ===========================================================================
// Raw operations (called by the undo commands)
// ===========================================================================

/*****************************************************************************
 * @brief CircuitScene doAddComponent places a component in the scene and in
 *        the simulation
 * @param[in] c Component, the scene takes ownership
 * @param[in] pos Where to put it (snapped to the grid)
 *****************************************************************************/
void CircuitScene::doAddComponent(QtComponent* c, const QPointF& pos)
{
    // New components get an id no other collaborator will pick: a random
    // number per run in the high half, a counter in the low half
    if (c->netId() == 0)
    {
        static const quint64 RUN_PREFIX =
            quint64(QRandomGenerator::global()->generate() | 1u) << 32;
        c->setNetId(RUN_PREFIX | ++next_id_);
    }
    by_id_.insert(c->netId(), c);

    addItem(c);
    c->setPos(pos); // snapped by QtComponent::itemChange
    c->setRemoteLock(comp_lock_.value(c->netId()));

    // Join the scene's scheduler and queue the first evaluation.
    c->attachScheduler(p_scheduler_);
    c->queueAll(p_scheduler_);
    afterEdit();
    emit componentAdded(c);
}

/*****************************************************************************
 * @brief CircuitScene doRemoveComponent takes a component out of the scene
 *        without deleting it
 * @param[in] c Component. Ownership passes to the caller (the undo command).
 * @return The wires that were attached to it, so they can be recreated
 *****************************************************************************/
QList<WireEnds> CircuitScene::doRemoveComponent(QtComponent* c)
{
    // Record and collect the wires on all of the component's pins. A wire
    // joins two different components, so it shows up only once here.
    QList<WireEnds> ends;
    QList<QtWire*> wires;

    for (QtPin* p : c->pins())
    {
        for (QtWire* w : p->wires())
        {
            wires << w;
            ends << WireEnds {w->from(), w->to()};
        }
    }

    // The scheduler holds raw pointers to queued components and nets. Throw
    // the queues away BEFORE deleting anything they might point at.
    p_scheduler_->clear();

    qDeleteAll(wires); // unlinks the nets of the loads
    removeItem(c);     // the pins go with it; the component stays alive

    // Loads that lost their driver must see the change: recompute everything.
    by_id_.remove(c->netId());
    requeueAll();
    afterEdit();
    emit componentRemoved(c->netId());
    return ends;
}

/*****************************************************************************
 * @brief CircuitScene doConnect creates a wire out -> in
 * @param[in] from Output pin
 * @param[in] to Input pin; any wire already on it is replaced
 *****************************************************************************/
void CircuitScene::doConnect(QtPin* from, QtPin* to)
{
    // An input can only be driven by one wire: replace any existing one.
    const QList<QtWire*> old = to->wires();
    qDeleteAll(old);

    // The QtWire constructor registers itself with both pins, and the input
    // pin then points its component at the output pin's Net.
    auto* wire = new QtWire(from, to);
    addItem(wire);
    wire->setRemoteLock(wire_lock_.value({to->owner()->netId(), to->index()}));

    // The net did not change value, so nothing would wake the load up on
    // its own. Queue it by hand.
    p_scheduler_->schedule_eval(to->owner());
    afterEdit();
    emit wireConnected(from, to);
}

/*****************************************************************************
 * @brief CircuitScene doDisconnect deletes the wire out -> in if it exists
 * @param[in] from Output pin
 * @param[in] to Input pin
 *****************************************************************************/
void CircuitScene::doDisconnect(QtPin* from, QtPin* to)
{
    QtWire* w = findWire(from, to);
    if (!w)
        return;

    p_scheduler_->clear();
    delete w;

    // The load lost its driver: recompute everything.
    requeueAll();
    afterEdit();
    emit wireDisconnected(from, to);
}

/*****************************************************************************
 * @brief Sets a switch state and re-runs the
 *        simulation
 * @param[in] sw The switch component
 * @param[in] on New state
 *****************************************************************************/
void CircuitScene::doToggleSwitch(QtSwitch* sw, State on)
{
    sw->set(on);
    sw->queueAll(p_scheduler_);
    afterEdit();
    emit switchChanged(sw);
}

/*****************************************************************************
 * @brief CircuitScene doSetLabel sets a component label
 * @param[in] c Component
 * @param[in] text New label
 *****************************************************************************/
void CircuitScene::doSetLabel(QtComponent* c, const QString& text)
{
    c->setLabel(text);
    emit labelChanged(c);
    emit componentChanged(c);
}

bool CircuitScene::doSetDefinition(QtCircuit* c, const SubcircuitDef& def)
{
    if (!c || !c->rebuild(def))
        return false;
    // rebuild() only queues the new inner gates: AutoRun runs them right
    // away so pin states and wire colours follow, Manual leaves the work
    // queued for Step/Run
    afterEdit();
    emit definitionChanged(c);
    emit componentChanged(c);
    return true;
}

void CircuitScene::doDragComponent(QtComponent* c, const QPointF& point)
{
    c->setPos(point);
    c->update();
    emit componentMoved(c);
}

/*****************************************************************************
 * @brief CircuitScene doSetFacing turns a component
 * @param[in] c Component
 * @param[in] f New facing
 * @details
 * Only the drawing changes; the simulation is untouched. QtComponent
 * re-routes the wires on its pins.
 *****************************************************************************/
void CircuitScene::doSetFacing(QtComponent* c, Facing f)
{
    c->setFacing(f);
    c->update();
    emit facingChanged(c);
    emit componentChanged(c);
}

/*****************************************************************************
 * @brief CircuitScene doSetInputCount changes how many inputs a component has
 * @param[in] c Component
 * @param[in] n New input count
 * @return The wires that were on inputs n and above, now deleted
 * @details
 * Same pattern as doRemoveComponent: record the doomed wires, drop the
 * scheduler queues (they hold raw pointers), delete the wires, change the
 * component, then recompute everything.
 *****************************************************************************/
QList<WireEnds> CircuitScene::doSetInputCount(QtComponent* c, int n)
{
    QList<WireEnds> ends;
    QList<QtWire*> doomed;

    const auto ins = c->inputPins();
    for (int i = n; i < int(ins.size()); ++i)
        for (QtWire* w : ins[i]->wires())
        {
            doomed << w;
            ends << WireEnds {w->from(), w->to()};
        }

    p_scheduler_->clear();
    qDeleteAll(doomed);  // unlinks the nets of the loads
    c->setInputCount(n); // pins beyond n are parked, not deleted

    requeueAll();
    afterEdit();
    emit inputsChanged(c);
    emit componentChanged(c);
    return ends;
}

/*****************************************************************************
 * @brief CircuitScene doSetInputNegated negates one input of a component
 * @param[in] c Component
 * @param[in] index Input index
 * @param[in] negated true to invert the input
 *****************************************************************************/
void CircuitScene::doSetInputNegated(QtComponent* c, int index, bool negated)
{
    c->setInputNegated(index, negated);
    c->queueAll(p_scheduler_); // the nets did not change; wake c by hand
    afterEdit();
    c->update(); // draw or erase the bubble
    emit inputsChanged(c);
    emit componentChanged(c);
}

/*****************************************************************************
 * @brief CircuitScene findWire finds the wire joining two pins
 * @param[in] from Output pin
 * @param[in] to Input pin
 * @return The wire or nullptr
 *****************************************************************************/
// from/to are semantic pin roles
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QtWire* CircuitScene::findWire(QtPin* from, QtPin* to) const
{
    for (QtWire* w : from->wires())
        if (w->to() == to)
            return w;
    return nullptr;
}

// ===========================================================================
// Simulation control
// ===========================================================================

/*****************************************************************************
 * @brief CircuitScene afterEdit runs the simulation after an edit if AutoRun
 *        is on; otherwise the edit's work stays queued for Run/Step
 *****************************************************************************/
void CircuitScene::afterEdit()
{
    if (auto_run_)
    {
        simulate();
        return;
    }
    sim_status_ = SimStatus::PENDING;
    refreshPins(); // show what changed at once (a switch's own net, say)
}

/*****************************************************************************
 * @brief CircuitScene refreshPins copies net values onto the pins so leads
 *        and wires change colour, repaints, and announces the new state
 *****************************************************************************/
void CircuitScene::refreshPins()
{
    // Redraw only: running the simulation here would defeat Manual mode's
    // deferral (afterEdit calls this with work still queued).
    for (QtComponent* c : components())
        c->syncPins();
    update();
    emit simulationChanged();
}

/*****************************************************************************
 * @brief CircuitScene simulate runs the simulator until the circuit settles,
 *        then syncs pins so leads and wires change colour
 * @return true if it settled, false if settle() hit its pass limit
 * @details
 * Bounded by settle(), so oscillating feedback loops can't hang the UI;
 * running again continues for another round of passes.
 *****************************************************************************/
bool CircuitScene::simulate()
{
    const bool settled = settle();
    sim_status_ = settled ? SimStatus::SETTLED : SimStatus::UNSTABLE;
    refreshPins();
    return settled;
}

/*****************************************************************************
 * @brief CircuitScene stepSimulation runs one pass, then syncs pins
 * @return true if more work is waiting
 *****************************************************************************/
bool CircuitScene::stepSimulation()
{
    const bool more = step();
    sim_status_ = more ? SimStatus::PENDING : SimStatus::SETTLED;
    refreshPins();
    return more;
}

/*****************************************************************************
 * @brief CircuitScene setAutoRun turns AutoRun on or off
 * @param[in] on true to simulate after every edit
 *****************************************************************************/
void CircuitScene::setAutoRun(bool on)
{
    if (auto_run_ == on)
        return;
    auto_run_ = on;
    if (auto_run_)
        simulate(); // catch up on anything queued
    else
        emit simulationChanged();
}

/*****************************************************************************
 * @brief CircuitScene resetSimulation puts every output, net and LED back
 *        to U, keeping switch positions
 * @details
 * Mirrors Circuit::set(): each output net is forced to U and marked dirty,
 * and each component is set() to U, which also cancels its pending delayed
 * outputs and queues it to re-evaluate. Switches are then driven again
 * with their own state so the circuit recomputes from them.
 *****************************************************************************/
void CircuitScene::resetSimulation()
{
    p_scheduler_->clear();

    const QList<QtComponent*> comps = components();
    for (QtComponent* c : comps)
    {
        if (c->kind() == BasicComponents::SWITCH)
            continue;
        c->set(State::U);
        for (Component* n : c->outputs())
        {
            as_net(n)->set(State::U);
            p_scheduler_->mark_dirty(as_net(n));
        }
    }
    for (QtComponent* c : comps)
        if (c->kind() == BasicComponents::SWITCH)
            c->set(c->get_state()); // drive and commit its net again

    requeueAll();
    afterEdit();

    // Zero the clock last: the passes above re-settle the reset itself, and
    // Time 0 must be observable in every mode. Announce the zeroed clock
    // afterwards, so the status bar never shows the pre-reset time.
    p_scheduler_->resetTime();
    emit simulationChanged();
}


/*****************************************************************************
 * @brief CircuitScene drawBackground draws the background for the scene
 * @param[in] p Painter
 * @param[in] rect Rect
 *****************************************************************************/
void CircuitScene::drawBackground(QPainter* p, const QRectF& rect)
{
    p->fillRect(rect, Theme::BACKGROUND);

    const double grid_size = Theme::GRID_SIZE;
    const double left = std::floor(rect.left() / grid_size) * grid_size;
    const double top = std::floor(rect.top() / grid_size) * grid_size;

    QVector<QPointF> minor_points, major_points;

    // iterate through & add the points
    for (double x = left; x < rect.right(); x += grid_size)
    {
        for (double y = top; y < rect.bottom(); y += grid_size)
        {
            const bool is_major = std::fmod(std::abs(x), grid_size * 5) < 0.5 &&
                                  std::fmod(std::abs(y), grid_size * 5) < 0.5;
            (is_major ? major_points : minor_points) << QPointF(x, y);
        }
    }

    p->setPen(QPen(Theme::GRID_DOT, 1.2));
    p->drawPoints(minor_points.constData(), int(minor_points.size()));

    p->setPen(QPen(Theme::GRID_MAJOR, 2.2, Qt::SolidLine, Qt::RoundCap));
    p->drawPoints(major_points.constData(), int(major_points.size()));
}


/*****************************************************************************
 * @brief CircuitScene pinAt fetches the pin at the given scene position
 * @param[in] scenePos Clicked position
 * @return The pin at the position scenePos or nullptr.
 *****************************************************************************/
QtPin* CircuitScene::pinAt(const QPointF& scene_pos) const
{
    for (QGraphicsItem* it : items(scene_pos))
        if (auto* p = qgraphicsitem_cast<QtPin*>(it))
            if (p->isVisible()) // needed for not clicking parked pins
                return p;
    return nullptr;
}


/*****************************************************************************
 * @brief CircuitScene setTarget sets the currently highlighted pin
 * @param[in] p Target pin
 *****************************************************************************/
void CircuitScene::setTarget(QtPin* p)
{
    if (target_ == p)
        return;
    if (target_)
        target_->setHighlighted(false);
    target_ = p;
    if (target_)
        target_->setHighlighted(true);
}


/*****************************************************************************
 * @brief CircuitScene updatePreview updates the preview of where a wire will
 *        go
 * @param[in] scenePos Mouse position
 *****************************************************************************/
void CircuitScene::updatePreview(const QPointF& scene_pos)
{
    QtPin* hit = pinAt(scene_pos);
    setTarget(hit && drag_pin_->canConnectTo(hit) ? hit : nullptr);

    const QPointF start = drag_pin_->scenePos();
    const QPointF end = target_ ? target_->scenePos() : scene_pos;

    wire_preview_->setPath(drag_pin_->direction() == QtPin::OUTPUT
                               ? QtWire::route(start, end)
                               : QtWire::route(end, start));
}


/*****************************************************************************
 * @brief CircuitScene mousePressEvent handles a left-button press on a pin
 *         to start wire dragging, otherwise falls back to scene handling
 * @param[in] e The mouse press event
 *****************************************************************************/
void CircuitScene::mousePressEvent(QGraphicsSceneMouseEvent* e)
{
    if (e->button() == Qt::LeftButton)
    {
        if (QtPin* p = pinAt(e->scenePos()))
        {
            drag_pin_ = p;
            drag_pin_->setHighlighted(true);
            wire_preview_ = new QGraphicsPathItem;
            QPen pen(Theme::ACCENT, 2, Qt::DashLine, Qt::RoundCap,
                     Qt::RoundJoin);

            wire_preview_->setPen(pen);
            wire_preview_->setZValue(10);

            addItem(wire_preview_);
            updatePreview(e->scenePos());

            e->accept();
            return;
        }
    }
    QGraphicsScene::mousePressEvent(e);

    // Qt moves every selected item when one is dragged, but only the item
    // under the cursor gets the press/release events, so remember where the
    // whole selection started here, in the scene
    drag_start_.clear();
    if (e->button() == Qt::LeftButton && mouseGrabberItem())
        for (QGraphicsItem* it : selectedItems())
            if (auto* c = dynamic_cast<QtComponent*>(it))
                drag_start_.insert(c->netId(), c->pos());
}


/*****************************************************************************
 * @brief CircuitScene mouseMoveEvent updates the wire preview while dragging,
 *         otherwise falls back to scene move handling
 * @param[in] e The mouse move event
 *****************************************************************************/
void CircuitScene::mouseMoveEvent(QGraphicsSceneMouseEvent* e)
{
    if (drag_pin_)
    {
        updatePreview(e->scenePos());
        e->accept();
        return;
    }
    QGraphicsScene::mouseMoveEvent(e);
}


/*****************************************************************************
 * @brief CircuitScene mouseReleaseEvent releases a wire drag and connects the
 *         pins, otherwise falls back to scene release handling
 * @param[in] e The mouse release event
 *****************************************************************************/
void CircuitScene::mouseReleaseEvent(QGraphicsSceneMouseEvent* e)
{
    if (drag_pin_)
    {
        QtPin* from = drag_pin_;
        QtPin* to = target_; // valid pin under the cursor, or nullptr

        setTarget(nullptr);
        from->setHighlighted(false);
        delete wire_preview_;
        wire_preview_ = nullptr;
        drag_pin_ = nullptr;
        if (to)
            connectPins(from, to);
        e->accept();
        return;
    }
    QGraphicsScene::mouseReleaseEvent(e);

    // One undo step (and one network batch) for everything that moved.
    // Looked up by id: a component may have been deleted mid-drag.
    QList<QPair<QtComponent*, QPointF>> moved;
    for (auto it = drag_start_.cbegin(); it != drag_start_.cend(); ++it)
        if (QtComponent* c = by_id_.value(it.key());
            c && c->pos() != it.value())
            moved.append({c, it.value()});
    drag_start_.clear();

    if (moved.isEmpty())
        return;
    if (moved.size() > 1)
        undo_stk_.beginMacro(
            tr("Drag %n component(s)", nullptr, int(moved.size())));
    for (const auto& [c, before] : moved)
        dragComponent(c, before);
    if (moved.size() > 1)
        undo_stk_.endMacro();
}
