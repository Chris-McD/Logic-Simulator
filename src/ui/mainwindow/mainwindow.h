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

#pragma once

#include <QMainWindow>
#include "ui/circuitscene/circuitscene.h"
#include "ui/circuitview/circuitview.h"
#include "ui/mainwindow/propertiespanel/propertiespanel.h"
#include "ui/mainwindow/componentlibrary/componentlibrary.h"
#include "ui/launchwindow/collabdialog/collabdialog.h"

QT_BEGIN_NAMESPACE
class QAction;
class QActionGroup;
class QComboBox;
class QDockWidget;
class QLabel;
class QMenu;
class QTimer;
QT_END_NAMESPACE

class CircuitSync;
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
    /*************************************************************************
     * @brief Creates the window with an empty, untitled circuit
     *************************************************************************/
    MainWindow();

    /*************************************************************************
     * @brief Replaces the circuit with a project file
     * @param[in] path Project file to load
     * @return false if the file could not be read
     *************************************************************************/
    bool openProject(const QString &path);
    /*************************************************************************
     * @brief Replaces the circuit with the starter demo
     *************************************************************************/
    void loadDemo();
    /*************************************************************************
     * @brief Hosts or joins a collaboration session without asking
     * @param[in] role Host on this computer, or join someone else's
     * @param[in] host Address to join ("localhost" when hosting)
     * @param[in] port Port to host on or join
     * @return false if hosting failed to start (a warning was shown)
     *************************************************************************/
    bool beginSession(CollabDialog::SessionRole role, const QString &host, quint16 port);

protected:
#ifndef QT_NO_CONTEXTMENU
    /*************************************************************************
     * @brief Context menu handler, shows an empty menu
     * @param[in] event The context menu event
     *************************************************************************/
    void contextMenuEvent(QContextMenuEvent* event) override;
#endif

private slots:
    /*************************************************************************
     * @brief New file action handler, returns to the launch window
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

    /*************************************************************************
     * @brief Places a fresh instance of the selected library definition
     *************************************************************************/
    void placeSubcircuit();

    /*************************************************************************
     * @brief Places a fresh component of the kind stored on the clicked tool
     *************************************************************************/
    void onComponentToolTriggered();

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
     * @brief Leave Session menu action: if hosting with others connected,
     *        asks for confirmation before ending the session for everyone
     *************************************************************************/
    void confirmLeaveSession();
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
private:
    /*************************************************************************
     * @brief Shows the session state in the status bar and enables the
     *        matching Collaborate menu actions
     *************************************************************************/
    void updateSessionUi(const QString &status);
    /*************************************************************************
     * @brief Remembers the project's file, updates the title, and adds it to
     *        the recent projects list
     * @param[in] path Project file, or empty for an untitled project
     *************************************************************************/
    void setProjectPath(const QString &path);
    /*************************************************************************
     * @brief Resets the switch/LED counters from the components in the scene
     *        so new names don't collide with loaded or received ones
     *************************************************************************/
    void recountLabels();

    /*************************************************************************
     * @brief Renders a component's own paint() into a pixmap for the toolbar
     *        icon
     * @param[in] kind The kind of component to render
     *************************************************************************/
    QIcon iconFor(BasicComponents kind) const;

    /*************************************************************************
     * @brief Places a new component near the centre of the view
     * @param[in] c The component to place
     *************************************************************************/
    void place(QtComponent* c);

    /*************************************************************************
     * @brief adds a tool to the toolbar
     * @param[in] tb toolbar
     * @param[in] text The text on the tool
     * @param[in] kind The kind of component the tool places
     *************************************************************************/
    void addTool(QToolBar* tb, const QString& text, BasicComponents kind);

    /*************************************************************************
     * @brief Places a new component centred on a scene position
     * @param[in] c The component to place
     * @param[in] scenePos Where its centre goes
     *************************************************************************/
    void placeAt(QtComponent *c, const QPointF &scenePos);
    /*************************************************************************
     * @brief Makes a new, unplaced component of a kind, named like the
     *        toolbar does (switches A, B, ...; LEDs Q0, Q1, ...)
     * @param[in] kind Which component
     *************************************************************************/
    QtComponent *makeNew(BasicComponents kind) const;
    /*************************************************************************
     * @brief Creates the dockable component library on the left
     *************************************************************************/
    void createLibraryDock();
    /*************************************************************************
     * @brief Builds a small starter circuit using every gate type
     *************************************************************************/
    void buildDemo();

    /*************************************************************************
     * @brief Builds the toolbar with component and view actions
     *************************************************************************/
    void buildToolbar();
    /*************************************************************************
     * @brief Refills the subcircuit combo from the library
     * @param[in] preferred Name to select after refilling, if present
     *************************************************************************/
    void refreshSubcircuits(const QString& preferred = QString());
    /*************************************************************************
     * @brief Creates the actions (menu actions and view actions)
     *************************************************************************/
    void createActions();
    /*************************************************************************
     * @brief Creates the file/edit/help menus
     *************************************************************************/
    void createMenus();
    /*************************************************************************
     * @brief Creates the dockable properties panel on the right
     *************************************************************************/
    void createPropertiesDock();
        /*************************************************************************
     * @brief Creates the status bar with the simulation time and state
     *************************************************************************/
    void createStatusBar();
    /*************************************************************************
     * @brief Shows the scene's simulation time and state in the status bar
     *************************************************************************/
    void updateSimStatus();
    /*************************************************************************
     * @brief Enables Cut/Copy/Paste/Run to match the selection, clipboard
     *        and AutoRun
     *************************************************************************/
    void updateActions();
    /*************************************************************************
     * @brief Shows and raises the properties panel for a component
     * @param[in] c Component to select and show
     *************************************************************************/
    void showProperties(QtComponent *c);

    CircuitView *circuitview = nullptr;
    CircuitScene *circuitscene = nullptr;
    QDockWidget *propertiesDock = nullptr;
    QDockWidget *libraryDock = nullptr;
    ComponentLibrary *componentLibrary = nullptr;
    PropertiesPanel *propertiesPanel = nullptr;

    QMenu *fileMenu = nullptr;
    QMenu *editMenu = nullptr;
    QMenu *viewMenu = nullptr;
    QMenu *simMenu  = nullptr;
    QMenu *collabMenu = nullptr;
    QMenu *helpMenu = nullptr;
    QActionGroup *alignmentGroup = nullptr;
    QAction *newAct  = nullptr;
    QAction *openAct = nullptr;
    QAction *saveAct = nullptr;
    QAction *exitAct = nullptr;
    QAction *undoAct = nullptr;
    QAction *redoAct = nullptr;
    QAction *selectAllAct = nullptr;
    QAction *cutAct = nullptr;
    QAction *copyAct = nullptr;
    QAction *pasteAct = nullptr;
    QAction *autoRunAct = nullptr;
    QAction *runAct = nullptr;
    QAction *stepAct = nullptr;
    QAction *resetSimAct = nullptr;
    QLabel *simStatusLabel = nullptr;
    QAction *aboutAct = nullptr;
    QAction *aboutQtAct = nullptr;
    QAction *startSessionAct = nullptr;
    QAction *leaveSessionAct = nullptr;

    QComboBox *subcircuitCombo = nullptr;

    CircuitSyncClient *syncClient = nullptr;
    CircuitSyncServer *syncServer = nullptr;   // only while hosting
    CircuitSync *circuitSync = nullptr;        // sends/applies individual edits
    QString sessionAddress;                    // "host:port", for the status bar
    QString projectPath;                       // empty while untitled

    int inputCount = 0;
    int outputCount = 0;
    int placeCount = 0;
};
