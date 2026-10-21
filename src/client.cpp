/*****************************************************************************
 *
 * @file client.cpp
 * @author B. Landis
 * @date 2026-10-20
 *
 * @details
 * Implementation of CollabClient. See client.h and server.h.
 *
 *****************************************************************************/

#include "client.h"

#include <QNetworkReply>
#include <QTimer>

#include "server.h"

CollabClient::CollabClient(QObject *parent) : QObject(parent) {}

CollabClient::~CollabClient()
{
    if (is_connected()) disconnect_from_server();
}

void CollabClient::connect_to(const QString &host, quint16 port, const QString &name)
{
    reset();
    base_ = QUrl();
    base_.setScheme("http");
    base_.setHost(host);
    base_.setPort(port);
    name_ = name;
    send_hello();
}

void CollabClient::disconnect_from_server()
{
    if (is_connected())
    {
        // Fire and forget: the server drops us on a timeout anyway
        QNetworkReply *r = net_.post(make_request(protocol::kBye), "{}");
        connect(r, &QNetworkReply::finished, r, &QObject::deleteLater);
    }
    reset();
    emit disconnected();
}

void CollabClient::reset()
{
    ++session_;   // replies still in flight are ignored from here on
    if (poll_) poll_->abort();
    hello_pending_ = false;
    token_.clear();
    client_id_ = 0;
    seq_ = 0;
    outbox_.clear();
    sending_ = 0;
    retry_ms_ = 500;
    error_shown_ = false;
}

/*****************************************************************************
 * Requests
 *****************************************************************************/

int CollabClient::add_component(BasicComponents kind, const QPointF &pos,
                                const QString &label)
{
    QJsonObject msg{{"type", "add_component"},
                    {"kind", kind_name(kind)},
                    {"x", pos.x()},
                    {"y", pos.y()}};
    if (!label.isEmpty()) msg["label"] = label;
    return send_edit(msg);
}

int CollabClient::move_component(qint64 id, const QPointF &pos)
{
    return send_edit({{"type", "move_component"}, {"id", id},
                      {"x", pos.x()}, {"y", pos.y()}});
}

int CollabClient::remove_component(qint64 id)
{
    return send_edit({{"type", "remove_component"}, {"id", id}});
}

int CollabClient::connect_pins(qint64 from_id, int from_pin, qint64 to_id, int to_pin)
{
    return send_edit({{"type", "connect"},
                      {"from", protocol::pin_json(from_id, from_pin)},
                      {"to", protocol::pin_json(to_id, to_pin)}});
}

int CollabClient::disconnect_wire(qint64 id)
{
    return send_edit({{"type", "disconnect"}, {"id", id}});
}

int CollabClient::set_input(qint64 id, State state)
{
    return send_edit({{"type", "set_input"}, {"id", id},
                      {"state", state_name(state)}});
}

int CollabClient::clear()
{
    return send_edit({{"type", "clear"}});
}

int CollabClient::send_edit(QJsonObject msg)
{
    const int req = next_req_++;
    msg["req"] = req;

    // A newer move replaces one of the same component still waiting
    // (not the one in flight, which is always first)
    if (msg.value("type") == "move_component")
        for (qsizetype i = sending_ ? 1 : 0; i < outbox_.size(); ++i)
            if (outbox_[i].value("type") == "move_component" &&
                outbox_[i].value("id") == msg.value("id"))
            {
                outbox_[i] = msg;
                return req;
            }

    outbox_.append(msg);
    pump();
    return req;
}

/*****************************************************************************
 * HTTP plumbing
 *****************************************************************************/

QNetworkRequest CollabClient::make_request(const char *path, const QUrlQuery &query) const
{
    QUrl url = base_;
    url.setPath(QString::fromLatin1(path));
    url.setQuery(query);
    QNetworkRequest r(url);
    r.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    if (!token_.isEmpty()) r.setRawHeader(protocol::kTokenHeader, token_);
    r.setTransferTimeout(kRequestTimeoutMs);
    return r;
}

// Calls done once the reply finishes, unless the session changed meanwhile.
// status is the HTTP status, or 0 when there was no usable answer (the body
// then holds just a "reason").
void CollabClient::watch(QNetworkReply *reply, Done done)
{
    const int session = session_;
    connect(reply, &QNetworkReply::finished, this, [this, reply, session, done] {
        reply->deleteLater();
        if (session != session_) return;

        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 0)
        {
            done(0, {{"reason", reply->errorString()}});
            return;
        }
        QString why;
        const auto body = protocol::parse_object(reply->readAll(), &why);
        if (!body || !body->value("type").isString())
        {
            done(0, {{"reason", "bad reply from server: " +
                                (body ? QString("no type") : why)}});
            return;
        }
        done(status, *body);
    });
}

void CollabClient::retry_later(void (CollabClient::*step)())
{
    const int session = session_;
    QTimer::singleShot(retry_ms_, this, [this, session, step] {
        if (session == session_) (this->*step)();
    });
    retry_ms_ = qMin(retry_ms_ * 2, kMaxRetryMs);
}

void CollabClient::report(const QString &reason)
{
    if (error_shown_) return;
    error_shown_ = true;
    emit connection_error(reason);
}

/*****************************************************************************
 * Session
 *****************************************************************************/

