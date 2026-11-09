/******************************
 *
 * @file client.h
 * @author B. Landis
 * @date 2026-11-09
 *
 * @details
 * The collaborator's side of a shared session. Connects to a
 * CircuitSyncServer (server.h), sends the local circuit after each edit and
 * reports circuits sent by other collaborators. It only moves JSON; the
 * MainWindow decides when to send and how to apply what arrives.
 *
 * *****************************/

#pragma once

#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QWebSocket>

class CircuitSyncClient : public QObject
{
    Q_OBJECT
public:
    explicit CircuitSyncClient(QObject *parent = nullptr);

    /****************************************************************************
     * @brief Connects to a session. Emits sessionJoined() or sessionError().
     * @param[in] host Host name or IP address of the session's server
     * @param[in] port Port the server listens on
     ****************************************************************************/
    void joinSession(const QString &host, quint16 port);

    /****************************************************************************
     * @brief Disconnects from the session, if connected
     ****************************************************************************/
    void leaveSession();

    /****************************************************************************
     * @brief true while connected to a session
     ****************************************************************************/
    bool inSession() const;

    /****************************************************************************
     * @brief Sends the local circuit to the other collaborators
     * @param[in] circuitJson Circuit from circuitToJson()
     ****************************************************************************/
    void sendCircuit(const QByteArray &circuitJson);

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
    void sessionError(const QString &message);

    /****************************************************************************
     * @brief Another collaborator changed the circuit
     * @param[in] circuitJson Circuit for circuitFromJson()
     ****************************************************************************/
    void circuitReceived(const QByteArray &circuitJson);

private:
    /****************************************************************************
     * @brief How long joinSession() waits for the server before giving up
     ****************************************************************************/
    static constexpr int kConnectTimeoutMs = 5000;

    QWebSocket m_socket;
    QTimer m_connectTimer;
};
