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

#include "server.h"
#include "utils.h"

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

    // Bring the new collaborator up to date with the shared circuit
    if (m_hasCircuit)
    {
        collaborator->sendBinaryMessage(proto::encode({proto::MsgType::Ops, 0, snapshot()}));
    }
}

void CircuitSyncServer::onMessageReceived(const QByteArray &data)
{
    QWebSocket *author = qobject_cast<QWebSocket *>(sender());
    if (!author) { return; }

    const std::optional<proto::Message> msg = proto::decode(data);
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

    const QByteArray bytes = proto::encode(relay);
    for (QWebSocket *collaborator : std::as_const(m_collaborators))
    {
        if (collaborator != author)
        {
            collaborator->sendBinaryMessage(bytes);
        }
    }
}

void CircuitSyncServer::onCollaboratorLeft()
{
    QWebSocket *collaborator = qobject_cast<QWebSocket *>(sender());
    if (!collaborator) { return; }

    qDebug() << "Collaborator left:" << collaborator->peerAddress().toString();
    m_collaborators.removeAll(collaborator);
    collaborator->deleteLater();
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
        if (find(op.id) || op.kind > quint8(BasicComponents::ODD_PARITY)) { return false; }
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
