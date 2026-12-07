/******************************
 *
 * @file client.h
 * @author B. Landis
 * @date 2026-11-09
 *
 * @details
 * The collaborator's side of a shared session. Connects to a
 * CircuitSyncServer (server.h) and moves binary protocol.h messages in
 * both directions. It doesn't look inside them; CircuitSync (circuitsync.h)
 * decides what to send and how to apply what arrives.
 *
 * Threading: the WebSocket lives on a thread of its own
 * (CircuitSyncClientWorker, clientworker.h), so sending, receiving and
 * framing messages (a snapshot can be megabytes) never stalls the GUI.
 * This object is the GUI thread's handle on it: call it and connect to it
 * from the thread that made it, exactly as if the socket were local.
 * Signals arrive in the order the socket produced them.
 *
 * *****************************/

#pragma once

#include <QObject>
#include <QThread>

class CircuitSyncClientWorker;

class CircuitSyncClient : public QObject
{
    Q_OBJECT
public:
    explicit CircuitSyncClient(QObject* parent = nullptr);

    /****************************************************************************
     * @brief Disconnects and stops the socket's thread
     ****************************************************************************/
    ~CircuitSyncClient() override;

    CircuitSyncClient(const CircuitSyncClient&) = delete;
    CircuitSyncClient& operator=(const CircuitSyncClient&) = delete;

    /****************************************************************************
     * @brief Connects to a session. Emits sessionJoined() or sessionError().
     * @param[in] host Host name or IP address of the session's server
     * @param[in] port Port the server listens on
     ****************************************************************************/
    void joinSession(const QString& host, quint16 port);

    /****************************************************************************
     * @brief Disconnects from the session, if connected
     ****************************************************************************/
    void leaveSession();

    /****************************************************************************
     * @brief true while connected to a session
     * @details
     * Becomes true just before sessionJoined() is emitted and false as soon
     * as leaveSession() is called or sessionLeft()/sessionError() is emitted.
     ****************************************************************************/
    [[nodiscard]] bool inSession() const { return in_session_; }

    /****************************************************************************
     * @brief Sends a message to the server, if connected
     * @param[in] message From proto::encode()
     ****************************************************************************/
    void sendMessage(const QByteArray& message);

signals:
    /****************************************************************************
     * @brief Connected to the session
     ****************************************************************************/
    void sessionJoined();

    /****************************************************************************
     * @brief Disconnected, either by leaveSession() or by the server
     ****************************************************************************/
    void sessionLeft();

    /****************************************************************************
     * @brief A connection problem, as a message for the user
     ****************************************************************************/
    void sessionError(const QString& message);

    /****************************************************************************
     * @brief The server sent a message
     * @param[in] message For proto::decode()
     ****************************************************************************/
    void messageReceived(const QByteArray& message);
private:
    /****************************************************************************
     * @brief How long joinSession() waits for the server before giving up
     ****************************************************************************/
    static constexpr int K_CONNECT_TIMEOUT_MS = 5000;

    QThread thread_;
    CircuitSyncClientWorker* worker_; // lives on thread_
    quint64 attempt_ = 0;     // current joinSession(); older signals ignored
    bool in_session_ = false; // only touched on this object's thread
};
