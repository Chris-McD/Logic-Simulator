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

#include <QJsonDocument>
#include <QJsonParseError>
#include <QTcpSocket>
#include <cmath>

namespace
{

/// Wire names for every BasicComponents id
const std::pair<const char *, BasicComponents> kKinds[] = {
    {"SWITCH",              BasicComponents::SWITCH},
    {"NOT",                 BasicComponents::NOT},
    {"AND",                 BasicComponents::AND},
    {"NAND",                BasicComponents::NAND},
    {"OR",                  BasicComponents::OR},
    {"XOR",                 BasicComponents::XOR},
    {"NOR",                 BasicComponents::NOR},
    {"XNOR",                BasicComponents::XNOR},
    {"EVEN_PARITY",         BasicComponents::EVEN_PARITY},
    {"ODD_PARITY",          BasicComponents::ODD_PARITY},
    {"BUFFER",              BasicComponents::BUFFER},
    {"CONTROLLED_BUFFER",   BasicComponents::CONTROLLED_BUFFER},
    {"CONTROLLED_INVERTER", BasicComponents::CONTROLLED_INVERTER},
    {"LED",                 BasicComponents::LED},
};

constexpr int kMaxPin = 63;
constexpr int kMaxLabel = 64;
constexpr int kMaxName = 32;

/// Reads a whole number in [lo, hi] from a JSON value
std::optional<qint64> read_int(const QJsonValue &v, qint64 lo, qint64 hi)
{
    if (!v.isDouble()) return std::nullopt;
    const double d = v.toDouble();
    if (d != std::floor(d) || d < double(lo) || d > double(hi))
        return std::nullopt;
    return qint64(d);
}

/// Reads a finite coordinate from a JSON value
std::optional<double> read_coord(const QJsonValue &v)
{
    if (!v.isDouble() || !std::isfinite(v.toDouble())) return std::nullopt;
    return v.toDouble();
}

QJsonObject pin_json(qint64 id, int pin)
{
    return {{"id", id}, {"pin", pin}};
}

} // namespace

QString state_name(State s)
{
    switch (s)
    {
        case State::ON:  return "ON";
        case State::OFF: return "OFF";
        case State::Z:   return "Z";
        default:         return "U";
    }
}

std::optional<State> state_from_name(const QJsonValue &v)
{
    const QString s = v.toString();
    if (s == "ON")  return State::ON;
    if (s == "OFF") return State::OFF;
    if (s == "Z")   return State::Z;
    if (s == "U")   return State::U;
    return std::nullopt;
}

std::optional<BasicComponents> kind_from_name(const QString &name)
{
    for (const auto &[n, k] : kKinds)
        if (name == QLatin1String(n)) return k;
    return std::nullopt;
}

QString kind_name(BasicComponents kind)
{
    for (const auto &[n, k] : kKinds)
        if (k == kind) return QString::fromLatin1(n);
    return {};
}

CollabServer::CollabServer(QObject *parent) : QObject(parent)
{
    connect(&server_, &QTcpServer::newConnection,
            this, &CollabServer::on_new_connection);
}

CollabServer::~CollabServer() { close(); }

bool CollabServer::listen(quint16 port, const QHostAddress &address)
{
    return server_.listen(address, port);
}

void CollabServer::close()
{
    server_.close();
    for (auto it = clients_.begin(); it != clients_.end(); ++it)
    {
        QTcpSocket *s = it.key();
        s->disconnect(this);    // don't run on_disconnected while clearing
        s->abort();
        s->deleteLater();
    }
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
        if (clients_.size() >= kMaxClients)
        {
            s->write(QJsonDocument(QJsonObject{{"type", "error"},
                                               {"reason", "server is full"}})
                         .toJson(QJsonDocument::Compact) + '\n');
            connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            s->disconnectFromHost();
            continue;
        }

        Client c;
        c.id = next_client_id_++;
        c.socket = s;
        clients_.insert(s, c);

        connect(s, &QTcpSocket::readyRead, this,
                [this, s] { on_ready_read(s); });
        connect(s, &QTcpSocket::disconnected, this,
                [this, s] { on_disconnected(s); });
    }
}

