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
#include <utility>

#include <QDebug>
#include <QGuiApplication>

#include "../circuitscene/circuitscene.h"
#include "../../client.h"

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
    return op;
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
    incoming.append(bytes);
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
    for (const QByteArray &bytes : std::exchange(incoming, {}))
    {
        const std::optional<proto::Message> msg = proto::decode(bytes);
        if (!msg)
        {
            qWarning() << "Ignored an invalid message from the session";
            continue;
        }
        changed |= msg->type == proto::MsgType::Ops;
        handle(*msg);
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
        if (c || op.kind > quint8(BasicComponents::ODD_PARITY))
            break;
        const auto kind = BasicComponents(op.kind);
        const std::string label = op.label.toStdString();
        if (kind == BasicComponents::SWITCH)   c = new QtSwitch(label);
        else if (kind == BasicComponents::LED) c = new QtLed(label);
        else                                   c = new QtGate(kind, label);

        c->setNetId(op.id);
        scene->doAddComponent(c, op.pos);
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
