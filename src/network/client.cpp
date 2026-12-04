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

CircuitSyncClient::CircuitSyncClient(QObject* parent)
    : QObject(parent)
{
    connect(&socket_, &QWebSocket::connected, this, [this] {
        connect_timer_.stop();
        emit sessionJoined();
    });
    connect(&socket_, &QWebSocket::disconnected, this,
            &CircuitSyncClient::sessionLeft);

    socket_.setMaxAllowedIncomingMessageSize(proto::K_MAX_MESSAGE_BYTES);
    connect(&socket_, &QWebSocket::binaryMessageReceived, this,
            [this](const QByteArray& message) {
                proto::logWire("client <-", socket_.peerAddress().toString(),
                               message);
                emit messageReceived(message);
            });

    connect(&socket_, &QWebSocket::errorOccurred, this,
            [this](QAbstractSocket::SocketError) {
                connect_timer_.stop();
                emit sessionError(socket_.errorString());
            });

    // A wrong address can leave the socket "connecting" with no error, so
    // give up after a while instead of waiting silently forever
    connect_timer_.setSingleShot(true);
    connect_timer_.setInterval(K_CONNECT_TIMEOUT_MS);
    connect(&connect_timer_, &QTimer::timeout, this, [this] {
        socket_.abort();
        emit sessionError(tr("No answer from the host after %1 seconds")
                              .arg(K_CONNECT_TIMEOUT_MS / 1000));
    });
}

void CircuitSyncClient::joinSession(const QString& host, quint16 port)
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
    connect_timer_.start();
    socket_.open(url);
}

void CircuitSyncClient::leaveSession()
{
    connect_timer_.stop();
    if (socket_.state() != QAbstractSocket::UnconnectedState)
        socket_.close();
}

bool CircuitSyncClient::inSession() const
{
    return socket_.state() == QAbstractSocket::ConnectedState;
}

void CircuitSyncClient::sendMessage(const QByteArray& message)
{
    if (!inSession())
    {
        return;
    }

    proto::logWire("client ->", socket_.peerAddress().toString(), message);
    socket_.sendBinaryMessage(message);
}
