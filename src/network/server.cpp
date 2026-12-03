/*******************************
 *
 * @file server.cpp
 * @author B. Landis
 * @date 2026-10-28
 *
 * @details
 * Implements CircuitSyncServer. See server.h for how circuits are shared.
 *
 * *****************************/

#include "network/server.h"
#include "core/utils.h"

#include <QDebug>

using proto::Op;
using proto::OpType;

CircuitSyncServer::CircuitSyncServer(quint16 port, QObject *parent)
    : QObject(parent),
      m_server(new QWebSocketServer(QStringLiteral("Logic Simulator"),
                                    QWebSocketServer::NonSecureMode, this))
{
    // Start listening on all available network interfaces
    if (m_server->listen(QHostAddress::Any, port))
    {
        qDebug() << "Circuit sync server listening on port" << port;
        connect(m_server, &QWebSocketServer::newConnection,
                this, &CircuitSyncServer::onCollaboratorJoined);
    }
    else
    {
        qDebug() << "Circuit sync server failed to start:" << m_server->errorString();
    }
}

CircuitSyncServer::~CircuitSyncServer()
{
    m_server->close();
    qDeleteAll(m_collaborators);
}

void CircuitSyncServer::send(QWebSocket *to, const QByteArray &bytes)
{
  proto::logWire("server ->", to->peerAddress().toString(), bytes);
  to->sendBinaryMessage(bytes);
}

void CircuitSyncServer::onCollaboratorJoined()
{
    QWebSocket *collaborator = m_server->nextPendingConnection();
    if (!collaborator) { return; }

    qDebug() << "Collaborator joined:" << collaborator->peerAddress().toString();

    collaborator->setMaxAllowedIncomingMessageSize(proto::kMaxMessageBytes);
    connect(collaborator, &QWebSocket::binaryMessageReceived, this, &CircuitSyncServer::onMessageReceived);
    connect(collaborator, &QWebSocket::disconnected, this, &CircuitSyncServer::onCollaboratorLeft);

    m_collaborators.append(collaborator);

    // Ids are never reused within a session, so a late message about a user
    // who left can't be mistaken for someone new. 0 means "not set".
    if (++m_lastUserId == 0) { ++m_lastUserId; }
    const quint16 user = m_lastUserId;
    m_userIds.insert(collaborator, user);

    // Bring the new collaborator up to date with the shared circuit
    if (m_hasCircuit)
    {
        collaborator->sendBinaryMessage(proto::encode({proto::MsgType::Ops, 0, snapshot()}));
    }

    // ...then tell them who they are and where everyone else is
    proto::Message welcome{proto::MsgType::Welcome, 0, {}};
    welcome.user = user;
    send(collaborator, proto::encode(welcome));
    for (const QByteArray &cursor : std::as_const(m_cursors))
    {
        collaborator->sendBinaryMessage(cursor);
    }
    for (const proto::Message &sel : std::as_const(m_selections))
    {
        send(collaborator, proto::encode(sel));
    }
}

void CircuitSyncServer::sendToOthers(QWebSocket *except, const QByteArray &bytes)
{
    for (QWebSocket *collaborator : std::as_const(m_collaborators))
    {
        if (collaborator != except)
        {
            collaborator->sendBinaryMessage(bytes);
        }
    }
}

void CircuitSyncServer::onPresence(QWebSocket *author, proto::Message msg)
{
    msg.user = m_userIds.value(author);
    if (msg.user == 0) { return; }

    if (msg.type == proto::MsgType::Cursor)
    {
        const QByteArray bytes = proto::encode(msg);
        m_cursors.insert(msg.user, bytes);
        sendToOthers(author, bytes);
        return;
    }

    // Select: the sender gets whatever it asked for that nobody else holds.
    // The rest is left out; when the sender hears who holds it, it deselects
    // it on its side (CircuitScene::setRemoteSelection).
    releaseLocks(msg.user);

    proto::Message granted{proto::MsgType::Select, 0, {}};
    granted.user = msg.user;
    for (quint64 id : std::as_const(msg.comps))
    {
        if (!m_compOwner.contains(id))
        {
            m_compOwner.insert(id, msg.user);
            granted.comps.append(id);
        }
    }
    for (const proto::PinRef &p : std::as_const(msg.wires))
    {
        const Pin pin(p.comp, p.pin);
        if (!m_wireOwner.contains(pin))
        {
            m_wireOwner.insert(pin, msg.user);
            granted.wires.append(p);
        }
    }

    if (granted.comps.isEmpty() && granted.wires.isEmpty())
    {
        m_selections.remove(msg.user);
    }
    else
    {
        m_selections.insert(msg.user, granted);
    }

    const QByteArray bytes = proto::encode(granted);
    proto::logWire("server ->", QStringLiteral("others"), bytes);
    sendToOthers(author, bytes);
}

void CircuitSyncServer::releaseLocks(quint16 user)
{
    const proto::Message old = m_selections.take(user);
    for (quint64 id : old.comps)
    {
        if (m_compOwner.value(id) == user) { m_compOwner.remove(id); }
    }
    for (const proto::PinRef &p : old.wires)
    {
        const Pin pin(p.comp, p.pin);
        if (m_wireOwner.value(pin) == user) { m_wireOwner.remove(pin); }
    }
}

