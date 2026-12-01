/****************************************************************************
 *
 * @file circuitsync.h
 * @author B. Landis
 * @date 2026-11-16
 *
 * @details
 * Keeps a CircuitScene in step with a collaboration session by exchanging
 * individual edits (protocol.h ops) instead of whole circuits.
 *
 * Outgoing: the scene's raw operations emit a signal for every change
 * (including undo/redo and file loads). Each becomes an op; ops made in the
 * same event loop pass are sent together as one numbered batch.
 *
 * Incoming: ops from others are applied with the same raw operations, with
 * the outgoing side muted so they are not echoed back.
 *
 * Conflicts: the server orders all batches and acks each one to its author.
 * Our own edits are applied immediately, before the server has ordered them,
 * so until a batch is acked its ops are "pending". An op from someone else
 * that touches the same thing as a pending op of ours (same position, same
 * input pin, same component deleted...) was ordered BEFORE ours, so on every
 * other machine ours overwrites it; skipping it here gives the same result.
 * Everyone ends up with the same circuit without ever resending it whole.
 *
 ****************************************************************************/
#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QTimer>

#include "../../protocol.h"

class CircuitScene;
class CircuitSyncClient;
class QtComponent;
class QtPin;
class QtSwitch;

class CircuitSync : public QObject
{
    Q_OBJECT
public:
    /*************************************************************************
     * @brief Watches @p scene and talks to the session through @p client
     *************************************************************************/
    CircuitSync(CircuitScene *scene, CircuitSyncClient *client,
                QObject *parent = nullptr);

    /*************************************************************************
     * @brief Sends the whole local circuit (Reset + Add/Connect ops), so the
     *        session adopts it. The host calls this after joining its own
     *        server.
     *************************************************************************/
    void shareCircuit();

    /*************************************************************************
     * @brief Forgets everything about the session (call when it ends)
     *************************************************************************/
    void reset();

signals:
    /*************************************************************************
     * @brief Edits from other collaborators were applied to the scene
     *************************************************************************/
    void remoteEditsApplied();

private:
    // ----- outgoing --------------------------------------------------------
    void queueOp(const proto::Op &op);
    void flush();
    void onComponentAdded(QtComponent *c);
    void onComponentRemoved(quint64 id);
    void onWire(proto::OpType type, QtPin *out, QtPin *in);
    void onComponentMoved(QtComponent *c);
    void onLabelChanged(QtComponent *c);
    void onSwitchChanged(QtSwitch *sw);
    void onCircuitReset();
    static proto::Op addOp(const QtComponent *c);
    static proto::PinRef pinRef(const QtPin *p);

    // ----- incoming --------------------------------------------------------
    void onMessageReceived(const QByteArray &bytes);
    void processIncoming();
    void handle(const proto::Message &msg);
    bool isPending(const proto::Op &op) const;
    void applyRemote(const proto::Op &op);
    void applyRemoteReset();
    void removeRemote(const QList<QtComponent *> &comps);

    bool sending() const;

    CircuitScene *scene;
    CircuitSyncClient *client;

    QList<proto::Op> outgoing;               // ops for the next batch
    QList<proto::Key> outgoingKeys;          // what they overwrite
    QTimer flushTimer;                       // 0 ms: end of this event pass
    quint32 lastSeq = 0;
    QHash<quint32, QList<proto::Key>> inFlight; // sent, not yet acked
    QHash<proto::Key, int> pending;          // key -> number of pending ops

    QList<QByteArray> incoming;              // received, not yet applied
    QTimer retryTimer;                       // waits out a held mouse button
    bool applyingRemote = false;             // mutes the outgoing side
};
