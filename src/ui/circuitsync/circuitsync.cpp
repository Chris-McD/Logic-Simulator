/****************************************************************************
 *
 * @file circuitsync.cpp
 * @author B. Landis
 * @date 2026-11-16
 *
 * @details
 * Implements CircuitSync. See circuitsync.h for how edits are shared and
 * how conflicting edits are resolved.
 *
 ****************************************************************************/
#include "ui/circuitsync/circuitsync.h"
#include <QDebug>
#include <QGuiApplication>
#include <algorithm>
#include <cmath>
#include <utility>
#include "network/client.h"
#include "ui/circuitscene/circuitscene.h"
#include "ui/qtwrappers/qtcircuit/qtcircuit.h"
#include "ui/subcircuit/subcircuit-json.h"
#include "ui/subcircuit/subcircuitlibrary.h"

using proto::Op;
using proto::OpType;

CircuitSync::CircuitSync(CircuitScene* scene, CircuitSyncClient* client,
                         QObject* parent, SubcircuitLibrary* library)
    : QObject(parent), scene_(scene), client_(client), library_(library)
{
    connect(scene, &CircuitScene::componentAdded, this,
            &CircuitSync::onComponentAdded);
    connect(scene, &CircuitScene::componentRemoved, this,
            &CircuitSync::onComponentRemoved);
    connect(
        scene, &CircuitScene::wireConnected, this,
        [this](QtPin* out, QtPin* in) { onWire(OpType::CONNECT, out, in); });
    connect(
        scene, &CircuitScene::wireDisconnected, this,
        [this](QtPin* out, QtPin* in) { onWire(OpType::DISCONNECT, out, in); });
    connect(scene, &CircuitScene::componentMoved, this,
            &CircuitSync::onComponentMoved);
    connect(scene, &CircuitScene::labelChanged, this,
            &CircuitSync::onLabelChanged);
    connect(scene, &CircuitScene::facingChanged, this,
            &CircuitSync::onFacingChanged);
    connect(scene, &CircuitScene::inputsChanged, this,
            &CircuitSync::onInputsChanged);
    connect(scene, &CircuitScene::definitionChanged, this,
            &CircuitSync::onDefinitionChanged);
    connect(scene, &CircuitScene::switchChanged, this,
            &CircuitSync::onSwitchChanged);
    connect(scene, &CircuitScene::circuitReset, this,
            &CircuitSync::onCircuitReset);

    connect(client, &CircuitSyncClient::messageReceived, this,
            &CircuitSync::onMessageReceived);

    // Everything one user action produces (e.g. deleting a selection of ten
    // components) is collected and sent as a single message
    flush_timer_.setSingleShot(true);
    flush_timer_.setInterval(0);
    connect(&flush_timer_, &QTimer::timeout, this, &CircuitSync::flush);

    retry_timer_.setSingleShot(true);
    retry_timer_.setInterval(50);
    connect(&retry_timer_, &QTimer::timeout, this,
            &CircuitSync::processIncoming);

    cursor_timer_.setSingleShot(true);
    cursor_timer_.setInterval(K_CURSOR_INTERVAL_MS);
    connect(&cursor_timer_, &QTimer::timeout, this, &CircuitSync::flushCursor);

    // Selecting 50 things with a rubber band changes the selection many
    // times in one event pass; send only where it ended up
    select_timer_.setSingleShot(true);
    select_timer_.setInterval(0);
    connect(&select_timer_, &QTimer::timeout, this,
            &CircuitSync::sendSelection);
    connect(scene, &QGraphicsScene::selectionChanged, this, [this] {
        if (this->client_->inSession())
            select_timer_.start();
    });
}

void CircuitSync::shareCircuit()
{
    queueOp(Op {}); // Reset

    // components() is newest first; add oldest first, then the wires
    QList<QtComponent*> comps = scene_->components();
    std::reverse(comps.begin(), comps.end());
    for (const QtComponent* c : comps)
        queueOp(addOp(c));

    for (const QtComponent* c : comps)
        for (QtPin* out : c->outputPins())
            for (const QtWire* w : out->wires())
                onWire(OpType::CONNECT, w->from(), w->to());
}

