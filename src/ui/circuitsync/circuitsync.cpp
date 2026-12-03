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
#include "circuitsync.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <QDebug>
#include <QGuiApplication>

#include "ui/circuitscene/circuitscene.h"
#include "network/client.h"

using proto::Op;
using proto::OpType;

CircuitSync::CircuitSync(CircuitScene *scene, CircuitSyncClient *client,
                         QObject *parent)
    : QObject(parent), scene(scene), client(client)
{
    connect(scene, &CircuitScene::componentAdded, this, &CircuitSync::onComponentAdded);
    connect(scene, &CircuitScene::componentRemoved, this, &CircuitSync::onComponentRemoved);
    connect(scene, &CircuitScene::wireConnected, this,
            [this](QtPin *out, QtPin *in) { onWire(OpType::Connect, out, in); });
    connect(scene, &CircuitScene::wireDisconnected, this,
            [this](QtPin *out, QtPin *in) { onWire(OpType::Disconnect, out, in); });
    connect(scene, &CircuitScene::componentMoved, this, &CircuitSync::onComponentMoved);
    connect(scene, &CircuitScene::labelChanged, this, &CircuitSync::onLabelChanged);
    connect(scene, &CircuitScene::facingChanged, this, &CircuitSync::onFacingChanged);
    connect(scene, &CircuitScene::inputsChanged, this, &CircuitSync::onInputsChanged);
    connect(scene, &CircuitScene::switchChanged, this, &CircuitSync::onSwitchChanged);
    connect(scene, &CircuitScene::circuitReset, this, &CircuitSync::onCircuitReset);

    connect(client, &CircuitSyncClient::messageReceived, this, &CircuitSync::onMessageReceived);

    // Everything one user action produces (e.g. deleting a selection of ten
    // components) is collected and sent as a single message
    flushTimer.setSingleShot(true);
    flushTimer.setInterval(0);
    connect(&flushTimer, &QTimer::timeout, this, &CircuitSync::flush);

    retryTimer.setSingleShot(true);
    retryTimer.setInterval(50);
    connect(&retryTimer, &QTimer::timeout, this, &CircuitSync::processIncoming);

    cursorTimer.setSingleShot(true);
    cursorTimer.setInterval(kCursorIntervalMs);
    connect(&cursorTimer, &QTimer::timeout, this, &CircuitSync::flushCursor);

    // Selecting 50 things with a rubber band changes the selection many
    // times in one event pass; send only where it ended up
    selectTimer.setSingleShot(true);
    selectTimer.setInterval(0);
    connect(&selectTimer, &QTimer::timeout, this, &CircuitSync::sendSelection);
    connect(scene, &QGraphicsScene::selectionChanged, this, [this] {
        if (this->client->inSession())
            selectTimer.start();
    });
}

void CircuitSync::shareCircuit()
{
    queueOp(Op{});   // Reset

    // components() is newest first; add oldest first, then the wires
    QList<QtComponent *> comps = scene->components();
    std::reverse(comps.begin(), comps.end());
    for (const QtComponent *c : comps)
        queueOp(addOp(c));

    for (const QtComponent *c : comps)
        for (QtPin *out : c->outputPins())
            for (const QtWire *w : out->wires())
                onWire(OpType::Connect, w->from(), w->to());
}

void CircuitSync::reset()
{
    flushTimer.stop();
    retryTimer.stop();
    cursorTimer.stop();
    selectTimer.stop();
    myId = 0;
    cursorVisible = false;
    cursorDirty = false;
    scene->clearRemoteSelections();
    emit presenceCleared();
    outgoing.clear();
    outgoingKeys.clear();
    inFlight.clear();
    pending.clear();
    incoming.clear();
}

bool CircuitSync::sending() const
{
    return !applyingRemote && client->inSession();
}

// ===========================================================================
// Outgoing
// ===========================================================================

void CircuitSync::queueOp(const Op &op)
{
    if (!sending())
        return;

    outgoing.append(op);
    for (const proto::Key &k : proto::writes(op))
    {
        ++pending[k];
        outgoingKeys.append(k);
    }
    if (!flushTimer.isActive())
        flushTimer.start();
}

void CircuitSync::flush()
{
    if (outgoing.isEmpty())
        return;

    const quint32 seq = ++lastSeq;
    inFlight.insert(seq, std::exchange(outgoingKeys, {}));
    client->sendMessage(proto::encode({proto::MsgType::Ops, seq, std::exchange(outgoing, {})}));
}

Op CircuitSync::addOp(const QtComponent *c)
{
    Op op;
    op.type = OpType::Add;
    op.id = c->netId();
    op.kind = quint8(c->kind());
    op.nIn = quint8(c->inputPins().size());
    op.nOut = quint8(c->outputPins().size());
    op.pos = c->pos();
    op.label = QString::fromStdString(c->label());
    op.on = c->kind() == BasicComponents::SWITCH && c->get_state() == State::ON;
    op.facing = quint8(c->facing());
    op.negated = negatedMask(c);
    return op;
}

