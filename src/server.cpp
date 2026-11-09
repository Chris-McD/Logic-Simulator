/*******************************
 *
 * @file server.cpp
 * @author B. Landis
 * @date 2026-10-28
 *
 * @details
 * Implements CircuitSyncServer. See server.h for how circuits are shared.
 *
 * *****************************/

#include "server.h"
#include "save.h"

#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

CircuitSyncServer::CircuitSyncServer(quint16 port, QObject *parent)
    : QObject(parent),
      m_server(new QWebSocketServer(QStringLiteral("Logic Simulator"),
                                    QWebSocketServer::NonSecureMode, this))
{
    // Start listening on all available network interfaces
    if (m_server->listen(QHostAddress::Any, port))
    {
        qDebug() << "Circuit sync server listening on port" << port;
        connect(m_server, &QWebSocketServer::newConnection,
                this, &CircuitSyncServer::onCollaboratorJoined);
    }
    else
    {
        qDebug() << "Circuit sync server failed to start:" << m_server->errorString();
    }
}

CircuitSyncServer::~CircuitSyncServer()
{
    m_server->close();
    qDeleteAll(m_collaborators);
}

void CircuitSyncServer::onCollaboratorJoined()
{
    QWebSocket *collaborator = m_server->nextPendingConnection();
    if (!collaborator) { return; }

    qDebug() << "Collaborator joined:" << collaborator->peerAddress().toString();

    connect(collaborator, &QWebSocket::textMessageReceived, this, &CircuitSyncServer::onCircuitReceived);
    connect(collaborator, &QWebSocket::binaryMessageReceived, this, &CircuitSyncServer::onBinaryReceived);
    connect(collaborator, &QWebSocket::disconnected, this, &CircuitSyncServer::onCollaboratorLeft);

    m_collaborators.append(collaborator);

    // Bring the new collaborator up to date with the shared circuit
    if (!m_currentCircuit.isEmpty()) { collaborator->sendTextMessage(m_currentCircuit); }
}

void CircuitSyncServer::onCircuitReceived(const QString &circuitJson)
{
    QWebSocket *author = qobject_cast<QWebSocket *>(sender());
    if (!author) { return; }

    if (!isValidCircuit(circuitJson))
    {
        qDebug() << "Rejected invalid circuit from" << author->peerAddress().toString();
        return;
    }

    m_currentCircuit = circuitJson;

    // Relay to everyone except the author, who already has this circuit
    for (QWebSocket *collaborator : std::as_const(m_collaborators))
    {
        if (collaborator != author)
        {
            collaborator->sendTextMessage(circuitJson);
        }
    }
}

void CircuitSyncServer::onBinaryReceived(const QByteArray &data)
{
    qDebug() << "Ignored binary message of" << data.size() << "bytes";
}

void CircuitSyncServer::onCollaboratorLeft()
{
    QWebSocket *collaborator = qobject_cast<QWebSocket *>(sender());
    if (!collaborator) { return; }

    qDebug() << "Collaborator left:" << collaborator->peerAddress().toString();
    m_collaborators.removeAll(collaborator);
    collaborator->deleteLater();
}

bool CircuitSyncServer::isValidCircuit(const QString &circuitJson)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(circuitJson.toUtf8(), &err);
    return err.error == QJsonParseError::NoError && doc.isObject() &&
           doc.object()["format"].toString() == QLatin1String(kCircuitFormat);
}