void CircuitSync::reset()
{
    flush_timer_.stop();
    retry_timer_.stop();
    cursor_timer_.stop();
    select_timer_.stop();
    my_id_ = 0;
    cursor_visible_ = false;
    cursor_dirty_ = false;
    scene_->clearRemoteSelections();
    emit presenceCleared();
    outgoing_.clear();
    outgoing_keys_.clear();
    in_flight_.clear();
    pending_.clear();
    incoming_.clear();
}

bool CircuitSync::sending() const
{
    return !applying_remote_ && client_->inSession();
}

// ===========================================================================
// Outgoing
// ===========================================================================

void CircuitSync::queueOp(const Op& op)
{
    if (!sending())
        return;

    outgoing_.append(op);
    for (const proto::Key& k : proto::writes(op))
    {
        ++pending_[k];
        outgoing_keys_.append(k);
    }
    if (!flush_timer_.isActive())
        flush_timer_.start();
}

void CircuitSync::flush()
{
    if (outgoing_.isEmpty())
        return;

    const quint32 seq = ++last_seq_;
    in_flight_.insert(seq, std::exchange(outgoing_keys_, {}));
    client_->sendMessage(proto::encode(
        {proto::MsgType::OPS, seq, std::exchange(outgoing_, {})}));
}

Op CircuitSync::addOp(const QtComponent* c)
{
    Op op;
    op.type = OpType::ADD;
    op.id = c->netId();
    op.kind = quint8(c->kind());
    op.nIn = quint8(c->inputPins().size());
    op.nOut = quint8(c->outputPins().size());
    op.pos = c->pos();
    op.label = QString::fromStdString(c->label());
    op.on = c->kind() == BasicComponents::SWITCH && c->get_state() == State::ON;
    op.facing = quint8(c->facing());
    op.negated = negatedMask(c);
    if (const auto* circuit = dynamic_cast<const QtCircuit*>(c))
        op.def = subcircuitToBytes(circuit->definition());
    return op;
}

quint64 CircuitSync::negatedMask(const QtComponent* c)
{
    quint64 mask = 0;
    const int n =
        std::min(int(c->inputPins().size()), int(proto::K_MAX_INPUTS));
    for (int i = 0; i < n; ++i)
        if (c->isInputNegated(i))
            mask |= quint64(1) << i;
    return mask;
}

proto::PinRef CircuitSync::pinRef(const QtPin* p)
{
    return {p->owner()->netId(), quint8(p->index())};
}

void CircuitSync::onComponentAdded(QtComponent* c)
{
    queueOp(addOp(c));
}

void CircuitSync::onComponentRemoved(quint64 id)
{
    Op op;
    op.type = OpType::REMOVE;
    op.id = id;
    queueOp(op);
}

void CircuitSync::onWire(OpType type, QtPin* out, QtPin* in)
{
    Op op;
    op.type = type;
    op.out = pinRef(out);
    op.in = pinRef(in);
    queueOp(op);
}

void CircuitSync::onComponentMoved(QtComponent* c)
{
    Op op;
    op.type = OpType::MOVE;
    op.id = c->netId();
    op.pos = c->pos();
    queueOp(op);
}

void CircuitSync::onLabelChanged(QtComponent* c)
{
    Op op;
    op.type = OpType::SET_LABEL;
    op.id = c->netId();
    op.label = QString::fromStdString(c->label());
    queueOp(op);
}

void CircuitSync::onFacingChanged(QtComponent* c)
{
    Op op;
    op.type = OpType::SET_FACING;
    op.id = c->netId();
    op.facing = quint8(c->facing());
    queueOp(op);
}

void CircuitSync::onInputsChanged(QtComponent* c)
{
    Op op;
    op.type = OpType::SET_INPUTS;
    op.id = c->netId();
    op.nIn = quint8(c->inputPins().size());
    op.negated = negatedMask(c);
    queueOp(op);
}

void CircuitSync::onDefinitionChanged(QtCircuit* c)
{
    Op op;
    op.type = OpType::SET_DEFINITION;
    op.id = c->netId();
    op.def = subcircuitToBytes(c->definition());
    queueOp(op);
}

void CircuitSync::onSwitchChanged(QtSwitch* sw)
{
    Op op;
    op.type = OpType::SET_SWITCH;
    op.id = sw->netId();
    op.on = sw->get_state() == State::ON;
    queueOp(op);
}

