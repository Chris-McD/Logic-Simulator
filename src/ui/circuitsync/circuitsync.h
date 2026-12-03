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
 * Presence: where everyone's mouse is and what they have selected
 * (protocol.h presence messages). It skips the queue above and is applied
 * as soon as it arrives, even mid-drag. Cursor positions are sent at most
 * every kCursorIntervalMs. What another collaborator has selected is
 * locked here (CircuitScene::setRemoteSelection).
 *
 ****************************************************************************/
#pragma once

#include <QByteArray>
#include <QColor>
#include <QPointF>
#include <QHash>
#include <QList>
#include <QObject>
#include <QTimer>

#include "network/protocol.h"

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

    /*************************************************************************
     * @brief Our mouse is at @p scenePos (sent at most every
     *        kCursorIntervalMs)
     *************************************************************************/
    void sendCursor(const QPointF &scenePos);

    /*************************************************************************
     * @brief Our mouse left the canvas
     *************************************************************************/
    void hideCursor();

    /*************************************************************************
     * @brief The color that stands for a collaborator: their cursor and the
     *        outline of what they have selected. The same on every machine.
     *************************************************************************/
    static QColor userColor(quint16 user);

    /*************************************************************************
     * @brief Our id in the session, 0 until the server has sent it
     *************************************************************************/
    quint16 userId() const { return myId; }

signals:
    /*************************************************************************
     * @brief Edits from other collaborators were applied to the scene
     *************************************************************************/
    void remoteEditsApplied();

    /*************************************************************************
     * @brief Another collaborator's mouse moved, in scene coordinates
     *************************************************************************/
    void remoteCursorMoved(quint16 user, const QPointF &scenePos, const QColor &color);

    /*************************************************************************
     * @brief Another collaborator's mouse left the canvas, or they left
     *************************************************************************/
    void remoteCursorHidden(quint16 user);

    /*************************************************************************
     * @brief The session ended: remove every remote cursor
     *************************************************************************/
    void presenceCleared();

    /*************************************************************************
     * @brief The server told us our id (and so our color)
     *************************************************************************/
    void userIdAssigned(quint16 user);

private:
    // ----- outgoing --------------------------------------------------------
    void queueOp(const proto::Op &op);
    void flush();
    void onComponentAdded(QtComponent *c);
    void onComponentRemoved(quint64 id);
    void onWire(proto::OpType type, QtPin *out, QtPin *in);
    void onComponentMoved(QtComponent *c);
    void onLabelChanged(QtComponent *c);
    void onFacingChanged(QtComponent *c);
    void onInputsChanged(QtComponent *c);
    void onSwitchChanged(QtSwitch *sw);
    void onCircuitReset();
    static proto::Op addOp(const QtComponent *c);
    static proto::PinRef pinRef(const QtPin *p);
    static quint64 negatedMask(const QtComponent *c);

    // ----- incoming --------------------------------------------------------
    void onMessageReceived(const QByteArray &bytes);
    void processIncoming();
    void handle(const proto::Message &msg);
    bool isPending(const proto::Op &op) const;
    void applyRemote(const proto::Op &op);
    void applyRemoteReset();
    void applyRemoteInputs(QtComponent *c, int nIn, quint64 negated);
    void removeRemote(const QList<QtComponent *> &comps);

    // ----- presence --------------------------------------------------------
    void handlePresence(const proto::Message &msg);
    void setCursor(bool visible, const QPointF &scenePos);
    void flushCursor();
    void sendSelection();

    static constexpr int kCursorIntervalMs = 33;   // ~30 updates a second

    bool sending() const;

    CircuitScene *scene;
    CircuitSyncClient *client;

    QList<proto::Op> outgoing;               // ops for the next batch
    QList<proto::Key> outgoingKeys;          // what they overwrite
    QTimer flushTimer;                       // 0 ms: end of this event pass
    quint32 lastSeq = 0;
    QHash<quint32, QList<proto::Key>> inFlight; // sent, not yet acked
    QHash<proto::Key, int> pending;          // key -> number of pending ops

    QList<proto::Message> incoming;          // received, not yet applied
    QTimer retryTimer;                       // waits out a held mouse button
    bool applyingRemote = false;             // mutes the outgoing side

    quint16 myId = 0;
    QTimer cursorTimer;                      // limits how often we send it
    QPointF cursorPos;
    bool cursorVisible = false;
    bool cursorDirty = false;                // changed since last sent
    QTimer selectTimer;                      // 0 ms: one Select per change
};
