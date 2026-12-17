/******************************
 *
 * @file server.h
 * @author B. Landis
 * @date 2026-10-28
 *
 * @details
 * Implements Websockets into Logic Simulator to allow users to collaborate in
 * real time. Collaborators send their edits as small binary ops (protocol.h),
 * not the whole circuit. The server:
 *  - puts every op in one global order and relays it to the other
 *    collaborators, so everyone applies the same ops in the same order;
 *  - acknowledges each batch to its author, which is how the author's
 *    conflict handling knows its edits have been ordered (circuitsync.h);
 *  - keeps its own copy of the circuit (just ids, kinds, positions, labels,
 *    facings and wires, no simulation) and tracks the library definitions
 *    collaborators order, so it can send a snapshot to anyone who joins;
 *  - gives every collaborator a user id and relays presence (cursors and
 *    selections). It decides who gets a component or wire two people try to
 *    select at once: whoever's Select arrives first.
 *
 * Threading: the app runs the server on its own thread (see
 * CircuitSyncServerThread in serverthread.h) so relaying never waits on the
 * host's GUI. All of its state is touched only from that thread; the one
 * exception is connectionCount(), which is safe to read from any thread.
 *
 * *****************************/

#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QWebSocket>
#include <QWebSocketServer>
#include <atomic>
#include "core/subcircuit.h"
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
    explicit CircuitSyncServer(quint16 port, QObject* parent = nullptr);
    ~CircuitSyncServer() override;

    /****************************************************************************
     * @brief true if the server started, false if e.g. the port was taken
     ****************************************************************************/
    [[nodiscard]] bool isListening() const { return server_->isListening(); }

    /****************************************************************************
     * @brief Why the server failed to start
     ****************************************************************************/
    [[nodiscard]] QString errorString() const { return server_->errorString(); }

    /****************************************************************************
     * @brief Number of connected sockets, including the host's own connection
     * @details Safe to call from any thread.
     ****************************************************************************/
    [[nodiscard]] int connectionCount() const
    {
        return connection_count_.load(std::memory_order_relaxed);
    }

private slots:
    /****************************************************************************
     * @brief Registers a new collaborator and sends them the current circuit
     ****************************************************************************/
    void onCollaboratorJoined();

    /****************************************************************************
     * @brief Applies a batch of ops, acks it, and relays it to the others
     * @param[in] data A protocol.h message
     ****************************************************************************/
    void onMessageReceived(const QByteArray& data);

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
    bool apply(const proto::Op& op);

    void send(QWebSocket* to, const QByteArray& bytes);

    /****************************************************************************
     * @brief Sends a message to every collaborator except @p except
     ****************************************************************************/
    void sendToOthers(QWebSocket* except, const QByteArray& bytes);

    /****************************************************************************
     * @brief Handles a Cursor or Select from a collaborator: stamps the
     *        sender's id on it, records it, and relays it
     ****************************************************************************/
    void onPresence(QWebSocket* author, proto::Message msg);

    /****************************************************************************
     * @brief Unlocks everything @p user had selected
     ****************************************************************************/
    void releaseLocks(quint16 user);

    /****************************************************************************
     * @brief Everything a joiner needs as ops: Reset, then Add/Connect for
     *        the circuit, then the tracked library entries as LibrarySet ops
     ****************************************************************************/
    [[nodiscard]] QList<proto::Op> snapshot() const;

    QWebSocketServer* server_;
    QList<QWebSocket*> collaborators_;
    std::atomic<int> connection_count_ {0}; // collaborators_.size(), for
                                            // readers on other threads

    // The shared circuit. Each component is stored as the Add op that would
    // recreate it, kept up to date by
    // Move/SetLabel/SetSwitch/SetFacing/SetInputs.
    QHash<quint64, proto::Op> components_;
    QList<quint64> order_;     // ids, oldest first
    QHash<Pin, Pin> wires_;    // input pin -> output pin driving it
    bool has_circuit_ = false; // false until the host shares its circuit

    // The library definitions ordered so far, by name, so a joiner's snapshot
    // carries them (doc/networking.md, "Subcircuit library sync"). apply()
    // keeps it in relay order; a rename moves an entry under its new name
    // with the definition following
    QHash<QString, SubcircuitDef> library_;

    // Presence
    QHash<QWebSocket*, quint16> user_ids_;
    quint16 last_user_id_ = 0;
    QHash<quint16, QByteArray> cursors_;        // user -> last Cursor message
    QHash<quint16, proto::Message> selections_; // user -> what they hold
    QHash<quint64, quint16> comp_owner_;        // locked component -> user
    QHash<Pin, quint16> wire_owner_; // locked wire (input pin) -> user
};