quint64 CircuitSync::negatedMask(const QtComponent *c)
{
    quint64 mask = 0;
    const int n = std::min(int(c->inputPins().size()), int(proto::kMaxInputs));
    for (int i = 0; i < n; ++i)
        if (c->isInputNegated(i))
            mask |= quint64(1) << i;
    return mask;
}

proto::PinRef CircuitSync::pinRef(const QtPin *p)
{
    return {p->owner()->netId(), quint8(p->index())};
}

void CircuitSync::onComponentAdded(QtComponent *c)
{
    queueOp(addOp(c));
}

void CircuitSync::onComponentRemoved(quint64 id)
{
    Op op;
    op.type = OpType::Remove;
    op.id = id;
    queueOp(op);
}

void CircuitSync::onWire(OpType type, QtPin *out, QtPin *in)
{
    Op op;
    op.type = type;
    op.out = pinRef(out);
    op.in = pinRef(in);
    queueOp(op);
}

void CircuitSync::onComponentMoved(QtComponent *c)
{
    Op op;
    op.type = OpType::Move;
    op.id = c->netId();
    op.pos = c->pos();
    queueOp(op);
}

void CircuitSync::onLabelChanged(QtComponent *c)
{
    Op op;
    op.type = OpType::SetLabel;
    op.id = c->netId();
    op.label = QString::fromStdString(c->label());
    queueOp(op);
}

void CircuitSync::onFacingChanged(QtComponent *c)
{
    Op op;
    op.type = OpType::SetFacing;
    op.id = c->netId();
    op.facing = quint8(c->facing());
    queueOp(op);
}

void CircuitSync::onInputsChanged(QtComponent *c)
{
    Op op;
    op.type = OpType::SetInputs;
    op.id = c->netId();
    op.nIn = quint8(c->inputPins().size());
    op.negated = negatedMask(c);
    queueOp(op);
}

void CircuitSync::onSwitchChanged(QtSwitch *sw)
{
    Op op;
    op.type = OpType::SetSwitch;
    op.id = sw->netId();
    op.on = sw->get_state() == State::ON;
    queueOp(op);
}

void CircuitSync::onCircuitReset()
{
    queueOp(Op{});
}

// ===========================================================================
// Incoming
// ===========================================================================

void CircuitSync::onMessageReceived(const QByteArray &bytes)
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
    incoming.append(*msg);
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
    if (incoming.isEmpty())
        return;

    if (QGuiApplication::mouseButtons() != Qt::NoButton)
    {
        retryTimer.start();
        return;
    }

    bool changed = false;
    for (const proto::Message &msg : std::exchange(incoming, {}))
    {
        changed |= msg.type == proto::MsgType::Ops;
        handle(msg);
    }

    if (changed)
        emit remoteEditsApplied();
}

void CircuitSync::handle(const proto::Message &msg)
{
    if (msg.type == proto::MsgType::Ack)
    {
        for (const proto::Key &k : inFlight.take(msg.seq))
        {
            auto it = pending.find(k);
            if (it != pending.end() && --*it <= 0)
                pending.erase(it);
        }
        return;
    }

    applyingRemote = true;
    for (const Op &op : msg.ops)
        if (!isPending(op))
            applyRemote(op);
    applyingRemote = false;
}

bool CircuitSync::isPending(const Op &op) const
{
    const QList<proto::Key> keys = proto::touches(op);
    return std::any_of(keys.begin(), keys.end(),
                       [this](const proto::Key &k) { return pending.contains(k); });
}

void CircuitSync::applyRemote(const Op &op)
{
    // Must carry out exactly the ops CircuitSyncServer::apply() accepts
    auto pinsOf = [this](const Op &op) -> std::pair<QtPin *, QtPin *> {
        const QtComponent *a = scene->componentById(op.out.comp);
        const QtComponent *b = scene->componentById(op.in.comp);
        if (!a || !b)
            return {nullptr, nullptr};
        return {a->outputPin(op.out.pin), b->inputPin(op.in.pin)};
    };
    QtComponent *c = scene->componentById(op.id);

    switch (op.type)
    {
    case OpType::Reset:
        applyRemoteReset();
        break;

    case OpType::Add:
    {
        if (c || op.kind > quint8(BasicComponents::ODD_PARITY) || op.facing > proto::kMaxFacing)
            break;
        const auto kind = BasicComponents(op.kind);
        const std::string label = op.label.toStdString();
        if (kind == BasicComponents::SWITCH)   c = new QtSwitch(label);
        else if (kind == BasicComponents::LED) c = new QtLed(label);
        else                                   c = new QtGate(kind, label);

        c->setNetId(op.id);
        c->setFacing(Facing(op.facing));   // before adding, so pins start in place
        scene->doAddComponent(c, op.pos);
        applyRemoteInputs(c, op.nIn, op.negated);
        if (op.on)
            if (auto *sw = dynamic_cast<QtSwitch *>(c))
                scene->doToggleSwitch(sw, State::ON);
        break;
    }

    case OpType::Remove:
        if (c)
            removeRemote({c});
        break;

    case OpType::Connect:
    {
        const auto [out, in] = pinsOf(op);
        if (out && in)
            scene->doConnect(out, in);
        break;
    }

    case OpType::Disconnect:
    {
        const auto [out, in] = pinsOf(op);
        if (out && in)
            scene->doDisconnect(out, in);
        break;
    }

    case OpType::Move:
        if (c)
            scene->doDragComponent(c, op.pos);
        break;

    case OpType::SetLabel:
        if (c)
            scene->doSetLabel(c, op.label);
        break;

    case OpType::SetSwitch:
        if (auto *sw = dynamic_cast<QtSwitch *>(c))
            scene->doToggleSwitch(sw, op.on ? State::ON : State::OFF);
        break;

    case OpType::SetFacing:
        if (c && op.facing <= proto::kMaxFacing)
            scene->doSetFacing(c, Facing(op.facing));
        break;

    case OpType::SetInputs:
        if (c && op.nIn > 0 && op.nIn <= proto::kMaxInputs)
            applyRemoteInputs(c, op.nIn, op.negated);
        break;
    }
}

