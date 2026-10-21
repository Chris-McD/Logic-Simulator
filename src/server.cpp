/*****************************************************************************
 *
 * @file server.cpp
 * @author B. Landis
 * @date 2026-10-19
 *
 * @details
 * Implementation of CollabServer. See server.h for the protocol.
 *
 *****************************************************************************/

#include "server.h"

#include <QPointer>
#include <QRandomGenerator>
#include <QTcpSocket>

namespace
{

constexpr int kMaxPin = 63;
constexpr int kMaxLabel = 64;
constexpr int kMaxName = 32;

using protocol::pin_json;
using protocol::read_coord;
using protocol::read_int;

/// 128 random bits as 32 hex characters
QByteArray new_token()
{
    quint32 words[4];
    QRandomGenerator::system()->fillRange(words);
    return QByteArray(reinterpret_cast<const char *>(words), sizeof(words)).toHex();
}

} // namespace

CollabServer::CollabServer(QObject *parent) : QObject(parent)
{
    connect(&server_, &QTcpServer::newConnection,
            this, &CollabServer::on_new_connection);
    connect(&tick_, &QTimer::timeout, this, &CollabServer::on_tick);
    clock_.start();
    tick_.start(1000);
}

CollabServer::~CollabServer() { close(); }

bool CollabServer::listen(quint16 port, const QHostAddress &address)
{
    return server_.listen(address, port);
}

void CollabServer::close()
{
    server_.close();
    for (auto it = connections_.begin(); it != connections_.end(); ++it)
    {
        QTcpSocket *s = it.key();
        s->disconnect(this);    // don't run on_disconnected while clearing
        s->abort();
        s->deleteLater();
    }
    connections_.clear();
    clients_.clear();
}

QJsonObject CollabServer::snapshot() const
{
    QJsonArray comps;
    for (const auto &[id, p] : components_)
        comps.append(QJsonObject{{"id", id},
                                 {"kind", kind_name(p.kind)},
                                 {"label", p.label},
                                 {"x", p.x},
                                 {"y", p.y},
                                 {"state", state_name(p.state)}});
    QJsonArray wires;
    for (const auto &[id, w] : wires_)
        wires.append(QJsonObject{{"id", id},
                                 {"from", pin_json(w.from_id, w.from_pin)},
                                 {"to", pin_json(w.to_id, w.to_pin)}});
    return {{"components", comps}, {"wires", wires}};
}

/*****************************************************************************
 * Connections
 *****************************************************************************/

void CollabServer::on_new_connection()
{
    while (QTcpSocket *s = server_.nextPendingConnection())
    {
        if (connections_.size() >= kMaxConnections)
        {
            const QJsonObject body = error(503, "too many connections").body;
            s->write(http::response(503, protocol::to_bytes(body), false));
            connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            s->disconnectFromHost();
            continue;
        }

        Connection conn;
        conn.socket = s;
        conn.last_active = clock_.elapsed();
        connections_.insert(s, conn);

        connect(s, &QTcpSocket::readyRead, this,
                [this, s] { on_ready_read(s); });
        connect(s, &QTcpSocket::disconnected, this,
                [this, s] { on_disconnected(s); });
    }
}

void CollabServer::on_disconnected(QTcpSocket *socket)
{
    // A client whose poll socket drops stops being seen and times out
    // in on_tick, so only the connection is forgotten here.
    if (connections_.remove(socket))
        socket->deleteLater();
}

void CollabServer::on_ready_read(QTcpSocket *socket)
{
    auto it = connections_.find(socket);
    if (it == connections_.end()) return;
    Connection &conn = it.value();
    if (conn.closing)
    {
        socket->readAll();
        return;
    }
    conn.buffer += socket->readAll();
    conn.last_active = clock_.elapsed();

    // While a poll waits, requests behind it pile up unparsed: cap them.
    if (conn.buffer.size() > http::kMaxHeaderBytes + http::kMaxBodyBytes + 4)
    {
        conn.polling = false;
        respond(conn, 413, error(413, "too much data").body, false);
        return;
    }
    process(socket);
}

