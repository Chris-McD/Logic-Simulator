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
 * Library: the subcircuit library's mutations (set, rename, delete) are
 * ops like any other. They are sent by sendLibraryXxx() where the
 * mutation is initiated and applied to our library on every peer, so the
 * Circuits dock refills through the library's change hook
 * (doc/networking.md, "Subcircuit library sync").
 *
 ****************************************************************************/
#pragma once

#include <QByteArray>
#include <QColor>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointF>
#include <QTimer>
#include "core/subcircuit.h"
#include "network/protocol.h"

class CircuitScene;
class CircuitSyncClient;
class QtCircuit;
class QtComponent;
class QtPin;
class QtSwitch;
class SubcircuitLibrary;

class CircuitSync : public QObject
{
    Q_OBJECT
public:
    /*************************************************************************
     * @brief Watches @p scene and talks to the session through @p client.
     *        @p library, when given, is the subcircuit library whose
     *        mutations are shared and whose entries remote library ops
     *        upsert
     *************************************************************************/
    CircuitSync(CircuitScene* scene, CircuitSyncClient* client,
                QObject* parent = nullptr,
                SubcircuitLibrary* library = nullptr);

    /*************************************************************************
     * @brief Sends the whole local circuit (Reset + Add/Connect ops), so the
     *        session adopts it. The host calls this after joining its own
     *        server.
     *************************************************************************/
    void shareCircuit();

    /*************************************************************************
     * @brief Our library gained or edited definition @p def: tell the
     *        session, which upserts it under its name on every peer. Call
     *        after the local mutation succeeded; the edits a fan-out makes
     *        to instances are shared by the definitionChanged signal on
     *        their own
     *************************************************************************/
    void sendLibrarySet(const SubcircuitDef& def);

    /*************************************************************************
     * @brief Our library renamed definition @p from to @p to: tell the
     *        session. Call after the local rename succeeded
     *************************************************************************/
    void sendLibraryRename(const std::string& from, const std::string& to);

    /*************************************************************************
     * @brief Our library forgot definition @p name: tell the session.
     *        Call after the local delete succeeded
     *************************************************************************/
    void sendLibraryDelete(const std::string& name);

    /*************************************************************************
     * @brief Forgets everything about the session (call when it ends)
     *************************************************************************/
    void reset();

    /*************************************************************************
     * @brief Our mouse is at @p scenePos (sent at most every
     *        kCursorIntervalMs)
     *************************************************************************/
    void sendCursor(const QPointF& scene_pos);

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
    [[nodiscard]] quint16 userId() const { return my_id_; }

signals:
    /*************************************************************************
     * @brief Edits from other collaborators were applied to the scene
     *************************************************************************/
    void remoteEditsApplied();

    /*************************************************************************
     * @brief Another collaborator's mouse moved, in scene coordinates
     *************************************************************************/
    void remoteCursorMoved(quint16 user, const QPointF& scene_pos,
                           const QColor& color);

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
    void queueOp(const proto::Op& op);
    void flush();
    void onComponentAdded(QtComponent* c);
    void onComponentRemoved(quint64 id);
    void onWire(proto::OpType type, QtPin* out, QtPin* in);
    void onComponentMoved(QtComponent* c);
    void onLabelChanged(QtComponent* c);
    void onFacingChanged(QtComponent* c);
    void onInputsChanged(QtComponent* c);
    void onDefinitionChanged(QtCircuit* c);
    void onSwitchChanged(QtSwitch* sw);
    void onCircuitReset();
    static proto::Op addOp(const QtComponent* c);
    static proto::PinRef pinRef(const QtPin* p);
    static quint64 negatedMask(const QtComponent* c);

    // ----- incoming --------------------------------------------------------
    void onMessageReceived(const QByteArray& bytes);
    void processIncoming();
    void handle(const proto::Message& msg);
    [[nodiscard]] bool isPending(const proto::Op& op) const;
    void applyRemote(const proto::Op& op);
    void applyRemoteReset();
    void applyRemoteInputs(QtComponent* c, int n_in, quint64 negated);
    void removeRemote(const QList<QtComponent*>& comps);

    // ----- presence --------------------------------------------------------
    void handlePresence(const proto::Message& msg);
    void setCursor(bool visible, const QPointF& scene_pos);
    void flushCursor();
    void sendSelection();

    static constexpr int K_CURSOR_INTERVAL_MS = 33; // ~30 updates a second

    [[nodiscard]] bool sending() const;

    CircuitScene* scene_;
    CircuitSyncClient* client_;
    SubcircuitLibrary* library_; // the shared library, or nullptr

    QList<proto::Op> outgoing_;       // ops for the next batch
    QList<proto::Key> outgoing_keys_; // what they overwrite
    QTimer flush_timer_;              // 0 ms: end of this event pass
    quint32 last_seq_ = 0;
    QHash<quint32, QList<proto::Key>> in_flight_; // sent, not yet acked
    QHash<proto::Key, int> pending_; // key -> number of pending ops

    QList<proto::Message> incoming_; // received, not yet applied
    QTimer retry_timer_;             // waits out a held mouse button
    bool applying_remote_ = false;   // mutes the outgoing side

    quint16 my_id_ = 0;
    QTimer cursor_timer_; // limits how often we send it
    QPointF cursor_pos_;
    bool cursor_visible_ = false;
    bool cursor_dirty_ = false; // changed since last sent
    QTimer select_timer_;       // 0 ms: one Select per change
};