void CircuitSyncServer::onMessageReceived(const QByteArray &data)
{
    QWebSocket *author = qobject_cast<QWebSocket *>(sender());
    if (!author) { return; }

    const std::optional<proto::Message> msg = proto::decode(data);
    if (msg && (msg->type == proto::MsgType::Cursor || msg->type == proto::MsgType::Select))
    {
        onPresence(author, *msg);
        return;
    }
    if (!msg || msg->type != proto::MsgType::Ops)
    {
        qDebug() << "Rejected invalid message from" << author->peerAddress().toString();
        return;
    }

    // Ops that change nothing are dropped here instead of being relayed
    proto::Message relay{proto::MsgType::Ops, 0, {}};
    for (const Op &op : msg->ops)
    {
        if (apply(op)) { relay.ops.append(op); }
    }

    // The ack must go out before anything relayed later, so the author knows
    // which ops from others were ordered before its batch and which after
    author->sendBinaryMessage(proto::encode({proto::MsgType::Ack, msg->seq, {}}));

    if (relay.ops.isEmpty()) { return; }

    sendToOthers(author, proto::encode(relay));
}

void CircuitSyncServer::onCollaboratorLeft()
{
    QWebSocket *collaborator = qobject_cast<QWebSocket *>(sender());
    if (!collaborator) { return; }

    qDebug() << "Collaborator left:" << collaborator->peerAddress().toString();
    m_collaborators.removeAll(collaborator);
    collaborator->deleteLater();

    // Everyone else drops their cursor and unlocks what they had selected
    const quint16 user = m_userIds.take(collaborator);
    if (user == 0) { return; }
    releaseLocks(user);
    m_cursors.remove(user);

    proto::Message left{proto::MsgType::Left, 0, {}};
    left.user = user;
    sendToOthers(nullptr, proto::encode(left));
}

bool CircuitSyncServer::apply(const Op &op)
{
    // Must accept exactly the ops CircuitSync::applyRemote() can carry out,
    // or the server's copy would drift from the collaborators' circuits
    auto find = [this](quint64 id) -> Op * {
        auto it = m_components.find(id);
        return it == m_components.end() ? nullptr : &*it;
    };

    switch (op.type)
    {
    case OpType::Reset:
        m_components.clear();
        m_order.clear();
        m_wires.clear();
        m_hasCircuit = true;
        return true;

    case OpType::Add:
        if (find(op.id) || op.kind > quint8(BasicComponents::ODD_PARITY)
            || op.facing > proto::kMaxFacing || op.nIn > proto::kMaxInputs) { return false; }
        m_components.insert(op.id, op);
        m_order.append(op.id);
        return true;

    case OpType::Remove:
        if (!find(op.id)) { return false; }
        m_components.remove(op.id);
        m_order.removeOne(op.id);
        for (auto it = m_wires.begin(); it != m_wires.end();)
        {
            const bool attached = it.key().first == op.id || it.value().first == op.id;
            it = attached ? m_wires.erase(it) : std::next(it);
        }
        return true;

    case OpType::Connect:
    {
        const Op *from = find(op.out.comp);
        const Op *to = find(op.in.comp);
        if (!from || !to || from == to || op.out.pin >= from->nOut || op.in.pin >= to->nIn)
        {
            return false;
        }
        m_wires.insert(Pin(op.in.comp, op.in.pin), Pin(op.out.comp, op.out.pin));
        return true;
    }

    case OpType::Disconnect:
    {
        const auto it = m_wires.constFind(Pin(op.in.comp, op.in.pin));
        if (it == m_wires.cend() || it.value() != Pin(op.out.comp, op.out.pin)) { return false; }
        m_wires.erase(it);
        return true;
    }

    case OpType::Move:
        if (Op *c = find(op.id)) { c->pos = op.pos; return true; }
        return false;

    case OpType::SetLabel:
        if (Op *c = find(op.id)) { c->label = op.label; return true; }
        return false;

    case OpType::SetSwitch:
        if (Op *c = find(op.id)) { c->on = op.on; return true; }
        return false;

    case OpType::SetFacing:
        if (op.facing > proto::kMaxFacing) { return false; }
        if (Op *c = find(op.id)) { c->facing = op.facing; return true; }
        return false;

    case OpType::SetInputs:
    {
        Op *c = find(op.id);
        if (!c || op.nIn == 0 || op.nIn > proto::kMaxInputs) { return false; }
        c->nIn = op.nIn;
        c->negated = op.negated;
        // Collaborators delete the wires on removed inputs without a
        // Disconnect op, so drop them here too
        for (auto it = m_wires.begin(); it != m_wires.end();)
        {
            const bool gone = it.key().first == op.id && it.key().second >= op.nIn;
            it = gone ? m_wires.erase(it) : std::next(it);
        }
        return true;
    }
    }
    return false;
}

QList<Op> CircuitSyncServer::snapshot() const
{
    QList<Op> ops;
    ops.reserve(1 + m_order.size() + m_wires.size());
    ops.append(Op{});   // Reset

    for (quint64 id : m_order)
    {
        ops.append(m_components.value(id));
    }

    for (auto it = m_wires.cbegin(); it != m_wires.cend(); ++it)
    {
        Op wire;
        wire.type = OpType::Connect;
        wire.out = {it.value().first, it.value().second};
        wire.in = {it.key().first, it.key().second};
        ops.append(wire);
    }
    return ops;
}