void CircuitSync::onCircuitReset()
{
    queueOp(Op {});
}

void CircuitSync::sendLibrarySet(const SubcircuitDef& def)
{
    Op op;
    op.type = OpType::LIBRARY_SET;
    op.label = QString::fromStdString(def.name);
    op.def = subcircuitToBytes(def);
    queueOp(op);
}

void CircuitSync::sendLibraryRename(const std::string& from,
                                    const std::string& to)
{
    Op op;
    op.type = OpType::LIBRARY_RENAME;
    op.label = QString::fromStdString(from);
    op.new_name = QString::fromStdString(to);
    queueOp(op);
}

void CircuitSync::sendLibraryDelete(const std::string& name)
{
    Op op;
    op.type = OpType::LIBRARY_DELETE;
    op.label = QString::fromStdString(name);
    queueOp(op);
}

// ===========================================================================
// Incoming
// ===========================================================================

void CircuitSync::onMessageReceived(const QByteArray& bytes)
{
    const std::optional<proto::Message> msg = proto::decode(bytes);
    if (!msg)
    {
        qWarning() << "Ignored an invalid message from the session";
        return;
    }

    // Presence doesn't change the circuit, so it never waits for the mouse
    if (proto::isPresence(msg->type))
    {
        handlePresence(*msg);
        return;
    }
    incoming_.append(*msg);
    processIncoming();
}

/*****************************************************************************
 * @brief Applies the received messages in the order they arrived
 * @details
 * Waits while a mouse button is held: a remote delete could otherwise
 * remove a component the user is dragging.
 *****************************************************************************/
void CircuitSync::processIncoming()
{
    if (incoming_.isEmpty())
        return;

    if (QGuiApplication::mouseButtons() != Qt::NoButton)
    {
        retry_timer_.start();
        return;
    }

    bool changed = false;
    for (const proto::Message& msg : std::exchange(incoming_, {}))
    {
        changed |= msg.type == proto::MsgType::OPS;
        handle(msg);
    }

    if (changed)
        emit remoteEditsApplied();
}

void CircuitSync::handle(const proto::Message& msg)
{
    if (msg.type == proto::MsgType::ACK)
    {
        for (const proto::Key& k : in_flight_.take(msg.seq))
        {
            auto it = pending_.find(k);
            if (it != pending_.end() && --*it <= 0)
                pending_.erase(it);
        }
        return;
    }

    applying_remote_ = true;
    for (const Op& op : msg.ops)
        if (!isPending(op))
            applyRemote(op);
    applying_remote_ = false;
}

bool CircuitSync::isPending(const Op& op) const
{
    const QList<proto::Key> keys = proto::touches(op);
    return std::any_of(keys.begin(), keys.end(), [this](const proto::Key& k) {
        return pending_.contains(k);
    });
}

