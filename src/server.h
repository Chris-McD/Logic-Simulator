/*****************************************************************************
 *
 * @file server.h
 * @author B. Landis
 * @date 2026-10-19
 *
 * @details
 * This file serves as our logic simulator server side code. This will handle
 * the connection between clients when users open a collaborative work space.
 *
 * The server owns the shared copy of the design (which components exist,
 * where they sit and how they are wired). Clients send edit requests, the
 * server checks them, gives new objects their ids, and adds the result to
 * an event log that every client reads, including the one that asked.
 * Clients only change their own CircuitScene when an event arrives from the
 * log, so everyone applies the same edits in the same order and never
 * drifts apart.
 *
 * Protocol: HTTP/1.1, every body is a JSON object (UTF-8). Every JSON body
 * the server sends has a "type" field. Paths are in protocol.h.
 *
 *   POST /api/hello     { name, protocol }
 *       200 welcome { client, name, token, seq, snapshot, clients }
 *       The token goes in the X-Collab-Token header of every later request.
 *
 *   POST /api/edit      { type, ...fields, req? }      needs token
 *       type is one of:
 *         add_component    { kind, label?, x, y, state? }
 *         move_component   { id, x, y }
 *         remove_component { id }
 *         connect          { from: {id, pin}, to: {id, pin} }  from = output
 *         disconnect       { id }                              wire id
 *         set_input        { id, state }                       SWITCH only
 *         clear            {}
 *       200 with the accepted edit as it was added to the log (see below).
 *       The same edit also shows up in /api/events; clients should apply it
 *       from there only, so every client applies edits in log order.
 *
 *   GET  /api/events?since=<seq>                       needs token
 *       Long poll. Returns at once if the log has events after seq,
 *       otherwise waits up to kPollWaitMs for one.
 *       200 events { seq, events: [...] }   (events may be empty)
 *       410 if the events after seq are no longer kept: GET the snapshot.
 *
 *   GET  /api/snapshot                                 needs token
 *       200 snapshot { seq, snapshot, clients }
 *
 *   POST /api/bye       {}                             needs token
 *       200 bye {}
 *
 * Errors are { type: "error", reason, request?, req? } with a 4xx/5xx
 * status. A client may add a "req" field to an edit; it is copied into the
 * reply and the event so the client can match them up.
 *
 * Events in the log: every accepted edit with the request's fields plus
 * "seq" and "by" (sender's client id), and joined / left { client, name }.
 * add_component also gets "id", connect gets "id" and "replaced" (the wire
 * it replaced on that input pin, or null), remove_component gets "wires"
 * (ids of the wires removed with it). seq goes up by one per event.
 *
 * A client that makes no request for kClientTimeoutMs (and has no poll
 * waiting) is dropped and a "left" event is added.
 *
 * States are "ON", "OFF", "Z" or "U". Kinds are the BasicComponents names,
 * e.g. "AND", "SWITCH", "LED" (see kind_from_name()).
 *
 *****************************************************************************/

#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTcpServer>
#include <QTimer>
#include <deque>
#include <map>

#include "http.h"
#include "protocol.h"

class QTcpSocket;

/*****************************************************************************
 * @brief CollabServer Class. Hosts a shared editing session over HTTP.
 * @details
 * Runs on the Qt event loop, so no threads are needed. Call listen() and
 * keep the object alive; requests are handled through signals and slots.
 *****************************************************************************/
class CollabServer : public QObject
{
    Q_OBJECT

  public:
    static constexpr int kProtocolVersion = protocol::kVersion;
    static constexpr int kMaxClients = 16;
    static constexpr int kMaxConnections = 128;
    static constexpr int kPollWaitMs = 20000;        ///< long poll hold time
    static constexpr int kClientTimeoutMs = 45000;   ///< drop silent clients
    static constexpr int kIdleSocketMs = 60000;      ///< close idle sockets
    static constexpr size_t kMaxLogEvents = 1024;    ///< events kept for polls

    explicit CollabServer(QObject *parent = nullptr);
    ~CollabServer() override;

    /*************************************************************************
     * @brief Starts accepting connections
     * @param[in] port Port to listen on, 0 picks a free one
     * @param[in] address Interface to bind, defaults to every interface
     * @return true on success, otherwise see error_string()
     *************************************************************************/
    bool listen(quint16 port, const QHostAddress &address = QHostAddress::Any);