/*****************************************************************************
 * @brief Gives a component the input count and inverted inputs another
 *        collaborator set, changing only what differs
 *****************************************************************************/
void CircuitSync::applyRemoteInputs(QtComponent *c, int nIn, quint64 negated)
{
    if (nIn > 0 && nIn != int(c->inputPins().size()))
        scene->doSetInputCount(c, nIn);
    if (!c->canNegateInputs())
        return;
    const int n = std::min(int(c->inputPins().size()), int(proto::kMaxInputs));
    for (int i = 0; i < n; ++i)
    {
        const bool want = negated & (quint64(1) << i);
        if (c->isInputNegated(i) != want)
            scene->doSetInputNegated(c, i, want);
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
    QList<QtComponent *> doomed;
    for (QtComponent *c : scene->components())
        if (!pending.contains(proto::key(c->netId(), proto::Field::Exists)))
            doomed << c;

    if (doomed.size() == scene->components().size())
        scene->resetCircuit();   // the fast path: nothing of ours survives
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
void CircuitSync::removeRemote(const QList<QtComponent *> &comps)
{
    for (QtComponent *c : comps)
        scene->doRemoveComponent(c);
    scene->undoStack()->clear();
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

void CircuitSync::handlePresence(const proto::Message &msg)
{
    switch (msg.type)
    {
    case proto::MsgType::Welcome:
        myId = msg.user;
        emit userIdAssigned(myId);
        sendSelection();   // the host may join with something selected
        break;

    case proto::MsgType::Cursor:
        if (msg.visible)
            emit remoteCursorMoved(msg.user, msg.cursor, userColor(msg.user));
        else
            emit remoteCursorHidden(msg.user);
        break;

    case proto::MsgType::Select:
    {
        QList<CircuitScene::WireKey> wires;
        wires.reserve(msg.wires.size());
        for (const proto::PinRef &p : msg.wires)
            wires.append({p.comp, p.pin});
        scene->setRemoteSelection(msg.user, userColor(msg.user), msg.comps, wires);
        break;
    }

    case proto::MsgType::Left:
        emit remoteCursorHidden(msg.user);
        scene->setRemoteSelection(msg.user, {}, {}, {});
        break;

    default:
        break;
    }
}

void CircuitSync::sendCursor(const QPointF &scenePos)
{
    setCursor(true, scenePos);
}

void CircuitSync::hideCursor()
{
    setCursor(false, cursorPos);
}

/*****************************************************************************
 * @brief Sends the first change right away, then at most one message every
 *        kCursorIntervalMs carrying the latest position
 *****************************************************************************/
void CircuitSync::setCursor(bool visible, const QPointF &scenePos)
{
    if (!client->inSession())
        return;

    // Whole scene units are plenty, and moves smaller than that aren't sent
    const QPointF pos(qRound(scenePos.x()), qRound(scenePos.y()));
    if (visible == cursorVisible && pos == cursorPos)
        return;
    cursorVisible = visible;
    cursorPos = pos;
    cursorDirty = true;

    if (!cursorTimer.isActive())
        flushCursor();
}

void CircuitSync::flushCursor()
{
    if (!cursorDirty || !client->inSession())
        return;
    cursorDirty = false;

    proto::Message msg{proto::MsgType::Cursor, 0, {}};
    msg.visible = cursorVisible;
    msg.cursor = cursorPos;
    client->sendMessage(proto::encode(msg));
    cursorTimer.start();
}

void CircuitSync::sendSelection()
{
    if (!client->inSession())
        return;

    proto::Message msg{proto::MsgType::Select, 0, {}};
    for (QGraphicsItem *it : scene->selectedItems())
    {
        if (auto *c = qgraphicsitem_cast<QtComponent *>(it))
            msg.comps.append(c->netId());
        else if (auto *w = qgraphicsitem_cast<QtWire *>(it))
            msg.wires.append(pinRef(w->to()));
    }
    client->sendMessage(proto::encode(msg));
}