void CircuitSync::applyRemote(const Op& op)
{
    // Must carry out exactly the ops CircuitSyncServer::apply() accepts
    auto pins_of = [this](const Op& op) -> std::pair<QtPin*, QtPin*> {
        const QtComponent* a = scene_->componentById(op.out.comp);
        const QtComponent* b = scene_->componentById(op.in.comp);
        if (!a || !b)
            return {nullptr, nullptr};
        return {a->outputPin(op.out.pin), b->inputPin(op.in.pin)};
    };
    QtComponent* c = scene_->componentById(op.id);

    switch (op.type)
    {
    case OpType::RESET: applyRemoteReset(); break;

    case OpType::ADD:
    {
        if (c || op.kind > quint8(BasicComponents::ODD_PARITY) ||
            op.facing > proto::K_MAX_FACING)
            break;
        const auto kind = BasicComponents(op.kind);
        const std::string label = op.label.toStdString();
        if (kind == BasicComponents::QTCIRCUIT)
        {
            const std::optional<SubcircuitDef> def =
                subcircuitFromBytes(op.def);
            if (!def)
                break; // the server rejects these, so this can't happen
            c = new QtCircuit(*def);
            c->setLabel(op.label);
        }
        else if (kind == BasicComponents::SWITCH)
            c = new QtSwitch(label);
        else if (kind == BasicComponents::LED)
            c = new QtLed(label);
        else
            c = new QtGate(kind, label);

        c->setNetId(op.id);
        c->setFacing(
            Facing(op.facing)); // before adding, so pins start in place
        scene_->doAddComponent(c, op.pos);
        applyRemoteInputs(c, op.nIn, op.negated);
        if (op.on)
            if (auto* sw = dynamic_cast<QtSwitch*>(c))
                scene_->doToggleSwitch(sw, State::ON);
        break;
    }

    case OpType::REMOVE:
        if (c)
            removeRemote({c});
        break;

    case OpType::CONNECT:
    {
        const auto [out, in] = pins_of(op);
        if (out && in)
            scene_->doConnect(out, in);
        break;
    }

    case OpType::DISCONNECT:
    {
        const auto [out, in] = pins_of(op);
        if (out && in)
            scene_->doDisconnect(out, in);
        break;
    }

    case OpType::MOVE:
        if (c)
            scene_->doDragComponent(c, op.pos);
        break;

    case OpType::SET_LABEL:
        if (c)
            scene_->doSetLabel(c, op.label);
        break;

    case OpType::SET_SWITCH:
        if (auto* sw = dynamic_cast<QtSwitch*>(c))
            scene_->doToggleSwitch(sw, op.on ? State::ON : State::OFF);
        break;

    case OpType::SET_FACING:
        if (c && op.facing <= proto::K_MAX_FACING)
            scene_->doSetFacing(c, Facing(op.facing));
        break;

    case OpType::SET_INPUTS:
        if (c && op.nIn > 0 && op.nIn <= proto::K_MAX_INPUTS)
            applyRemoteInputs(c, op.nIn, op.negated);
        break;

    case OpType::SET_DEFINITION:
        if (auto* circuit = dynamic_cast<QtCircuit*>(c))
            if (const auto def = subcircuitFromBytes(op.def))
                if (scene_->doSetDefinition(circuit, *def))
                    // The instance carries an edited definition now: the
                    // local divergence policy keeps it from later fan-outs
                    circuit->setDiverged(true);
        break;

    case OpType::LIBRARY_SET:
        if (library_)
            if (const auto def = subcircuitFromBytes(op.def))
                library_->set(*def);
        break;

    case OpType::LIBRARY_RENAME:
        if (library_)
        {
            const std::string from = op.label.toStdString();
            const std::string to = op.new_name.toStdString();
            // An unknown `from` is a no-op. The local API refuses a taken
            // name; a collaboration rename overwrites it instead
            // (last-writer-wins, doc/networking.md)
            if (library_->contains(from))
            {
                if (from != to && library_->contains(to))
                    library_->remove(to);
                library_->rename(from, to);
                // Instances built from the old name follow the rename: a
                // later adoption of them must not re-add the old name
                // beside the new one (QA F5a)
                for (QtComponent* comp : scene_->components())
                    if (auto* circuit = dynamic_cast<QtCircuit*>(comp);
                        circuit && circuit->definition().name == from)
                    {
                        SubcircuitDef renamed = circuit->definition();
                        renamed.name = to;
                        scene_->doSetDefinition(circuit, renamed);
                    }
            }
        }
        break;

    case OpType::LIBRARY_DELETE:
        if (library_)
            library_->remove(op.label.toStdString());
        break;
    }
}

/*****************************************************************************
 * @brief Gives a component the input count and inverted inputs another
 *        collaborator set, changing only what differs
 *****************************************************************************/
// n_in is a count, negated a bit mask
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void CircuitSync::applyRemoteInputs(QtComponent* c, int n_in, quint64 negated)
{
    // A subcircuit's pins come from its definition, never from here
    if (n_in > 0 && n_in != int(c->inputPins().size()) &&
        c->kind() != BasicComponents::QTCIRCUIT)
        scene_->doSetInputCount(c, n_in);
    if (!c->canNegateInputs())
        return;
    const int n =
        std::min(int(c->inputPins().size()), int(proto::K_MAX_INPUTS));
    for (int i = 0; i < n; ++i)
    {
        const bool want = negated & (quint64(1) << i);
        if (c->isInputNegated(i) != want)
            scene_->doSetInputNegated(c, i, want);
    }
}

/*****************************************************************************
 * @brief Someone wiped the circuit (new file, opened a file, or we just
 *        joined and this is the session's snapshot)
 * @details
 * Components we added that the server hasn't ordered yet survive: on the
 * server our Add comes after this Reset, so they will exist there too.
 *****************************************************************************/
