/******************************
 *
 * @file serverthread.h
 * @author B. Landis
 * @date 2026-12-07
 *
 * @details
 * Runs a CircuitSyncServer (server.h) on a thread of its own. The host's
 * window is also a collaborator, and its GUI can be busy for a while
 * (pasting a large circuit, simulating, a modal dialog). With the server on
 * the GUI thread, everyone else's edits, acks and cursors would wait for
 * that to finish; on its own thread they are relayed at once.
 *
 * The server is created, used and destroyed entirely on its thread, so its
 * sockets never cross threads. This object lives on the thread that made
 * it (the GUI thread) and only hands out values that are safe to read there.
 *
 * *****************************/

#pragma once

#include <QObject>
#include <QString>
#include <QThread>

class CircuitSyncServer;

class CircuitSyncServerThread : public QObject
{
    Q_OBJECT
public:
    /****************************************************************************
     * @brief Starts the thread and a server listening on @p port in it
     * @param[in] port Port to listen on
     * @param[in] parent Qt parent
     * @details Returns once the server has tried to listen, so isListening()
     *          and errorString() are already final.
     ****************************************************************************/
    explicit CircuitSyncServerThread(quint16 port, QObject* parent = nullptr);

    /****************************************************************************
     * @brief Stops the server (disconnecting everyone) and joins the thread
     ****************************************************************************/
    ~CircuitSyncServerThread() override;

    CircuitSyncServerThread(const CircuitSyncServerThread&) = delete;
    CircuitSyncServerThread& operator=(const CircuitSyncServerThread&) = delete;

    /****************************************************************************
     * @brief true if the server started, false if e.g. the port was taken
     ****************************************************************************/
    [[nodiscard]] bool isListening() const { return listening_; }

    /****************************************************************************
     * @brief Why the server failed to start
     ****************************************************************************/
    [[nodiscard]] QString errorString() const { return error_; }

    /****************************************************************************
     * @brief Number of connected sockets, including the host's own connection
     ****************************************************************************/
    [[nodiscard]] int connectionCount() const;
private:
    QThread thread_;
    QObject* anchor_;                      // lives on thread_, runs our calls
    CircuitSyncServer* server_ = nullptr;  // lives on thread_
    bool listening_ = false;               // written before the ctor returns
    QString error_;                        // likewise
};
