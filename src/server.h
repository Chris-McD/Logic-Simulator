/******************************
 *
 * @file server.h
 * @author B. Landis
 * @date 2026-10-28
 *
 * @details
 * Implements Websockets into Logic Simulator to allow users to collaborate in real time.
 * Every collaborator sends the full circuit (the same JSON that save.cpp
 * writes) after each edit. The server keeps the newest circuit, relays it to
 * every other collaborator, and sends it to anyone who joins later.
 *
 * *****************************/

#pragma once

#include <QObject>
#include <QWebSocketServer>
#include <QWebSocket>
#include <QList>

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

private slots:
    /****************************************************************************
     * @brief Registers a new collaborator and sends them the current circuit
     ****************************************************************************/
    void onCollaboratorJoined();

    /****************************************************************************
     * @brief Stores a circuit sent by a collaborator and relays it to the others
     * @param[in] circuitJson Circuit in the save.cpp JSON format
     ****************************************************************************/
    void onCircuitReceived(const QString &circuitJson);

    /****************************************************************************
     * @brief Ignores binary messages, circuits are sent as JSON text
     * @param[in] data The binary message
     ****************************************************************************/
    void onBinaryReceived(const QByteArray &data);

    /****************************************************************************
     * @brief Removes a collaborator who disconnected
     ****************************************************************************/
    void onCollaboratorLeft();

private:
    /****************************************************************************
     * @brief Checks that a message is a circuit in the save.cpp JSON format
     * @param[in] circuitJson The message to check
     * @return true if it parses and has the circuit format tag
     ****************************************************************************/
    static bool isValidCircuit(const QString &circuitJson);

    QWebSocketServer *m_server;
    QList<QWebSocket *> m_collaborators;
    QString m_currentCircuit; // newest circuit JSON, sent to new collaborators
};