void CollabServer::process(QTcpSocket *socket)
{
    auto it = connections_.find(socket);
    if (it == connections_.end()) return;
    Connection &conn = it.value();

    while (!conn.closing && !conn.polling)
    {
        http::Request req;
        http::ParseError perr;
        const http::ParseStatus status = http::parse_request(conn.buffer, req, perr);
        if (status == http::ParseStatus::NeedMore) break;
        if (status == http::ParseStatus::Error)
        {
            respond(conn, perr.status, error(perr.status, perr.reason).body, false);
            break;
        }
        Reply reply;
        if (route(conn, req, reply))
            respond(conn, reply.status, reply.body, req.keep_alive);
    }
}

void CollabServer::respond(Connection &conn, int status, const QJsonObject &body,
                           bool keep_alive)
{
    conn.socket->write(http::response(status, protocol::to_bytes(body), keep_alive));
    conn.last_active = clock_.elapsed();
    if (!keep_alive)
    {
        conn.closing = true;
        // Queued so the connection isn't removed while it is being used
        QMetaObject::invokeMethod(conn.socket, &QTcpSocket::disconnectFromHost,
                                  Qt::QueuedConnection);
    }
}

void CollabServer::on_tick()
{
    const qint64 now = clock_.elapsed();

    QHash<int, bool> waiting;   // clients with a poll open
    for (auto it = connections_.begin(); it != connections_.end(); ++it)
    {
        Connection &conn = it.value();
        if (conn.polling && now >= conn.poll_deadline)
            finish_poll(conn, events_reply(conn.poll_since));
        else if (conn.polling)
            waiting.insert(conn.poll_client, true);
        else if (!conn.closing && now - conn.last_active > kIdleSocketMs)
        {
            conn.closing = true;
            QMetaObject::invokeMethod(conn.socket, &QTcpSocket::disconnectFromHost,
                                      Qt::QueuedConnection);
        }
    }

    QList<int> silent;
    for (const auto &[id, c] : clients_)
        if (!waiting.contains(id) && now - c.last_seen > kClientTimeoutMs)
            silent.append(id);
    for (int id : silent)
        drop_client(id);
}

/*****************************************************************************
 * Routing
 *****************************************************************************/

bool CollabServer::route(Connection &conn, const http::Request &req, Reply &reply)
{
    static const QHash<QString, QByteArray> methods = {
        {protocol::kHello,    "POST"},
        {protocol::kEdit,     "POST"},
        {protocol::kBye,      "POST"},
        {protocol::kEvents,   "GET"},
        {protocol::kSnapshot, "GET"},
    };
    const auto m = methods.find(req.path);
    if (m == methods.end())
    {
        reply = error(404, "no such endpoint");
        return true;
    }
    if (req.method != m.value())
    {
        reply = error(405, "use " + QString::fromLatin1(m.value()));
        return true;
    }

    if (req.path == protocol::kHello)
    {
        reply = handle_hello(req);
        return true;
    }

    Client *c = find_client(req);
    if (!c)
    {
        reply = error(401, "missing or unknown token, send hello");
        return true;
    }
    c->last_seen = clock_.elapsed();

    if (req.path == protocol::kEvents)
        return handle_events(conn, *c, req, reply);
    if (req.path == protocol::kEdit)
        reply = handle_edit(*c, req);
    else if (req.path == protocol::kSnapshot)
        reply = handle_snapshot();
    else
        reply = handle_bye(*c);
    return true;
}

