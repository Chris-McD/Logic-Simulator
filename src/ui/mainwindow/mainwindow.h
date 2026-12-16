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
#include "ui/launchwindow/collabdialog/collabdialog.h"
#include "ui/mainwindow/componentlibrary/componentlibrary.h"
#include "ui/mainwindow/propertiespanel/propertiespanel.h"

QT_BEGIN_NAMESPACE
class QAction;
class QActionGroup;
class QDockWidget;
class QLabel;
class QMenu;
class QTimer;
QT_END_NAMESPACE

class CircuitSync;
class CircuitSyncClient;
class CircuitSyncServerThread;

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
    bool openProject(const QString& path);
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
    bool beginSession(CollabDialog::SessionRole role, const QString& host,
                      quint16 port);

    /*************************************************************************
     * @brief The controls reference shown by Help > Controls
     * @details
     * Read-only HTML listing every implemented mouse gesture, context menu,
     * library placement and keyboard shortcut. Shared by the dialog and the
     * tests so they cannot drift apart.
     *************************************************************************/
    [[nodiscard]] static QString controlsReferenceHtml();

    /*************************************************************************
     * @brief The About box text shown by Help > About
     * @details
     * The app name plus the one-line description the launch window shows.
     * Shared by the dialog and the tests so the copy cannot drift apart.
     *************************************************************************/
    [[nodiscard]] static QString aboutText();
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
     * @brief Controls action handler, shows the controls reference dialog
     *************************************************************************/
    void showControlsHelp();

    /*************************************************************************
     * @brief Places a fresh instance of the named library definition at the
     *        view centre
     * @param[in] name Which subcircuit
     *************************************************************************/
    void placeSubcircuit(const QString& name);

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
    void onSessionError(const QString& message);
private:
    /*************************************************************************
     * @brief Shows the session state in the status bar and enables the
     *        matching Collaborate menu actions
     *************************************************************************/
    void updateSessionUi(const QString& status);
    /*************************************************************************
     * @brief Remembers the project's file, updates the title, and adds it to
     *        the recent projects list
     * @param[in] path Project file, or empty for an untitled project
     *************************************************************************/
    void setProjectPath(const QString& path);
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
    [[nodiscard]] QIcon iconFor(BasicComponents kind) const;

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
    void placeAt(QtComponent* c, const QPointF& scene_pos);
    /*************************************************************************
     * @brief Makes a new, unplaced component of a kind, named like the
     *        toolbar does (switches A, B, ...; LEDs Q0, Q1, ...)
     * @param[in] kind Which component
     *************************************************************************/
    [[nodiscard]] QtComponent* makeNew(BasicComponents kind) const;
    /*************************************************************************
     * @brief Makes a new, unplaced instance of a named library subcircuit
     * @param[in] name Which subcircuit
     * @return nullptr when the library doesn't know the name
     *************************************************************************/
    [[nodiscard]] QtComponent* makeSubcircuit(const QString& name) const;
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
     * @brief Refills the library dock's Circuits folder from the view's
     *        library
     *************************************************************************/
    void refreshSubcircuits();

    /*************************************************************************
     * @brief Adds the definition of every subcircuit in the scene that the
     *        library doesn't know yet (e.g. one a collaborator placed), so
     *        it can be placed here too
     *************************************************************************/
    void adoptSceneSubcircuits();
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
     * @brief The scene the editing actions act on: the view's active level
     *        (drill-down), or the root scene when no level is open
     *************************************************************************/
    [[nodiscard]] CircuitScene* activeScene() const;
    /*************************************************************************
     * @brief Refreshes the Cut/Copy/Paste enablement from the active scene
     *************************************************************************/
    void updateClipboardActions();
    /*************************************************************************
     * @brief Rebinds undo/redo enablement, the selection source and the
     *        AutoRun check to the active scene after a drill-down change
     *************************************************************************/
    void rebindSceneActions();
    /*************************************************************************
     * @brief Shows and raises the properties panel for a component
     * @param[in] c Component to select and show
     *************************************************************************/
    void showProperties(QtComponent* c);

    CircuitView* circuitview_ = nullptr;
    CircuitScene* circuitscene_ = nullptr;
    QDockWidget* properties_dock_ = nullptr;
    QDockWidget* library_dock_ = nullptr;
    ComponentLibrary* component_library_ = nullptr;
    PropertiesPanel* properties_panel_ = nullptr;

    QMenu* file_menu_ = nullptr;
    QMenu* edit_menu_ = nullptr;
    QMenu* view_menu_ = nullptr;
    QMenu* sim_menu_ = nullptr;
    QMenu* collab_menu_ = nullptr;
    QMenu* help_menu_ = nullptr;
    QActionGroup* alignment_group_ = nullptr;
    QAction* new_act_ = nullptr;
    QAction* open_act_ = nullptr;
    QAction* save_act_ = nullptr;
    QAction* exit_act_ = nullptr;
    QAction* undo_act_ = nullptr;
    QAction* redo_act_ = nullptr;
    QAction* select_all_act_ = nullptr;
    QAction* cut_act_ = nullptr;
    QAction* copy_act_ = nullptr;
    QAction* paste_act_ = nullptr;
    QAction* auto_run_act_ = nullptr;
    QAction* run_act_ = nullptr;
    QAction* step_act_ = nullptr;
    QAction* reset_sim_act_ = nullptr;
    QLabel* sim_status_label_ = nullptr;
    QAction* controls_act_ = nullptr; ///< Help > Controls reference
    QAction* about_act_ = nullptr;
    QAction* about_qt_act_ = nullptr;
    QAction* start_session_act_ = nullptr;
    QAction* leave_session_act_ = nullptr;
    QAction* net_debug_act_ = nullptr;

    // Sources rebound to the active scene on every drill-down change
    // (rebindSceneActions): the edit enablement, the selection and the
    // simulation status the status bar shows.
    QMetaObject::Connection scene_sel_conn_;
    QMetaObject::Connection undo_conn_;
    QMetaObject::Connection redo_conn_;
    QMetaObject::Connection sim_conn_;

    CircuitSyncClient* sync_client_ = nullptr;
    CircuitSyncServerThread* sync_server_ = nullptr; // only while hosting
    CircuitSync* circuit_sync_ = nullptr; // sends/applies individual edits
    QString session_address_;             // "host:port", for the status bar
    QString project_path_;                // empty while untitled

    int input_count_ = 0;
    int output_count_ = 0;
    int place_count_ = 0;
};
