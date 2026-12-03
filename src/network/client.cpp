/*******************************
 *
 * @file client.cpp
 * @author B. Landis
 * @date 2026-11-09
 *
 * @details
 * Implements CircuitSyncClient. See client.h.
 *
 * *****************************/

#include "network/client.h"

#include <QDebug>

#include "network/protocol.h"

CircuitSyncClient::CircuitSyncClient(QObject *parent)
    : QObject(parent)
{
    connect(&m_socket, &QWebSocket::connected, this, [this]
    {
        m_connectTimer.stop();
        emit sessionJoined();
    });
    connect(&m_socket, &QWebSocket::disconnected, this, &CircuitSyncClient::sessionLeft);

    m_socket.setMaxAllowedIncomingMessageSize(proto::kMaxMessageBytes);
    connect(&m_socket, &QWebSocket::binaryMessageReceived, this, [this](const QByteArray &message)
    {
        proto::logWire("client <-", m_socket.peerAddress().toString(), message);
        emit messageReceived(message);
    });

    connect(&m_socket, &QWebSocket::errorOccurred, this,
            [this](QAbstractSocket::SocketError) 
            {
                m_connectTimer.stop();
                emit sessionError(m_socket.errorString());
            });

    // A wrong address can leave the socket "connecting" with no error, so
    // give up after a while instead of waiting silently forever
    m_connectTimer.setSingleShot(true);
    m_connectTimer.setInterval(kConnectTimeoutMs);
    connect(&m_connectTimer, &QTimer::timeout, this, [this] 
    {
        m_socket.abort();
        emit sessionError(tr("No answer from the host after %1 seconds")
                              .arg(kConnectTimeoutMs / 1000));
    });
}

void CircuitSyncClient::joinSession(const QString &host, quint16 port)
{
    QUrl url;
    url.setScheme(QStringLiteral("ws"));
    url.setHost(host);
    url.setPort(port);

    if (host.isEmpty() || !url.isValid())
    {
        emit sessionError(tr("\"%1\" is not a valid host address").arg(host));
        return;
    }

    qDebug() << "Joining session at" << url.toString();
    m_connectTimer.start();
    m_socket.open(url);
}

void CircuitSyncClient::leaveSession()
{
    m_connectTimer.stop();
    if (m_socket.state() != QAbstractSocket::UnconnectedState)
        m_socket.close();
}

bool CircuitSyncClient::inSession() const
{
    return m_socket.state() == QAbstractSocket::ConnectedState;
}

void CircuitSyncClient::sendMessage(const QByteArray &message)
{
    if (!inSession()) { return; }

    proto::logWire("client ->", m_socket.peerAddress().toString(), message);
    m_socket.sendBinaryMessage(message);
}