void CircuitSync::applyRemoteReset()
{
    QList<QtComponent*> doomed;
    for (QtComponent* c : scene_->components())
        if (!pending_.contains(proto::key(c->netId(), proto::Field::EXISTS)))
            doomed << c;

    if (doomed.size() == scene_->components().size())
        scene_->resetCircuit(); // the fast path: nothing of ours survives
    else
        removeRemote(doomed);
}

/*****************************************************************************
 * @brief Deletes components another collaborator removed
 * @details
 * Our undo history may point at them, and they are deleted for good (the
 * remote user's undo will re-add them under the same id), so the history
 * has to go, just as it does when a file is loaded.
 *****************************************************************************/
void CircuitSync::removeRemote(const QList<QtComponent*>& comps)
{
    for (QtComponent* c : comps)
        scene_->doRemoveComponent(c);
    scene_->undoStack()->clear();
    qDeleteAll(comps);
}

// ===========================================================================
// Presence
// ===========================================================================

QColor CircuitSync::userColor(quint16 user)
{
    // Golden-ratio steps around the hue wheel: any number of users, and
    // consecutive ids always land far apart
    const double hue = std::fmod(user * 0.618033988749895, 1.0);
    return QColor::fromHsvF(float(hue), 0.75f, 0.95f);
}

void CircuitSync::handlePresence(const proto::Message& msg)
{
    switch (msg.type)
    {
    case proto::MsgType::WELCOME:
        my_id_ = msg.user;
        emit userIdAssigned(my_id_);
        sendSelection(); // the host may join with something selected
        break;

    case proto::MsgType::CURSOR:
        if (msg.visible)
            emit remoteCursorMoved(msg.user, msg.cursor, userColor(msg.user));
        else
            emit remoteCursorHidden(msg.user);
        break;

    case proto::MsgType::SELECT:
    {
        QList<CircuitScene::WireKey> wires;
        wires.reserve(msg.wires.size());
        for (const proto::PinRef& p : msg.wires)
            wires.append({p.comp, p.pin});
        scene_->setRemoteSelection(msg.user, userColor(msg.user), msg.comps,
                                   wires);
        break;
    }

    case proto::MsgType::LEFT:
        emit remoteCursorHidden(msg.user);
        scene_->setRemoteSelection(msg.user, {}, {}, {});
        break;

    default: break;
    }
}

void CircuitSync::sendCursor(const QPointF& scene_pos)
{
    setCursor(true, scene_pos);
}

void CircuitSync::hideCursor()
{
    setCursor(false, cursor_pos_);
}

/*****************************************************************************
 * @brief Sends the first change right away, then at most one message every
 *        kCursorIntervalMs carrying the latest position
 *****************************************************************************/
void CircuitSync::setCursor(bool visible, const QPointF& scene_pos)
{
    if (!client_->inSession())
        return;

    // Whole scene units are plenty, and moves smaller than that aren't sent
    const QPointF pos(qRound(scene_pos.x()), qRound(scene_pos.y()));
    if (visible == cursor_visible_ && pos == cursor_pos_)
        return;
    cursor_visible_ = visible;
    cursor_pos_ = pos;
    cursor_dirty_ = true;

    if (!cursor_timer_.isActive())
        flushCursor();
}

void CircuitSync::flushCursor()
{
    if (!cursor_dirty_ || !client_->inSession())
        return;
    cursor_dirty_ = false;

    proto::Message msg {proto::MsgType::CURSOR, 0, {}};
    msg.visible = cursor_visible_;
    msg.cursor = cursor_pos_;
    client_->sendMessage(proto::encode(msg));
    cursor_timer_.start();
}

void CircuitSync::sendSelection()
{
    if (!client_->inSession())
        return;

    proto::Message msg {proto::MsgType::SELECT, 0, {}};
    for (QGraphicsItem* it : scene_->selectedItems())
    {
        if (auto* c = dynamic_cast<QtComponent*>(it))
            msg.comps.append(c->netId());
        else if (auto* w = qgraphicsitem_cast<QtWire*>(it))
            msg.wires.append(pinRef(w->to()));
    }
    client_->sendMessage(proto::encode(msg));
}
