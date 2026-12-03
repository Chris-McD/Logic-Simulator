/******************************
 *
 * @file server.h
 * @author B. Landis
 * @date 2026-10-28
 *
 * @details
 * Implements Websockets into Logic Simulator to allow users to collaborate in real time.
 * Collaborators send their edits as small binary ops (protocol.h), not the
 * whole circuit. The server:
 *  - puts every op in one global order and relays it to the other
 *    collaborators, so everyone applies the same ops in the same order;
 *  - acknowledges each batch to its author, which is how the author's
 *    conflict handling knows its edits have been ordered (circuitsync.h);
 *  - keeps its own copy of the circuit (just ids, kinds, positions, labels,
 *    facings and wires, no simulation) so it can send a snapshot to anyone who joins;
 *  - gives every collaborator a user id and relays presence (cursors and
 *    selections). It decides who gets a component or wire two people try to
 *    select at once: whoever's Select arrives first.
 *
 * *****************************/

#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QWebSocket>
#include <QWebSocketServer>

#include "network/protocol.h"

class CircuitSyncServer : public QObject
{
    Q_OBJECT
public:
    /****************************************************************************
     * @brief Starts listening for collaborators on every network interface
     * @param[in] port Port to listen on
     * @param[in] parent Qt parent, owns the server
     ****************************************************************************/
    explicit CircuitSyncServer(quint16 port, QObject *parent = nullptr);
    ~CircuitSyncServer();

    /****************************************************************************
     * @brief true if the server started, false if e.g. the port was taken
     ****************************************************************************/
    bool isListening() const { return m_server->isListening(); }

    /****************************************************************************
     * @brief Why the server failed to start
     ****************************************************************************/
    QString errorString() const { return m_server->errorString(); }

    /****************************************************************************
     * @brief Number of connected sockets, including the host's own connection
     ****************************************************************************/
    int connectionCount() const { return m_collaborators.size(); }

private slots:
    /****************************************************************************
     * @brief Registers a new collaborator and sends them the current circuit
     ****************************************************************************/
    void onCollaboratorJoined();

    /****************************************************************************
     * @brief Applies a batch of ops, acks it, and relays it to the others
     * @param[in] data A protocol.h message
     ****************************************************************************/
    void onMessageReceived(const QByteArray &data);

    /****************************************************************************
     * @brief Removes a collaborator who disconnected
     ****************************************************************************/
    void onCollaboratorLeft();

private:
    /// (component id, pin index)
    using Pin = QPair<quint64, quint8>;

    /****************************************************************************
     * @brief Applies one op to the server's copy of the circuit
     * @return false if it does nothing (e.g. it names a deleted component).
     *         Collaborators would ignore it too, so it is not relayed.
     ****************************************************************************/
    bool apply(const proto::Op &op);

    void send(QWebSocket *to, const QByteArray &bytes);

    /****************************************************************************
     * @brief Sends a message to every collaborator except @p except
     ****************************************************************************/
    void sendToOthers(QWebSocket *except, const QByteArray &bytes);

    /****************************************************************************
     * @brief Handles a Cursor or Select from a collaborator: stamps the
     *        sender's id on it, records it, and relays it
     ****************************************************************************/
    void onPresence(QWebSocket *author, proto::Message msg);

    /****************************************************************************
     * @brief Unlocks everything @p user had selected
     ****************************************************************************/
    void releaseLocks(quint16 user);

    /****************************************************************************
     * @brief The whole circuit as ops: Reset, then Add/Connect for everything
     ****************************************************************************/
    QList<proto::Op> snapshot() const;

    QWebSocketServer *m_server;
    QList<QWebSocket *> m_collaborators;

    // The shared circuit. Each component is stored as the Add op that would
    // recreate it, kept up to date by Move/SetLabel/SetSwitch/SetFacing/SetInputs.
    QHash<quint64, proto::Op> m_components;
    QList<quint64> m_order;            // ids, oldest first
    QHash<Pin, Pin> m_wires;           // input pin -> output pin driving it
    bool m_hasCircuit = false;         // false until the host shares its circuit

    // Presence
    QHash<QWebSocket *, quint16> m_userIds;
    quint16 m_lastUserId = 0;
    QHash<quint16, QByteArray> m_cursors;        // user -> last Cursor message
    QHash<quint16, proto::Message> m_selections; // user -> what they hold
    QHash<quint64, quint16> m_compOwner;         // locked component -> user
    QHash<Pin, quint16> m_wireOwner;             // locked wire (input pin) -> user
};
