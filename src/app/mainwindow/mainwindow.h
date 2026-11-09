/****************************************************************************
 *
 * @file mainwindow.h
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the MainWindow class of the GUI.
 * Owns the CircuitView and CircuitScene, builds the toolbar, menus, and
 * actions, and shows a small starter demo circuit on startup.
 *
 ****************************************************************************/
// File: mainwindow.h
#pragma once

#include "../circuitview/circuitview.h"
#include "../circuitscene/circuitscene.h"
#include <QMainWindow>

QT_BEGIN_NAMESPACE
class QAction;
class QActionGroup;
class QLabel;
class QMenu;
class QTimer;
QT_END_NAMESPACE

class CircuitSyncClient;
class CircuitSyncServer;

/*****************************************************************************
 * @brief MainWindow Class. Top-level window of the GUI.
 * @details
 * Shows the circuit view inside a central widget, adds toolbar/menu actions,
 * and starts a demo circuit so the viewer has something to look at.
 *****************************************************************************/
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow();

protected:
#ifndef QT_NO_CONTEXTMENU
    /*************************************************************************
     * @brief Context menu handler, shows an empty menu
     * @param[in] event The context menu event
     *************************************************************************/
    void contextMenuEvent(QContextMenuEvent *event) override;
#endif

private slots:
    /*************************************************************************
     * @brief New file action handler, currently a no-op
     *************************************************************************/
    void newFile();
    /*************************************************************************
     * @brief Open file action handler, currently a no-op
     *************************************************************************/
    void open();
    /*************************************************************************
     * @brief Save file action handler, currently a no-op
     *************************************************************************/
    void save();
    /*************************************************************************
     * @brief About action handler, shows the application About box
     *************************************************************************/
    void about();
    /*************************************************************************
     * @brief About Qt action handler, currently a no-op
     *************************************************************************/
    void aboutQt();

    // ----- Collaboration ---------------------------------------------------

    /*************************************************************************
     * @brief Opens the collaboration window, then hosts or joins a session
     *************************************************************************/
    void startSession();
    /*************************************************************************
     * @brief Leaves the session; also stops the server if hosting
     *************************************************************************/
    void leaveSession();
    /*************************************************************************
     * @brief Connected: the host shares its circuit so joiners start from it
     *************************************************************************/
    void onSessionJoined();
    /*************************************************************************
     * @brief Disconnected: tidies up and resets the UI
     *************************************************************************/
    void onSessionLeft();
    /*************************************************************************
     * @brief Shows a connection error and ends the session
     * @param[in] message Error text from the socket
     *************************************************************************/
    void onSessionError(const QString &message);
    /*************************************************************************
     * @brief Replaces the local circuit with one from another collaborator
     * @param[in] circuitJson Circuit in the save.cpp JSON format
     *************************************************************************/
    void onCircuitReceived(const QByteArray &circuitJson);
    /*************************************************************************
     * @brief Sends the local circuit to the session (debounce timer timeout)
     *************************************************************************/
    void broadcastCircuit();
private:
    /*************************************************************************
     * @brief Called on every local edit, sends the circuit shortly after so
     *        a burst of edits goes out as one message
     *************************************************************************/
    void scheduleCircuitBroadcast();
    /*************************************************************************
     * @brief Applies pendingRemoteCircuit, waiting until no mouse button is
     *        held so a drag in progress isn't deleted out from under the user
     *************************************************************************/
    void applyPendingRemoteCircuit();
    /*************************************************************************
     * @brief Shows the session state in the status bar and enables the
     *        matching Collaborate menu actions
     *************************************************************************/
    void updateSessionUi(const QString &status);
    /*************************************************************************
     * @brief Resets the switch/LED counters from the components in the scene
     *        so new names don't collide with loaded or received ones
     *************************************************************************/
    void recountLabels();

    /*************************************************************************
     * @brief Renders a component's own paint() into a pixmap for the toolbar
     *        icon
     * @param[in] c The component to render
     *************************************************************************/
    QIcon iconFor(QtComponent *c) const;
    /*************************************************************************
     * @brief Places a new component near the centre of the view
     * @param[in] c The component to place
     *************************************************************************/
    void place(QtComponent *c);
    /*************************************************************************
     * @brief Builds a small starter circuit using every gate type
     *************************************************************************/
    void buildDemo();
    /*************************************************************************
     * @brief Builds the toolbar with component and view actions
     *************************************************************************/
    void buildToolbar();
    /*************************************************************************
     * @brief Creates the actions (menu actions and view actions)
     *************************************************************************/
    void createActions();
    /*************************************************************************
     * @brief Creates the file/edit/help menus
     *************************************************************************/
    void createMenus();

    CircuitView *circuitview;
    CircuitScene *circuitscene;

    QMenu *fileMenu;
    QMenu *editMenu;
    QMenu *helpMenu;
    QMenu *collabMenu;
    QActionGroup *alignmentGroup;
    QAction *newAct;
    QAction *openAct;
    QAction *saveAct;
    QAction *exitAct;
    QAction *undoAct;
    QAction *redoAct;
    QAction *aboutAct;
    QAction *aboutQtAct;
    QAction *startSessionAct;
    QAction *leaveSessionAct;

    CircuitSyncClient *syncClient = nullptr;
    CircuitSyncServer *syncServer = nullptr;   // only while hosting
    QTimer *broadcastTimer = nullptr;
    QString sessionAddress;                    // "host:port", for the status bar
    QByteArray pendingRemoteCircuit;
    bool applyingRemoteCircuit = false;        // stops received circuits being re-sent

    int inputCount = 0;
    int outputCount = 0;
    int placeCount = 0;
};
