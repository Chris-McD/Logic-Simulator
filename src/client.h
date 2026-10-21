/*****************************************************************************
 *
 * @file client.h
 * @author B. Landis
 * @date 2026-10-20
 *
 * @details
 * Client side of a collaborative session. Talks to a CollabServer over
 * HTTP (see server.h for the protocol) and turns the server's JSON into
 * signals the scene can act on.
 *
 * The request methods (add_component, move_component, ...) only send; they
 * never touch the scene. The scene changes when edit_received fires, which
 * happens for every accepted edit, including this client's own, in the
 * server's order. That keeps every client's scene the same.
 *
 * How it works:
 *  - connect_to() POSTs hello. The welcome carries a token and a snapshot,
 *    which is passed on through snapshot_received.
 *  - A long poll on /api/events runs for as long as the session lasts.
 *    Events are applied strictly in seq order; a gap or a 410 from the
 *    server fetches a fresh snapshot instead.
 *  - Edits are sent one at a time, in the order they were made, so the
 *    server sees them in that order. A move waiting to be sent is replaced
 *    by a newer move of the same component, so dragging doesn't build up
 *    a queue.
 *  - If the server forgets this client (restart, timeout) it says hello
 *    again and the scene is rebuilt from the new snapshot.
 *
 *****************************************************************************/

#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <QUrlQuery>
#include <functional>

#include "protocol.h"

class QNetworkReply;

/*****************************************************************************
 * @brief CollabClient Class. Joins a CollabServer session.
 *****************************************************************************/
class CollabClient : public QObject
{
    Q_OBJECT

  public:
    static constexpr int kRequestTimeoutMs = 10000;
    static constexpr int kMaxRetryMs = 10000;

    explicit CollabClient(QObject *parent = nullptr);
    ~CollabClient() override;

    /*************************************************************************
     * @brief Joins the session at host:port
     * @param[in] host Name or IP of the server, e.g. "127.0.0.1"
     * @param[in] port Port the server listens on
     * @param[in] name Name shown to the other users
     *************************************************************************/
    void connect_to(const QString &host, quint16 port, const QString &name);

    /*************************************************************************
     * @brief Leaves the session. Unsent edits are dropped.
     *************************************************************************/
    void disconnect_from_server();

    bool is_connected() const { return !token_.isEmpty(); }
    int client_id() const     { return client_id_; }
    qint64 seq() const        { return seq_; }

    // Requests. Each returns the "req" number its reply and event carry.
    int add_component(BasicComponents kind, const QPointF &pos,
                      const QString &label = {});
    int move_component(qint64 id, const QPointF &pos);
    int remove_component(qint64 id);
    int connect_pins(qint64 from_id, int from_pin, qint64 to_id, int to_pin);
    int disconnect_wire(qint64 id);
    int set_input(qint64 id, State state);
    int clear();

    /*************************************************************************
     * @brief Queues any edit message; it must have a "type"
     *************************************************************************/
    int send_edit(QJsonObject msg);

  signals:
    /// Joined (or rejoined) as client id
    void welcomed(int client, const QString &name);
    /// Replace the whole scene with this { components, wires }
    void snapshot_received(const QJsonObject &snapshot);
    /// Apply one accepted edit from anyone; "by" says who
    void edit_received(const QJsonObject &event);
    /// The server refused one of this client's edits
    void edit_rejected(int req, const QString &type, const QString &reason);
    void peer_joined(int client, const QString &name);
    void peer_left(int client, const QString &name);
    /// The server can't be reached or answered with something unexpected.
    /// The client keeps retrying until disconnect_from_server().
    void connection_error(const QString &reason);
    void disconnected();

  private:
    using Done = std::function<void(int status, const QJsonObject &body)>;

    QNetworkRequest make_request(const char *path, const QUrlQuery &query = {}) const;
    void watch(QNetworkReply *reply, Done done);

    void send_hello();
    void poll();
    void fetch_snapshot();
    void pump();
    void retry_later(void (CollabClient::*step)());
    void session_lost();
    void reset();

    void handle_welcome(const QJsonObject &msg);
    bool handle_events(const QJsonObject &msg);
    bool apply_event(const QJsonObject &event);
    void report(const QString &reason);

    QNetworkAccessManager net_;
    QUrl base_;
    QString name_;

    int session_ = 0;          ///< bumped on every hello, stale replies ignored
    bool hello_pending_ = false;
    QByteArray token_;         ///< empty until welcomed
    int client_id_ = 0;
    qint64 seq_ = 0;           ///< seq of the last event applied

    QPointer<QNetworkReply> poll_;
    QList<QJsonObject> outbox_;   ///< edits not sent yet, oldest first
    int sending_ = 0;             ///< req of the edit in flight, 0 if none
    int next_req_ = 1;
    int retry_ms_ = 500;
    bool error_shown_ = false;    ///< one connection_error per outage
};
