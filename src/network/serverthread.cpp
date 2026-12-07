/*******************************
 *
 * @file serverthread.cpp
 * @author B. Landis
 * @date 2026-12-07
 *
 * @details
 * Implements CircuitSyncServerThread. See serverthread.h.
 *
 * *****************************/

#include "network/serverthread.h"
#include <QMetaObject>
#include "network/server.h"

CircuitSyncServerThread::CircuitSyncServerThread(quint16 port, QObject* parent)
    : QObject(parent),
      anchor_(new QObject)
{
    thread_.setObjectName(QStringLiteral("CircuitSyncServer"));
    anchor_->moveToThread(&thread_);
    connect(&thread_, &QThread::finished, anchor_, &QObject::deleteLater);
    thread_.start();

    // Build the server on its own thread so its sockets belong to it. The
    // blocking call also publishes listening_ and error_ to this thread.
    QMetaObject::invokeMethod(
        anchor_,
        [this, port] {
            server_ = new CircuitSyncServer(port);
            listening_ = server_->isListening();
            error_ = server_->errorString();
        },
        Qt::BlockingQueuedConnection);
}

CircuitSyncServerThread::~CircuitSyncServerThread()
{
    // The server closes its sockets in its destructor, which must run on
    // the thread they belong to
    QMetaObject::invokeMethod(
        anchor_,
        [this] {
            delete server_;
            server_ = nullptr;
        },
        Qt::BlockingQueuedConnection);
    thread_.quit();
    thread_.wait(); // anchor_ is deleted on the thread as it finishes
}

int CircuitSyncServerThread::connectionCount() const
{
    return server_ ? server_->connectionCount() : 0;
}