CollabServer::Reply CollabServer::handle_hello(const http::Request &req)
{
    QString why;
    const auto msg = protocol::parse_object(req.body, &why);
    if (!msg) return error(400, why);
    if (msg->value("protocol").toInt(-1) != kProtocolVersion)
        return error(400, QString("protocol version %1 required").arg(kProtocolVersion),
                     *msg);
    if (int(clients_.size()) >= kMaxClients)
        return error(503, "server is full", *msg);

    Client c;
    c.id = next_client_id_++;
    c.token = new_token();
    c.last_seen = clock_.elapsed();
    c.name = msg->value("name").toString().trimmed().left(kMaxName);
    if (c.name.isEmpty()) c.name = QString("guest %1").arg(c.id);
    clients_[c.id] = c;

    QJsonObject welcome{{"type", "welcome"},
                        {"client", c.id},
                        {"name", c.name},
                        {"token", QString::fromLatin1(c.token)},
                        {"seq", seq_},
                        {"snapshot", snapshot()},
                        {"clients", client_list(c.id)}};
    if (msg->contains("req")) welcome["req"] = msg->value("req");

    publish({{"type", "joined"}, {"client", c.id}, {"name", c.name}});
    emit client_joined(c.id, c.name);
    return {200, welcome};
}

CollabServer::Reply CollabServer::handle_edit(Client &c, const http::Request &req)
{
    QString why;
    const auto msg = protocol::parse_object(req.body, &why);
    if (!msg) return error(400, why);
    const QString type = msg->value("type").toString();

    static const QHash<QString, Handler> handlers = {
        {"add_component",    &CollabServer::op_add_component},
        {"move_component",   &CollabServer::op_move_component},
        {"remove_component", &CollabServer::op_remove_component},
        {"connect",          &CollabServer::op_connect},
        {"disconnect",       &CollabServer::op_disconnect},
        {"set_input",        &CollabServer::op_set_input},
        {"clear",            &CollabServer::op_clear},
    };
    const auto h = handlers.find(type);
    if (h == handlers.end())
        return error(400, "unknown type", *msg);

    // Handlers read the request and replace its contents with the event to
    // log, so nothing the client sent is relayed unchecked.
    QJsonObject out = *msg;
    const QString problem = (this->*h.value())(out);
    if (!problem.isEmpty())
        return error(400, problem, *msg);
    out["type"] = type;
    out["by"] = c.id;
    if (msg->contains("req")) out["req"] = msg->value("req");
    return {200, publish(out)};
}

CollabServer::Reply CollabServer::handle_snapshot()
{
    return {200, {{"type", "snapshot"},
                  {"seq", seq_},
                  {"snapshot", snapshot()},
                  {"clients", client_list()}}};
}

CollabServer::Reply CollabServer::handle_bye(Client &c)
{
    drop_client(c.id);   // c is gone after this
    return {200, {{"type", "bye"}}};
}

bool CollabServer::handle_events(Connection &conn, Client &c,
                                 const http::Request &req, Reply &reply)
{
    bool ok = false;
    const qint64 since = req.query.queryItemValue("since").toLongLong(&ok);
    if (!ok || since < 0)
    {
        reply = error(400, "since must be a whole number");
        return true;
    }
    if (since > seq_)
    {
        reply = error(400, "since is ahead of the server");
        return true;
    }

    // Optional ?wait=<ms>, mostly so curl can ask without blocking
    qint64 wait = kPollWaitMs;
    if (req.query.hasQueryItem("wait"))
        wait = qBound(qint64(0), req.query.queryItemValue("wait").toLongLong(),
                     qint64(kPollWaitMs));

    if (since < seq_ || wait == 0)
    {
        reply = events_reply(since);
        return true;
    }

    conn.polling = true;
    conn.poll_client = c.id;
    conn.poll_since = since;
    conn.poll_deadline = clock_.elapsed() + wait;
    conn.poll_keep_alive = req.keep_alive;
    return false;
}

/*****************************************************************************
 * Event log
 *****************************************************************************/

QJsonObject CollabServer::publish(QJsonObject event)
{
    event["seq"] = ++seq_;
    log_.push_back(event);
    if (log_.size() > kMaxLogEvents)
        log_.pop_front();
    wake_polls();
    return event;
}

