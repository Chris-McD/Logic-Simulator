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
 * server checks them, gives new objects their ids, and sends the result to
 * every client, including the one that asked. Clients only change their own
 * CircuitScene when the server's broadcast arrives, so everyone applies the
 * same edits in the same order and never drifts apart.
 *
 * Protocol: one compact JSON object per line ('\n' terminated), UTF-8.
 * Every message has a "type" field. A client may add a "req" field to any
 * request; it is copied into the reply so the client can match them up.
 *
 * Client -> server
 *   hello            { name, protocol }              must be sent first
 *   add_component    { kind, label?, x, y, state? }
 *   move_component   { id, x, y }
 *   remove_component { id }
 *   connect          { from: {id, pin}, to: {id, pin} }   from = output pin
 *   disconnect       { id }                               wire id
 *   set_input        { id, state }                        SWITCH only
 *   clear            {}
 *   ping             {}
 *
 * Server -> client
 *   welcome  { client, seq, snapshot, clients }      reply to hello
 *   error    { reason }                              sender only
 *   pong     {}                                      sender only
 *   joined / left { client, name }                   presence, everyone
 *   every accepted edit is sent to everyone with the request's fields plus
 *   "seq" (increases by one each edit) and "by" (sender's client id).
 *   add_component also gets "id", connect gets "id" and "replaced" (the
 *   wire it replaced on that input pin, or null), remove_component gets
 *   "wires" (ids of the wires removed with it).
 *
 * States are "ON", "OFF", "Z" or "U". Kinds are the BasicComponents names,
 * e.g. "AND", "SWITCH", "LED" (see kind_from_name()).
 *
 *****************************************************************************/

#pragma once

#include <QHash>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTcpServer>
#include <map>
#include <optional>

#include "utils.h"

class QTcpSocket;

/*****************************************************************************
 * @brief Converts a kind name used on the wire to a BasicComponents id
 * @param[in] name Name such as "AND" or "SWITCH"
 * @return The id, or std::nullopt if the name is unknown
 *****************************************************************************/
std::optional<BasicComponents> kind_from_name(const QString &name);

/*****************************************************************************
 * @brief Converts a BasicComponents id to the name used on the wire
 *****************************************************************************/
QString kind_name(BasicComponents kind);

/*****************************************************************************
 * @brief Converts a State to the name used on the wire ("ON", "OFF", ...)
 *****************************************************************************/
QString state_name(State s);

/*****************************************************************************
 * @brief Converts a wire name back to a State
 * @return The state, or std::nullopt if the name is unknown
 *****************************************************************************/
std::optional<State> state_from_name(const QJsonValue &v);

/*****************************************************************************
 * @brief CollabServer Class. Hosts a shared editing session.
 * @details
 * Runs on the Qt event loop, so no threads are needed. Call listen() and
 * keep the object alive; clients are handled through signals and slots.
 *****************************************************************************/
class CollabServer : public QObject
{
    Q_OBJECT

  public:
    static constexpr int kProtocolVersion = 1;
    static constexpr int kMaxClients = 16;
    static constexpr qsizetype kMaxLineBytes = 64 * 1024;

    explicit CollabServer(QObject *parent = nullptr);
    ~CollabServer() override;

    /*************************************************************************
     * @brief Starts accepting clients
     * @param[in] port Port to listen on, 0 picks a free one
     * @param[in] address Interface to bind, defaults to every interface
     * @return true on success, otherwise see error_string()
     *************************************************************************/
    bool listen(quint16 port, const QHostAddress &address = QHostAddress::Any);

    /*************************************************************************
     * @brief Disconnects every client and stops listening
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

  private:
    /// One connected socket
    struct Client
    {
        int id = 0;
        QString name;
        QTcpSocket *socket = nullptr;
        QByteArray buffer;      ///< bytes received but not yet a full line
        bool greeted = false;   ///< hello received
        bool kicked = false;    ///< being disconnected, ignore further input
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

    /// Handlers fill in the broadcast message and return an error or ""
    using Handler = QString (CollabServer::*)(QJsonObject &msg);

    void on_ready_read(QTcpSocket *socket);
    void on_disconnected(QTcpSocket *socket);
    void handle_line(Client &c, const QByteArray &line);
    void handle_hello(Client &c, const QJsonObject &msg);

    QString op_add_component(QJsonObject &msg);
    QString op_move_component(QJsonObject &msg);
    QString op_remove_component(QJsonObject &msg);
    QString op_connect(QJsonObject &msg);
    QString op_disconnect(QJsonObject &msg);
    QString op_set_input(QJsonObject &msg);
    QString op_clear(QJsonObject &msg);

    void send(Client &c, const QJsonObject &msg);
    void broadcast(const QJsonObject &msg);
    void send_error(Client &c, const QString &reason, const QJsonObject &request);
    void kick(Client &c, const QString &reason);

    QTcpServer server_;
    QHash<QTcpSocket *, Client> clients_;
    int next_client_id_ = 1;

    std::map<qint64, Placed> components_;   ///< by id, ordered for snapshots
    std::map<qint64, Wire> wires_;          ///< by id, ordered for snapshots
    qint64 next_object_id_ = 1;             ///< shared by components and wires
    qint64 seq_ = 0;                        ///< number of accepted edits
};
