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
#include <QDebug>
#include "core/utils.h"
#include "ui/subcircuit/subcircuit-json.h"

using proto::Op;
using proto::OpType;

CircuitSyncServer::CircuitSyncServer(quint16 port, QObject* parent)
    : QObject(parent),
      server_(new QWebSocketServer(QStringLiteral("Logic Simulator"),
                                   QWebSocketServer::NonSecureMode, this))
{
    // Start listening on all available network interfaces
    if (server_->listen(QHostAddress::Any, port))
    {
        qDebug() << "Circuit sync server listening on port" << port;
        connect(server_, &QWebSocketServer::newConnection, this,
                &CircuitSyncServer::onCollaboratorJoined);
    }
    else
    {
        qDebug() << "Circuit sync server failed to start:"
                 << server_->errorString();
    }
}

CircuitSyncServer::~CircuitSyncServer()
{
    server_->close();
    qDeleteAll(collaborators_);
}

void CircuitSyncServer::send(QWebSocket* to, const QByteArray& bytes)
{
    proto::logWire("server ->", to->peerAddress().toString(), bytes);
    to->sendBinaryMessage(bytes);
}

void CircuitSyncServer::onCollaboratorJoined()
{
    QWebSocket* collaborator = server_->nextPendingConnection();
    if (!collaborator)
    {
        return;
    }

    qDebug() << "Collaborator joined:"
             << collaborator->peerAddress().toString();

    collaborator->setMaxAllowedIncomingMessageSize(proto::K_MAX_MESSAGE_BYTES);
    connect(collaborator, &QWebSocket::binaryMessageReceived, this,
            &CircuitSyncServer::onMessageReceived);
    connect(collaborator, &QWebSocket::disconnected, this,
            &CircuitSyncServer::onCollaboratorLeft);

    collaborators_.append(collaborator);
    connection_count_.store(static_cast<int>(collaborators_.size()),
                            std::memory_order_relaxed);

    // Ids are never reused within a session, so a late message about a user
    // who left can't be mistaken for someone new. 0 means "not set".
    if (++last_user_id_ == 0)
    {
        ++last_user_id_;
    }
    const quint16 user = last_user_id_;
    user_ids_.insert(collaborator, user);

    // Bring the new collaborator up to date with the shared circuit and the
    // library ordered so far. The circuit may be empty while the library is
    // not (a guest can join before the host shares), and the library still
    // belongs in the snapshot
    if (has_circuit_ || !library_.isEmpty())
    {
        collaborator->sendBinaryMessage(
            proto::encode({proto::MsgType::OPS, 0, snapshot()}));
    }

    // ...then tell them who they are and where everyone else is
    proto::Message welcome {proto::MsgType::WELCOME, 0, {}};
    welcome.user = user;
    send(collaborator, proto::encode(welcome));
    for (const QByteArray& cursor : std::as_const(cursors_))
    {
        collaborator->sendBinaryMessage(cursor);
    }
    for (const proto::Message& sel : std::as_const(selections_))
    {
        send(collaborator, proto::encode(sel));
    }
}

void CircuitSyncServer::sendToOthers(QWebSocket* except,
                                     const QByteArray& bytes)
{
    for (QWebSocket* collaborator : std::as_const(collaborators_))
    {
        if (collaborator != except)
        {
            collaborator->sendBinaryMessage(bytes);
        }
    }
}

void CircuitSyncServer::onPresence(QWebSocket* author, proto::Message msg)
{
    msg.user = user_ids_.value(author);
    if (msg.user == 0)
    {
        return;
    }

    if (msg.type == proto::MsgType::CURSOR)
    {
        const QByteArray bytes = proto::encode(msg);
        cursors_.insert(msg.user, bytes);
        sendToOthers(author, bytes);
        return;
    }

    // Select: the sender gets whatever it asked for that nobody else holds.
    // The rest is left out; when the sender hears who holds it, it deselects
    // it on its side (CircuitScene::setRemoteSelection).
    releaseLocks(msg.user);

    proto::Message granted {proto::MsgType::SELECT, 0, {}};
    granted.user = msg.user;
    for (quint64 id : std::as_const(msg.comps))
    {
        if (!comp_owner_.contains(id))
        {
            comp_owner_.insert(id, msg.user);
            granted.comps.append(id);
        }
    }
    for (const proto::PinRef& p : std::as_const(msg.wires))
    {
        const Pin pin(p.comp, p.pin);
        if (!wire_owner_.contains(pin))
        {
            wire_owner_.insert(pin, msg.user);
            granted.wires.append(p);
        }
    }

    if (granted.comps.isEmpty() && granted.wires.isEmpty())
    {
        selections_.remove(msg.user);
    }
    else
    {
        selections_.insert(msg.user, granted);
    }

    const QByteArray bytes = proto::encode(granted);
    proto::logWire("server ->", QStringLiteral("others"), bytes);
    sendToOthers(author, bytes);
}