CollabServer::Reply CollabServer::events_reply(qint64 since) const
{
    // log_ holds events oldest+1 .. seq_
    const qint64 oldest = seq_ - qint64(log_.size());
    if (since < oldest)
        return error(410, "events after since are gone, GET the snapshot");

    QJsonArray events;
    for (auto i = size_t(since - oldest); i < log_.size(); ++i)
        events.append(log_[i]);
    return {200, {{"type", "events"}, {"seq", seq_}, {"events", events}}};
}

void CollabServer::finish_poll(Connection &conn, const Reply &reply)
{
    conn.polling = false;
    auto c = clients_.find(conn.poll_client);
    if (c != clients_.end()) c->second.last_seen = clock_.elapsed();
    respond(conn, reply.status, reply.body, conn.poll_keep_alive);

    // Requests that arrived behind the poll. Queued, since this may run
    // while another connection's request is being handled.
    if (!conn.closing && !conn.buffer.isEmpty())
        QMetaObject::invokeMethod(this, [this, s = QPointer<QTcpSocket>(conn.socket)] {
            if (s) process(s);
        }, Qt::QueuedConnection);
}

void CollabServer::wake_polls()
{
    for (auto it = connections_.begin(); it != connections_.end(); ++it)
    {
        Connection &conn = it.value();
        if (conn.polling && conn.poll_since < seq_)
            finish_poll(conn, events_reply(conn.poll_since));
    }
}

/*****************************************************************************
 * Clients
 *****************************************************************************/

CollabServer::Client *CollabServer::find_client(const http::Request &req)
{
    const QByteArray token = req.header(protocol::kTokenHeader);
    if (token.isEmpty()) return nullptr;
    for (auto &[id, c] : clients_)
        if (c.token == token) return &c;
    return nullptr;
}

void CollabServer::drop_client(int id)
{
    auto it = clients_.find(id);
    if (it == clients_.end()) return;
    const Client c = it->second;
    clients_.erase(it);

    for (auto ct = connections_.begin(); ct != connections_.end(); ++ct)
        if (ct->polling && ct->poll_client == id)
            finish_poll(ct.value(), error(401, "session ended"));

    publish({{"type", "left"}, {"client", c.id}, {"name", c.name}});
    emit client_left(c.id, c.name);
}

QJsonArray CollabServer::client_list(int except) const
{
    QJsonArray out;
    for (const auto &[id, c] : clients_)
        if (id != except)
            out.append(QJsonObject{{"client", id}, {"name", c.name}});
    return out;
}

CollabServer::Reply CollabServer::error(int status, const QString &reason,
                                        const QJsonObject &request)
{
    QJsonObject out{{"type", "error"}, {"reason", reason}};
    if (request.contains("type")) out["request"] = request["type"];
    if (request.contains("req")) out["req"] = request["req"];
    return {status, out};
}

/*****************************************************************************
 * Edits. Each one checks the request in msg, changes the document, and
 * leaves the event to log in msg.
 *****************************************************************************/

QString CollabServer::op_add_component(QJsonObject &msg)
{
    const auto kind = kind_from_name(msg.value("kind").toString());
    const auto x = read_coord(msg.value("x"));
    const auto y = read_coord(msg.value("y"));
    if (!kind) return "unknown kind";
    if (!x || !y) return "x and y must be numbers";

    Placed p;
    p.kind = *kind;
    p.x = *x;
    p.y = *y;
    p.state = (*kind == BasicComponents::SWITCH) ? State::OFF : State::U;
    if (msg.contains("state"))
    {
        const auto s = state_from_name(msg.value("state"));
        if (!s) return "invalid state";
        p.state = *s;
    }

    const qint64 id = next_object_id_++;
    p.label = msg.value("label").toString().trimmed().left(kMaxLabel);
    if (p.label.isEmpty())
        p.label = kind_name(p.kind) + QString::number(id);
    components_[id] = p;

    msg = {{"id", id},
           {"kind", kind_name(p.kind)},
           {"label", p.label},
           {"x", p.x},
           {"y", p.y},
           {"state", state_name(p.state)}};
    return {};
}

