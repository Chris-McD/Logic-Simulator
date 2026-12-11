/*******************************
 *
 * @file clientworker.cpp
 * @author B. Landis
 * @date 2026-12-07
 *
 * @details
 * Implements CircuitSyncClientWorker. See clientworker.h.
 *
 * *****************************/

#include "network/clientworker.h"
#include <QTimer>
#include <QWebSocket>
#include "network/client.h"
#include "network/protocol.h"


CircuitSyncClientWorker::CircuitSyncClientWorker(int connect_timeout_ms)
    : connect_timeout_ms_(connect_timeout_ms)
{}

CircuitSyncClientWorker::~CircuitSyncClientWorker()
{
    if (socket_)
    {
        // Don't report this teardown as the session ending
        socket_->disconnect(this);
        socket_->abort();
    }
}

void CircuitSyncClientWorker::init()
{
    socket_ =
        new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    connect_timer_ = new QTimer(this);

    connect(socket_, &QWebSocket::connected, this, [this] {
        connect_timer_->stop();
        emit connected(attempt_);
    });
    connect(socket_, &QWebSocket::disconnected, this,
            [this] { emit disconnected(attempt_); });

    socket_->setMaxAllowedIncomingMessageSize(proto::K_MAX_MESSAGE_BYTES);
    connect(socket_, &QWebSocket::binaryMessageReceived, this,
            [this](const QByteArray& message) {
                proto::logWire("client <-", socket_->peerAddress().toString(),
                               message);
                emit messageReceived(attempt_, message);
            });

    connect(socket_, &QWebSocket::errorOccurred, this,
            [this](QAbstractSocket::SocketError) {
                connect_timer_->stop();
                emit error(attempt_, socket_->errorString());
            });

    // A wrong address can leave the socket "connecting" with no error, so
    // give up after a while instead of waiting silently forever
    connect_timer_->setSingleShot(true);
    connect_timer_->setInterval(connect_timeout_ms_);
    connect(connect_timer_, &QTimer::timeout, this, [this] {
        socket_->abort();
        emit error(attempt_, CircuitSyncClient::tr(
                                 "No answer from the host after %1 seconds")
                                 .arg(connect_timeout_ms_ / 1000));
    });
}

void CircuitSyncClientWorker::open(const QUrl& url, quint64 attempt)
{
    // Drop whatever is left of an earlier session without reporting it:
    // its attempt number is already stale
    if (socket_->state() != QAbstractSocket::UnconnectedState)
        socket_->abort();

    attempt_ = attempt;
    connect_timer_->start();
    socket_->open(url);
}

void CircuitSyncClientWorker::close()
{
    connect_timer_->stop();
    if (socket_->state() != QAbstractSocket::UnconnectedState)
        socket_->close();
}

void CircuitSyncClientWorker::send(const QByteArray& message)
{
    if (socket_->state() != QAbstractSocket::ConnectedState)
    {
        return;
    }

    proto::logWire("client ->", socket_->peerAddress().toString(), message);
    socket_->sendBinaryMessage(message);
}
