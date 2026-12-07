/******************************
 *
 * @file clientworker.h
 * @author B. Landis
 * @date 2026-12-07
 *
 * @details
 * The socket half of CircuitSyncClient (client.h), which runs it on a
 * thread of its own. Only CircuitSyncClient uses this class.
 *
 * Every signal carries the attempt number joinSession() was given, so the
 * client can ignore anything still arriving from a session it has already
 * left.
 *
 * *****************************/

#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QUrl>

class QTimer;
class QWebSocket;

class CircuitSyncClientWorker : public QObject
{
    Q_OBJECT
public:
    explicit CircuitSyncClientWorker(int connect_timeout_ms);
    ~CircuitSyncClientWorker() override;

public slots:
    /****************************************************************************
     * @brief Creates the socket. Called once, on the worker thread.
     ****************************************************************************/
    void init();

    void open(const QUrl& url, quint64 attempt);
    void close();
    void send(const QByteArray& message);

signals:
    void connected(quint64 attempt);
    void disconnected(quint64 attempt);
    void error(quint64 attempt, const QString& message);
    void messageReceived(quint64 attempt, const QByteArray& message);
private:
    int connect_timeout_ms_;
    QWebSocket* socket_ = nullptr; // created by init(), on the worker thread
    QTimer* connect_timer_ = nullptr;
    quint64 attempt_ = 0; // the session the socket currently belongs to
};