QString CollabServer::op_move_component(QJsonObject &msg)
{
    const auto id = read_int(msg.value("id"), 1, next_object_id_);
    const auto x = read_coord(msg.value("x"));
    const auto y = read_coord(msg.value("y"));
    if (!id || !components_.count(*id)) return "no such component";
    if (!x || !y) return "x and y must be numbers";

    Placed &p = components_[*id];
    p.x = *x;
    p.y = *y;
    msg = {{"id", *id}, {"x", p.x}, {"y", p.y}};
    return {};
}

QString CollabServer::op_remove_component(QJsonObject &msg)
{
    const auto id = read_int(msg.value("id"), 1, next_object_id_);
    if (!id || !components_.count(*id)) return "no such component";

    QJsonArray removed;
    for (auto it = wires_.begin(); it != wires_.end();)
    {
        if (it->second.from_id == *id || it->second.to_id == *id)
        {
            removed.append(it->first);
            it = wires_.erase(it);
        }
        else
            ++it;
    }
    components_.erase(*id);
    msg = {{"id", *id}, {"wires", removed}};
    return {};
}

QString CollabServer::op_connect(QJsonObject &msg)
{
    const QJsonObject from = msg.value("from").toObject();
    const QJsonObject to = msg.value("to").toObject();
    const auto from_id = read_int(from.value("id"), 1, next_object_id_);
    const auto to_id = read_int(to.value("id"), 1, next_object_id_);
    const auto from_pin = read_int(from.value("pin"), 0, kMaxPin);
    const auto to_pin = read_int(to.value("pin"), 0, kMaxPin);
    if (!from_id || !components_.count(*from_id) ||
        !to_id || !components_.count(*to_id))
        return "no such component";
    if (!from_pin || !to_pin) return "invalid pin";
    if (components_[*from_id].kind == BasicComponents::LED)
        return "LED has no output pin";
    if (components_[*to_id].kind == BasicComponents::SWITCH)
        return "SWITCH has no input pin";

    // An input can only be driven by one wire: replace any existing one.
    QJsonValue replaced = QJsonValue::Null;
    for (auto it = wires_.begin(); it != wires_.end(); ++it)
    {
        const Wire &w = it->second;
        if (w.to_id != *to_id || w.to_pin != *to_pin) continue;
        if (w.from_id == *from_id && w.from_pin == *from_pin)
            return "already connected";
        replaced = it->first;
        wires_.erase(it);
        break;
    }

    const qint64 id = next_object_id_++;
    wires_[id] = Wire{*from_id, int(*from_pin), *to_id, int(*to_pin)};
    msg = {{"id", id},
           {"from", pin_json(*from_id, int(*from_pin))},
           {"to", pin_json(*to_id, int(*to_pin))},
           {"replaced", replaced}};
    return {};
}

QString CollabServer::op_disconnect(QJsonObject &msg)
{
    const auto id = read_int(msg.value("id"), 1, next_object_id_);
    if (!id || !wires_.count(*id)) return "no such wire";
    wires_.erase(*id);
    msg = {{"id", *id}};
    return {};
}

QString CollabServer::op_set_input(QJsonObject &msg)
{
    const auto id = read_int(msg.value("id"), 1, next_object_id_);
    const auto state = state_from_name(msg.value("state"));
    if (!id || !components_.count(*id)) return "no such component";
    if (components_[*id].kind != BasicComponents::SWITCH)
        return "not an input switch";
    if (!state) return "invalid state";

    components_[*id].state = *state;
    msg = {{"id", *id}, {"state", state_name(*state)}};
    return {};
}

QString CollabServer::op_clear(QJsonObject &msg)
{
    // ids keep counting up so a late message can't hit a new object
    components_.clear();
    wires_.clear();
    msg = {};
    return {};
}