    /*************************************************************************
     * @brief Closes every connection, forgets every client, stops listening
     *************************************************************************/
    void close();

    bool is_listening() const    { return server_.isListening(); }
    quint16 port() const         { return server_.serverPort(); }
    QString error_string() const { return server_.errorString(); }
    int client_count() const     { return int(clients_.size()); }

    /*************************************************************************
     * @brief Current design as JSON: { components: [...], wires: [...] }
     *************************************************************************/
    QJsonObject snapshot() const;

  signals:
    void client_joined(int client, const QString &name);
    void client_left(int client, const QString &name);

  private slots:
    void on_new_connection();
    void on_tick();

  private:
    /// One TCP connection. A client may use several (QNetworkAccessManager
    /// opens more than one), so connections and clients are kept apart.
    struct Connection
    {
        QTcpSocket *socket = nullptr;
        QByteArray buffer;          ///< bytes received but not yet a request
        qint64 last_active = 0;     ///< ms on clock_
        bool closing = false;       ///< ignore further input

        // A long poll waiting for events. Requests behind it on the same
        // socket stay in buffer until it is answered.
        bool polling = false;
        int poll_client = 0;
        qint64 poll_since = 0;
        qint64 poll_deadline = 0;   ///< ms on clock_
        bool poll_keep_alive = true;
    };

    /// One participant, known by the token handed out in hello
    struct Client
    {
        int id = 0;
        QString name;
        QByteArray token;
        qint64 last_seen = 0;       ///< ms on clock_
    };

    /// A component placed on the canvas
    struct Placed
    {
        BasicComponents kind;
        QString label;
        double x = 0;
        double y = 0;
        State state = State::U;
    };

    /// A wire from an output pin to an input pin
    struct Wire
    {
        qint64 from_id;
        int from_pin;
        qint64 to_id;
        int to_pin;
    };

    /// What a route sends back
    struct Reply
    {
        int status = 200;
        QJsonObject body;
    };

    /// Handlers fill in the event to log and return an error or ""
    using Handler = QString (CollabServer::*)(QJsonObject &msg);

    void on_ready_read(QTcpSocket *socket);
    void on_disconnected(QTcpSocket *socket);
    void process(QTcpSocket *socket);
    void respond(Connection &conn, int status, const QJsonObject &body,
                 bool keep_alive);

    // Routes. handle_events returns false when the request is left waiting.
    bool route(Connection &conn, const http::Request &req, Reply &reply);
    Reply handle_hello(const http::Request &req);
    Reply handle_edit(Client &c, const http::Request &req);
    Reply handle_snapshot();
    Reply handle_bye(Client &c);
    bool handle_events(Connection &conn, Client &c, const http::Request &req,
                       Reply &reply);

    QString op_add_component(QJsonObject &msg);
    QString op_move_component(QJsonObject &msg);
    QString op_remove_component(QJsonObject &msg);
    QString op_connect(QJsonObject &msg);
    QString op_disconnect(QJsonObject &msg);
    QString op_set_input(QJsonObject &msg);
    QString op_clear(QJsonObject &msg);

    Client *find_client(const http::Request &req);
    void drop_client(int id);
    QJsonArray client_list(int except = 0) const;
    QJsonObject publish(QJsonObject event);
    Reply events_reply(qint64 since) const;
    void finish_poll(Connection &conn, const Reply &reply);
    void wake_polls();

    static Reply error(int status, const QString &reason,
                       const QJsonObject &request = {});

    QTcpServer server_;
    QTimer tick_;
    QElapsedTimer clock_;
    QHash<QTcpSocket *, Connection> connections_;
    std::map<int, Client> clients_;          ///< by client id
    int next_client_id_ = 1;

    std::map<qint64, Placed> components_;   ///< by id, ordered for snapshots
    std::map<qint64, Wire> wires_;          ///< by id, ordered for snapshots
    qint64 next_object_id_ = 1;             ///< shared by components and wires
    qint64 seq_ = 0;                        ///< seq of the newest event
    std::deque<QJsonObject> log_;           ///< newest kMaxLogEvents events
};