void CollabClient::send_hello()
{
    hello_pending_ = true;
    const QJsonObject hello{{"type", "hello"},
                            {"name", name_},
                            {"protocol", protocol::kVersion}};
    watch(net_.post(make_request(protocol::kHello), protocol::to_bytes(hello)),
          [this](int status, const QJsonObject &body) {
              if (status == 200 && body.value("type") == "welcome")
              {
                  handle_welcome(body);
                  return;
              }
              if (status == 0 || status >= 500)
              {
                  // Not reachable, or full: keep trying
                  report(body.value("reason").toString());
                  retry_later(&CollabClient::send_hello);
                  return;
              }
              // Wrong protocol version or similar: retrying won't help
              const QString reason = body.value("reason").toString();
              reset();
              emit connection_error(reason);
              emit disconnected();
          });
}

void CollabClient::handle_welcome(const QJsonObject &msg)
{
    const auto client = protocol::read_int(msg.value("client"), 1, INT_MAX);
    const auto seq = protocol::read_int(msg.value("seq"), 0, LLONG_MAX);
    const QJsonObject snapshot = msg.value("snapshot").toObject();
    const QByteArray token = msg.value("token").toString().toLatin1();
    if (!client || !seq || token.isEmpty() ||
        !snapshot.value("components").isArray() || !snapshot.value("wires").isArray())
    {
        report("bad welcome from server");
        retry_later(&CollabClient::send_hello);
        return;
    }

    hello_pending_ = false;
    token_ = token;
    client_id_ = int(*client);
    seq_ = *seq;
    retry_ms_ = 500;
    error_shown_ = false;

    emit welcomed(client_id_, msg.value("name").toString());
    emit snapshot_received(snapshot);
    for (const QJsonValue &v : msg.value("clients").toArray())
    {
        const QJsonObject o = v.toObject();
        emit peer_joined(o.value("client").toInt(), o.value("name").toString());
    }

    // Anything that was in flight under an old token was cleared by
    // session_lost() and goes out again from pump().
    poll();
    pump();
}

void CollabClient::session_lost()
{
    if (hello_pending_) return;
    ++session_;
    if (poll_) poll_->abort();
    token_.clear();
    sending_ = 0;
    send_hello();
}

void CollabClient::fetch_snapshot()
{
    watch(net_.get(make_request(protocol::kSnapshot)),
          [this](int status, const QJsonObject &body) {
              if (status == 401) return session_lost();
              const auto seq = protocol::read_int(body.value("seq"), 0, LLONG_MAX);
              const QJsonObject snapshot = body.value("snapshot").toObject();
              if (status != 200 || !seq || !snapshot.value("components").isArray())
              {
                  report(body.value("reason").toString("bad snapshot from server"));
                  return retry_later(&CollabClient::fetch_snapshot);
              }
              seq_ = *seq;
              emit snapshot_received(snapshot);
              poll();
          });
}

/*****************************************************************************
 * Event stream
 *****************************************************************************/

void CollabClient::poll()
{
    QUrlQuery q;
    q.addQueryItem("since", QString::number(seq_));
    QNetworkRequest r = make_request(protocol::kEvents, q);
    r.setTransferTimeout(CollabServer::kPollWaitMs + kRequestTimeoutMs);

    poll_ = net_.get(r);
    watch(poll_, [this](int status, const QJsonObject &body) {
        switch (status)
        {
            case 200:
                retry_ms_ = 500;
                error_shown_ = false;
                if (handle_events(body)) poll();
                else fetch_snapshot();   // missed something: start over
                return;
            case 401:
                return session_lost();
            case 410:
                return fetch_snapshot();
            default:
                report(body.value("reason").toString());
                return retry_later(&CollabClient::poll);
        }
    });
}

bool CollabClient::handle_events(const QJsonObject &msg)
{
    for (const QJsonValue &v : msg.value("events").toArray())
        if (!apply_event(v.toObject())) return false;
    return true;
}

bool CollabClient::apply_event(const QJsonObject &event)
{
    const auto seq = protocol::read_int(event.value("seq"), 1, LLONG_MAX);
    if (!seq) return true;              // not an event, skip it
    if (*seq <= seq_) return true;      // already applied (e.g. our own edit)
    if (*seq != seq_ + 1) return false; // something in between is missing
    seq_ = *seq;

    const QString type = event.value("type").toString();
    const int client = event.value("client").toInt();
    if (type == "joined")
    {
        if (client != client_id_)
            emit peer_joined(client, event.value("name").toString());
    }
    else if (type == "left")
        emit peer_left(client, event.value("name").toString());
    else if (protocol::is_edit_type(type))
        emit edit_received(event);
    // Anything else is from a newer server; skip it
    return true;
}

/*****************************************************************************
 * Outbox
 *****************************************************************************/

void CollabClient::pump()
{
    if (sending_ || outbox_.isEmpty() || !is_connected()) return;
    const QJsonObject msg = outbox_.first();
    sending_ = msg.value("req").toInt();

    watch(net_.post(make_request(protocol::kEdit), protocol::to_bytes(msg)),
          [this, msg](int status, const QJsonObject &body) {
              if (sending_ != msg.value("req").toInt()) return;
              if (status == 0 || status >= 500)
              {
                  // Leave it queued and try again
                  sending_ = 0;
                  report(body.value("reason").toString());
                  return retry_later(&CollabClient::pump);
              }
              if (status == 401)
              {
                  sending_ = 0;
                  return session_lost();   // resent after the new welcome
              }

              if (!outbox_.isEmpty() && outbox_.first().value("req") == msg.value("req"))
                  outbox_.removeFirst();
              sending_ = 0;

              // Applied now if it's next in line, otherwise the poll
              // brings it after the events before it
              if (status == 200)
                  apply_event(body);
              else
                  emit edit_rejected(msg.value("req").toInt(),
                                     msg.value("type").toString(),
                                     body.value("reason").toString());
              pump();
          });
}