void CircuitSyncServer::releaseLocks(quint16 user)
{
    const proto::Message old = selections_.take(user);
    for (quint64 id : old.comps)
    {
        if (comp_owner_.value(id) == user)
        {
            comp_owner_.remove(id);
        }
    }
    for (const proto::PinRef& p : old.wires)
    {
        const Pin pin(p.comp, p.pin);
        if (wire_owner_.value(pin) == user)
        {
            wire_owner_.remove(pin);
        }
    }
}

void CircuitSyncServer::onMessageReceived(const QByteArray& data)
{
    auto* author = qobject_cast<QWebSocket*>(sender());
    if (!author)
    {
        return;
    }

    const std::optional<proto::Message> msg = proto::decode(data);
    if (msg && (msg->type == proto::MsgType::CURSOR ||
                msg->type == proto::MsgType::SELECT))
    {
        onPresence(author, *msg);
        return;
    }
    if (!msg || msg->type != proto::MsgType::OPS)
    {
        qDebug() << "Rejected invalid message from"
                 << author->peerAddress().toString();
        return;
    }

    // Ops that change nothing are dropped here instead of being relayed
    proto::Message relay {proto::MsgType::OPS, 0, {}};
    for (const Op& op : msg->ops)
    {
        if (apply(op))
        {
            relay.ops.append(op);
        }
    }

    // The ack must go out before anything relayed later, so the author knows
    // which ops from others were ordered before its batch and which after
    author->sendBinaryMessage(
        proto::encode({proto::MsgType::ACK, msg->seq, {}}));

    if (relay.ops.isEmpty())
    {
        return;
    }

    sendToOthers(author, proto::encode(relay));
}

void CircuitSyncServer::onCollaboratorLeft()
{
    auto* collaborator = qobject_cast<QWebSocket*>(sender());
    if (!collaborator)
    {
        return;
    }

    qDebug() << "Collaborator left:" << collaborator->peerAddress().toString();
    collaborators_.removeAll(collaborator);
    connection_count_.store(static_cast<int>(collaborators_.size()),
                            std::memory_order_relaxed);
    collaborator->deleteLater();

    // Everyone else drops their cursor and unlocks what they had selected
    const quint16 user = user_ids_.take(collaborator);
    if (user == 0)
    {
        return;
    }
    releaseLocks(user);
    cursors_.remove(user);

    proto::Message left {proto::MsgType::LEFT, 0, {}};
    left.user = user;
    sendToOthers(nullptr, proto::encode(left));
}

