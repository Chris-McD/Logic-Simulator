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
#include <QMetaObject>
#include <QUrl>
#include "network/clientworker.h"

CircuitSyncClient::CircuitSyncClient(QObject* parent)
    : QObject(parent),
      worker_(new CircuitSyncClientWorker(K_CONNECT_TIMEOUT_MS))
{
    thread_.setObjectName(QStringLiteral("CircuitSyncClient"));
    worker_->moveToThread(&thread_);

    // Queued (the worker is on another thread), so these run here, in the
    // order the socket emitted them
    connect(worker_, &CircuitSyncClientWorker::connected, this,
            [this](quint64 attempt) {
                if (attempt != attempt_)
                    return;
                in_session_ = true;
                emit sessionJoined();
            });
    connect(worker_, &CircuitSyncClientWorker::disconnected, this,
            [this](quint64 attempt) {
                if (attempt != attempt_)
                    return;
                in_session_ = false;
                emit sessionLeft();
            });
    connect(worker_, &CircuitSyncClientWorker::error, this,
            [this](quint64 attempt, const QString& message) {
                if (attempt != attempt_)
                    return;
                in_session_ = false;
                emit sessionError(message);
            });
    connect(worker_, &CircuitSyncClientWorker::messageReceived, this,
            [this](quint64 attempt, const QByteArray& message) {
                if (attempt == attempt_ && in_session_)
                    emit messageReceived(message);
            });

    // The socket must be closed and destroyed on its own thread: the worker
    // (and the socket it owns) is deleted there as the thread finishes
    connect(&thread_, &QThread::finished, worker_, &QObject::deleteLater);

    thread_.start();
    QMetaObject::invokeMethod(worker_, &CircuitSyncClientWorker::init,
                              Qt::BlockingQueuedConnection);
}

CircuitSyncClient::~CircuitSyncClient()
{
    thread_.quit();
    thread_.wait();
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
    in_session_ = false;
    const quint64 attempt = ++attempt_;
    QMetaObject::invokeMethod(
        worker_, [w = worker_, url, attempt] { w->open(url, attempt); });
}

void CircuitSyncClient::leaveSession()
{
    in_session_ = false;
    QMetaObject::invokeMethod(worker_, &CircuitSyncClientWorker::close);
}

void CircuitSyncClient::sendMessage(const QByteArray& message)
{
    if (!inSession())
    {
        return;
    }

    QMetaObject::invokeMethod(worker_,
                              [w = worker_, message] { w->send(message); });
}