void CollabServer::on_disconnected(QTcpSocket *socket)
{
    auto it = clients_.find(socket);
    if (it == clients_.end()) return;
    const Client c = it.value();
    clients_.erase(it);
    socket->deleteLater();

    if (c.greeted)
    {
        broadcast({{"type", "left"}, {"client", c.id}, {"name", c.name}});
        emit client_left(c.id, c.name);
    }
}

void CollabServer::on_ready_read(QTcpSocket *socket)
{
    auto it = clients_.find(socket);
    if (it == clients_.end()) return;
    Client &c = it.value();
    if (c.kicked)
    {
        socket->readAll();
        return;
    }

    c.buffer += socket->readAll();
    qsizetype nl;
    while (!c.kicked && (nl = c.buffer.indexOf('\n')) >= 0)
    {
        const QByteArray line = c.buffer.left(nl).trimmed();
        c.buffer.remove(0, nl + 1);
        if (!line.isEmpty()) handle_line(c, line);
    }
    if (!c.kicked && c.buffer.size() > kMaxLineBytes)
        kick(c, "message too long");
}

/*****************************************************************************
 * Message dispatch
 *****************************************************************************/

void CollabServer::handle_line(Client &c, const QByteArray &line)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
    {
        send_error(c, "invalid JSON", {});
        return;
    }
    const QJsonObject msg = doc.object();
    const QString type = msg.value("type").toString();

    if (!c.greeted)
    {
        if (type == "hello") handle_hello(c, msg);
        else                 send_error(c, "send hello first", msg);
        return;
    }

    if (type == "ping")
    {
        QJsonObject out{{"type", "pong"}};
        if (msg.contains("req")) out["req"] = msg["req"];
        send(c, out);
        return;
    }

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
    {
        send_error(c, "unknown type", msg);
        return;
    }

    // Handlers read the request and replace its contents with the edit to
    // broadcast, so nothing the client sent is relayed unchecked.
    QJsonObject out = msg;
    const QString error = (this->*h.value())(out);
    if (!error.isEmpty())
    {
        send_error(c, error, msg);
        return;
    }
    out["type"] = type;
    out["seq"] = ++seq_;
    out["by"] = c.id;
    if (msg.contains("req")) out["req"] = msg["req"];
    broadcast(out);
}

void CollabServer::handle_hello(Client &c, const QJsonObject &msg)
{
    if (msg.value("protocol").toInt(-1) != kProtocolVersion)
    {
        kick(c, QString("protocol version %1 required").arg(kProtocolVersion));
        return;
    }
    QString name = msg.value("name").toString().trimmed().left(kMaxName);
    if (name.isEmpty()) name = QString("guest %1").arg(c.id);

    c.name = name;
    c.greeted = true;

    QJsonArray others;
    for (const Client &o : std::as_const(clients_))
        if (o.greeted && o.id != c.id)
            others.append(QJsonObject{{"client", o.id}, {"name", o.name}});

    QJsonObject welcome{{"type", "welcome"},
                        {"client", c.id},
                        {"name", c.name},
                        {"seq", seq_},
                        {"snapshot", snapshot()},
                        {"clients", others}};
    if (msg.contains("req")) welcome["req"] = msg["req"];
    send(c, welcome);

    broadcast({{"type", "joined"}, {"client", c.id}, {"name", c.name}});
    emit client_joined(c.id, c.name);
}

/*****************************************************************************
 * Edits. Each one checks the request in msg, changes the document, and
 * leaves the message to broadcast in msg.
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

/*****************************************************************************
 * Sending
 *****************************************************************************/

void CollabServer::send(Client &c, const QJsonObject &msg)
{
    c.socket->write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n');
}

void CollabServer::broadcast(const QJsonObject &msg)
{
    const QByteArray line =
        QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n';
    for (Client &c : clients_)
        if (c.greeted && !c.kicked) c.socket->write(line);
}

void CollabServer::send_error(Client &c, const QString &reason,
                              const QJsonObject &request)
{
    QJsonObject out{{"type", "error"}, {"reason", reason}};
    if (request.contains("type")) out["request"] = request["type"];
    if (request.contains("req")) out["req"] = request["req"];
    send(c, out);
}

void CollabServer::kick(Client &c, const QString &reason)
{
    send_error(c, reason, {});
    c.kicked = true;
    // Queued so the client isn't removed while its input is being read
    QMetaObject::invokeMethod(c.socket, &QTcpSocket::disconnectFromHost,
                              Qt::QueuedConnection);
}