bool CircuitSyncServer::apply(const Op& op)
{
    // Must accept exactly the ops CircuitSync::applyRemote() can carry out,
    // or the server's copy would drift from the collaborators' circuits
    auto find = [this](quint64 id) -> Op* {
        auto it = components_.find(id);
        return it == components_.end() ? nullptr : &*it;
    };

    // A subcircuit's definition must parse, and declare the pins its op says
    // it has, or Connect ops could not be checked against it
    auto valid_def = [](const QByteArray& bytes, int n_in, int n_out) {
        const std::optional<SubcircuitDef> def = subcircuitFromBytes(bytes);
        return def && int(def->inputs.size()) == n_in &&
               int(def->outputs.size()) == n_out;
    };

    switch (op.type)
    {
    case OpType::RESET:
        components_.clear();
        order_.clear();
        wires_.clear();
        has_circuit_ = true;
        return true;

    case OpType::ADD:
        if (find(op.id) || op.kind > quint8(BasicComponents::ODD_PARITY) ||
            op.facing > proto::K_MAX_FACING || op.nIn > proto::K_MAX_INPUTS)
        {
            return false;
        }
        if (op.kind == quint8(BasicComponents::QTCIRCUIT) &&
            !valid_def(op.def, op.nIn, op.nOut))
        {
            return false;
        }
        components_.insert(op.id, op);
        order_.append(op.id);
        return true;

    case OpType::REMOVE:
        if (!find(op.id))
        {
            return false;
        }
        components_.remove(op.id);
        order_.removeOne(op.id);
        for (auto it = wires_.begin(); it != wires_.end();)
        {
            const bool attached =
                it.key().first == op.id || it.value().first == op.id;
            it = attached ? wires_.erase(it) : std::next(it);
        }
        return true;

    case OpType::CONNECT:
    {
        const Op* from = find(op.out.comp);
        const Op* to = find(op.in.comp);
        if (!from || !to || from == to || op.out.pin >= from->nOut ||
            op.in.pin >= to->nIn)
        {
            return false;
        }
        wires_.insert(Pin(op.in.comp, op.in.pin), Pin(op.out.comp, op.out.pin));
        return true;
    }

    case OpType::DISCONNECT:
    {
        const auto it = wires_.constFind(Pin(op.in.comp, op.in.pin));
        if (it == wires_.cend() || it.value() != Pin(op.out.comp, op.out.pin))
        {
            return false;
        }
        wires_.erase(it);
        return true;
    }

    case OpType::MOVE:
        if (Op* c = find(op.id))
        {
            c->pos = op.pos;
            return true;
        }
        return false;

    case OpType::SET_LABEL:
        if (Op* c = find(op.id))
        {
            c->label = op.label;
            return true;
        }
        return false;

    case OpType::SET_SWITCH:
        if (Op* c = find(op.id))
        {
            c->on = op.on;
            return true;
        }
        return false;

    case OpType::SET_FACING:
        if (op.facing > proto::K_MAX_FACING)
        {
            return false;
        }
        if (Op* c = find(op.id))
        {
            c->facing = op.facing;
            return true;
        }
        return false;

    case OpType::SET_INPUTS:
    {
        Op* c = find(op.id);
        if (!c || op.nIn == 0 || op.nIn > proto::K_MAX_INPUTS)
        {
            return false;
        }
        // A subcircuit's pins come from its definition and can't change
        if (c->kind == quint8(BasicComponents::QTCIRCUIT) && op.nIn != c->nIn)
        {
            return false;
        }
        c->nIn = op.nIn;
        c->negated = op.negated;
        // Collaborators delete the wires on removed inputs without a
        // Disconnect op, so drop them here too
        for (auto it = wires_.begin(); it != wires_.end();)
        {
            const bool gone =
                it.key().first == op.id && it.key().second >= op.nIn;
            it = gone ? wires_.erase(it) : std::next(it);
        }
        return true;
    }

    case OpType::SET_DEFINITION:
    {
        Op* c = find(op.id);
        if (!c || c->kind != quint8(BasicComponents::QTCIRCUIT) ||
            !valid_def(op.def, c->nIn, c->nOut))
        {
            return false;
        }
        c->def = op.def;
        return true;
    }

    // Library ops are relayed as they are, so every client sees them in the
    // server's order; the server tracks them too, so a joiner's snapshot
    // carries the library (doc/networking.md, "Subcircuit library sync")
    case OpType::LIBRARY_SET:
    {
        // A definition that does not parse would be ignored by every
        // client, so it must not be ordered
        const std::optional<SubcircuitDef> def = subcircuitFromBytes(op.def);
        if (!def)
            return false;
        library_[QString::fromStdString(def->name)] = *def;
        return true;
    }

    case OpType::LIBRARY_RENAME:
    {
        // Mirror the rename onto the tracked entry, as every peer does: the
        // definition follows the new name. An unknown name is peer-local
        // state the server never saw
        const QString from = op.label;
        const QString to = op.new_name;
        if (library_.contains(from))
        {
            SubcircuitDef def = library_.take(from);
            def.name = to.toStdString();
            library_.insert(to, def);
        }
        return true;
    }

    case OpType::LIBRARY_DELETE:
        // Names are free-form strings; there is nothing to check against
        library_.remove(op.label);
        return true;
    }
    return false;
}

QList<Op> CircuitSyncServer::snapshot() const
{
    QList<Op> ops;
    ops.reserve(1 + order_.size() + wires_.size() + library_.size());
    ops.append(Op {}); // Reset

    for (quint64 id : order_)
    {
        ops.append(components_.value(id));
    }

    for (auto it = wires_.cbegin(); it != wires_.cend(); ++it)
    {
        Op wire;
        wire.type = OpType::CONNECT;
        wire.out = {it.value().first, it.value().second};
        wire.in = {it.key().first, it.key().second};
        ops.append(wire);
    }

    // The library entries ordered so far, as upserts after the circuit ops:
    // the joiner adopts them like any LibrarySet. The snapshot's Reset only
    // clears the scene, so the upserts survive it
    for (auto it = library_.cbegin(); it != library_.cend(); ++it)
    {
        Op lib;
        lib.type = OpType::LIBRARY_SET;
        lib.label = it.key();
        lib.def = subcircuitToBytes(it.value());
        ops.append(lib);
    }
    return ops;
}
