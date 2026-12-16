/****************************************************************************
 *
 * @file mainwindow.cpp
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the MainWindow class implementation of the GUI.
 * Creates the central widget and scene/view, builds the toolbar, menus, and
 * actions, starts a demo circuit, and sets the window title and size.
 *
 ****************************************************************************/

#include "ui/mainwindow/mainwindow.h"
#include <QNetworkInterface>
#include <QtWidgets>
#include <utility>
#include "network/client.h"
#include "network/protocol.h"
#include "network/serverthread.h"
#include "save/save.h"
#include "ui/circuitsync/circuitsync.h"
#include "ui/launchwindow/launchwindow.h"
#include "ui/launchwindow/recentprojects/recentprojects.h"
#include "ui/qtwrappers/qtcircuit/qtcircuit.h"
#include "ui/subcircuit/subcircuitlibrary.h"

/*****************************************************************************
 * @brief MainWindow constructor, initializes the window with the scene and
 *        view
 * @details
 * Creates the central widget, the CircuitScene and CircuitView, builds the
 * toolbar and menus, starts a demo circuit, and fits the view.
 *****************************************************************************/
MainWindow::MainWindow()
{
    auto* central_widget = new QWidget;
    setCentralWidget(central_widget);

    // QWidget *topFiller = new QWidget;
    // topFiller->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    circuitscene_ =
        new CircuitScene("main", this); // parented so it is freed on exit
    circuitview_ = new CircuitView(circuitscene_);

    createActions();
    buildToolbar();
    connect(circuitview_, &CircuitView::subcircuitAdded, this,
            &MainWindow::refreshSubcircuits);

    auto* layout = new QVBoxLayout;
    layout->setContentsMargins(5, 5, 5, 5);
    layout->addWidget(circuitview_);
    central_widget->setLayout(layout);

    createLibraryDock();
    createPropertiesDock();
    createMenus();
    createStatusBar();

    // Collaboration: CircuitSync sends each edit of the scene as it happens
    // and applies the edits of the other collaborators
    sync_client_ = new CircuitSyncClient(this);
    connect(sync_client_, &CircuitSyncClient::sessionJoined, this,
            &MainWindow::onSessionJoined);
    connect(sync_client_, &CircuitSyncClient::sessionLeft, this,
            &MainWindow::onSessionLeft);
    connect(sync_client_, &CircuitSyncClient::sessionError, this,
            &MainWindow::onSessionError);

    circuit_sync_ = new CircuitSync(circuitscene_, sync_client_, this,
                                    &circuitview_->library());
    circuitscene_->setSync(circuit_sync_); // fan-outs share the library entry
    connect(circuit_sync_, &CircuitSync::remoteEditsApplied, this,
            &MainWindow::recountLabels);
    connect(circuit_sync_, &CircuitSync::remoteEditsApplied, this,
            &MainWindow::adoptSceneSubcircuits);

    // Presence: our cursor goes out, everyone else's is drawn on the canvas
    connect(circuitview_, &CircuitView::cursorMoved, circuit_sync_,
            &CircuitSync::sendCursor);
    connect(circuitview_, &CircuitView::cursorLeft, circuit_sync_,
            &CircuitSync::hideCursor);
    connect(circuit_sync_, &CircuitSync::remoteCursorMoved, circuitview_,
            &CircuitView::setRemoteCursor);
    connect(circuit_sync_, &CircuitSync::remoteCursorHidden, circuitview_,
            &CircuitView::removeRemoteCursor);
    connect(circuit_sync_, &CircuitSync::presenceCleared, circuitview_,
            &CircuitView::clearRemoteCursors);
    connect(circuit_sync_, &CircuitSync::userIdAssigned, this,
            [this](quint16 user) {
                updateSessionUi(tr("%1 · You are User %2")
                                    .arg(statusBar()->currentMessage())
                                    .arg(user));
            });

    updateSessionUi(tr("Not in a session"));

    QTimer::singleShot(0, circuitview_, &CircuitView::fitCircuit);

    setProjectPath({});
    setMinimumSize(160, 160);
    resize(1100, 680);
}

/*****************************************************************************
 * @brief MainWindow contextMenuEvent shows an empty menu
 * @param[in] event The context menu event
 *****************************************************************************/
#ifndef QT_NO_CONTEXTMENU
void MainWindow::contextMenuEvent(QContextMenuEvent* event)
{
    QMenu menu(this);
    /*menu.addAction(cutAct);
    menu.addAction(copyAct);
    menu.addAction(pasteAct);*/
    menu.exec(event->globalPos());
}
#endif

/*****************************************************************************
 * @brief MainWindow newFile handler, closes this project and returns to the
 *        launch window
 * @details
 * Asks first if there is anything on the canvas (there is no unsaved-changes
 * tracking yet) or if a collaboration session is running, then leaves the
 * session, shows the launch window, and closes this window.
 *****************************************************************************/
void MainWindow::newFile()
{
    const bool in_session = leave_session_act_->isEnabled();
    if (!circuitscene_->components().isEmpty() || in_session)
    {
        QString text = tr("Close this project and start a new one? "
                          "Anything not saved will be lost.");
        if (in_session)
            text += tr("\n\nThis will also leave the collaboration session.");
        if (QMessageBox::question(this, tr("New Project"), text) !=
            QMessageBox::Yes)
            return;
    }

    if (in_session)
        leaveSession();

    // Show the launcher before closing, so the app never has zero windows
    // (which would quit it)
    auto* launcher = new LaunchWindow; // deletes itself on close
    launcher->show();
    close(); // MainWindow is deleted on close
}

/*****************************************************************************
 * @brief MainWindow open handler, loads a circuit from a JSON file
 *****************************************************************************/
void MainWindow::open()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Open Circuit"), QFileInfo(project_path_).absolutePath(),
        tr("Logic circuit (*.json)"));
    if (path.isEmpty())
        return; // cancelled

    if (!openProject(path))
        QMessageBox::warning(this, tr("Open"),
                             tr("Could not read %1").arg(path));
}

/*****************************************************************************
 * @brief MainWindow openProject replaces the scene with a file's circuit
 * @details
 * Resets the switch/LED counters so new names don't collide with the loaded
 * ones. In a session, CircuitSync queues the loaded circuit for the others.
 *****************************************************************************/
bool MainWindow::openProject(const QString& path)
{
    if (!loadCircuit(*circuitscene_, path.toStdString(),
                     &circuitview_->library()))
        return false;

    refreshSubcircuits();
    recountLabels();
    circuitview_->fitCircuit();
    setProjectPath(path);
    return true;
}

/*****************************************************************************
 * @brief MainWindow loadDemo replaces the scene with the starter circuit
 *****************************************************************************/
void MainWindow::loadDemo()
{
    QFile resource(QStringLiteral(":/demo.json"));
    // removed from disk when it goes out of scope
    const std::unique_ptr<QTemporaryFile> file(
        QTemporaryFile::createNativeFile(resource));
    if (file)
        file->close();

    if (!file || !loadCircuit(*circuitscene_, file->fileName().toStdString(),
                              &circuitview_->library()))
    {
        QMessageBox::warning(this, tr("Demo"),
                             tr("Could not load the demo circuit"));
        return;
    }
    refreshSubcircuits();
    recountLabels();
    circuitview_->fitCircuit();
    setProjectPath({});

    // circuitscene_->clearCircuit();
    // input_count_ = output_count_ = place_count_ = 0;
    // buildDemo();
    // circuitview_->fitCircuit();
    // setProjectPath({});
    // The demo is not a project file, so it gets its own title instead of
    // the untitled-project one, to tell the two apart at a glance.
    setWindowTitle(tr("Demo Circuit - LogiSim"));
}

/*****************************************************************************
 * @brief MainWindow setProjectPath tracks the open file and the title
 *****************************************************************************/
void MainWindow::setProjectPath(const QString& path)
{
    project_path_ = path;
    const QString name =
        path.isEmpty() ? tr("Untitled") : QFileInfo(path).completeBaseName();
    setWindowTitle(tr("%1 - LogiSim").arg(name));
    setWindowFilePath(path); // macOS proxy icon in the title bar

    if (!path.isEmpty())
        RecentProjects::add(path);
}

/*****************************************************************************
 * @brief MainWindow recountLabels resets the switch/LED counters
 * @details
 * Keeps new switch/LED names from colliding with ones that came from a file
 * or from another collaborator.
 *****************************************************************************/
void MainWindow::recountLabels()
{
    input_count_ = output_count_ = place_count_ = 0;
    for (QtComponent* c : circuitscene_->components())
    {
        if (dynamic_cast<QtSwitch*>(c))
            ++input_count_;
        if (dynamic_cast<QtLed*>(c))
            ++output_count_;
    }
}

/*****************************************************************************
 * @brief MainWindow save handler, writes the circuit to a JSON file
 *****************************************************************************/
void MainWindow::save()
{
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Save Circuit"), project_path_, tr("Logic circuit (*.json)"));
    if (path.isEmpty())
        return; // cancelled

    if (!saveCircuit(*circuitscene_, path.toStdString(),
                     &circuitview_->library()))
    {
        QMessageBox::warning(this, tr("Save"),
                             tr("Could not write %1").arg(path));
        return;
    }
    setProjectPath(path);
}

/*****************************************************************************
 * @brief MainWindow about handler, shows the application About box
 * @details
 * Shows the About box with the app-specific aboutText().
 *****************************************************************************/
void MainWindow::about()
{
    QMessageBox::about(this, tr("About LogiSim"), aboutText());
}

/*****************************************************************************
 * @brief MainWindow aboutText returns the About box text
 * @details
 * The app name plus the one-line description the launch window shows.
 *****************************************************************************/
QString MainWindow::aboutText()
{
    return QStringLiteral("LogiSim\n") + tr("Logic circuit simulator");
}

/*****************************************************************************
 * @brief MainWindow aboutQt handler, currently a no-op
 *****************************************************************************/
void MainWindow::aboutQt()
{
    return;
}

/*****************************************************************************
 * @brief MainWindow showControlsHelp shows the controls reference dialog
 * @details
 * A non-modal dialog with a read-only, scrollable browser showing the same
 * reference as the README Controls section.
 *****************************************************************************/
void MainWindow::showControlsHelp()
{
    auto* dialog = new QDialog(this);
    dialog->setObjectName(QStringLiteral("controlsDialog"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(tr("Controls"));

    auto* browser = new QTextBrowser(dialog);
    browser->setReadOnly(true);
    browser->setHtml(controlsReferenceHtml());

    auto* layout = new QVBoxLayout(dialog);
    layout->addWidget(browser);

    dialog->resize(560, 520);
    dialog->show();
}

/*****************************************************************************
 * @brief MainWindow controlsReferenceHtml returns the controls reference
 * @details
 * Single source for the Help > Controls dialog and its tests; keep it in
 * sync with the README Controls section.
 *****************************************************************************/
QString MainWindow::controlsReferenceHtml()
{
    return tr(
        "<h2>Mouse and keyboard on the canvas</h2>"
        "<ul>"
        "<li><b>Mouse wheel</b>: zoom in and out around the cursor.</li>"
        "<li><b>Middle-button drag</b>: pan the view.</li>"
        "<li><b>Left-drag from a pin</b>: draw a wire; release on another "
        "pin to connect them.</li>"
        "<li><b>Left-drag a selected component</b>: move the whole "
        "selection as one undoable step.</li>"
        "<li><b>Click a switch</b>: toggle it.</li>"
        "</ul>"
        "<h2>Component library</h2>"
        "<ul>"
        "<li><b>Drag</b> a library entry onto the canvas to place it under "
        "the cursor.</li>"
        "<li><b>Double-click</b> an entry, or select it and press "
        "<b>Enter</b>, to place it in the middle of the view.</li>"
        "<li>The <b>filter field</b> narrows the list of components.</li>"
        "<li>Right-click a Circuits entry: <b>Rename</b>, <b>Delete</b> or "
        "<b>Edit definition</b>. Rename rejects a name that already "
        "exists; Delete asks for confirmation and leaves existing "
        "instances untouched; Edit definition opens the library definition "
        "as a drill-down level.</li>"
        "</ul>"
        "<h2>Context menus</h2>"
        "<ul>"
        "<li>Right-click a component: <b>Rename</b>, "
        "<b>Properties...</b></li>"
        "<li>Right-click a selection: <b>Create Subcircuit</b></li>"
        "<li>Right-click a subcircuit instance or its pin: "
        "<b>Edit instance</b> — opens the instance's definition as a "
        "drill-down level.</li>"
        "<li>Right-click a top-level subcircuit whose name is in the "
        "library: <b>Edit instance</b> and <b>Edit definition</b> — the "
        "definition level edits the library entry and fans the edit out to "
        "every non-diverged instance.</li>"
        "</ul>"
        "<h2>Subcircuit drill-down</h2>"
        "<ul>"
        "<li><b>Edit instance</b> / <b>Edit definition</b> open a level "
        "scene showing the definition's content.</li>"
        "<li>The <b>breadcrumb</b> trail at the top-left shows the path; "
        "clicking a crumb exits every level above it, applying the edits "
        "as one undo step.</li>"
        "<li><b>Esc</b> exits one level, applying its edits.</li>"
        "</ul>"
        "<h2>Keyboard shortcuts</h2>"
        "<table>"
        "<tr><td>Ctrl+N</td><td>New project</td></tr>"
        "<tr><td>Ctrl+O</td><td>Open project</td></tr>"
        "<tr><td>Ctrl+S</td><td>Save project</td></tr>"
        "<tr><td>Ctrl+Q</td><td>Quit</td></tr>"
        "<tr><td>Ctrl+Z</td><td>Undo</td></tr>"
        "<tr><td>Ctrl+Y</td><td>Redo</td></tr>"
        "<tr><td>Ctrl+A</td><td>Select all</td></tr>"
        "<tr><td>Ctrl+X</td><td>Cut selection</td></tr>"
        "<tr><td>Ctrl+C</td><td>Copy selection</td></tr>"
        "<tr><td>Ctrl+V</td><td>Paste</td></tr>"
        "<tr><td>Ctrl+E</td><td>Toggle AutoRun</td></tr>"
        "<tr><td>F5</td><td>Run the simulation</td></tr>"
        "<tr><td>F10</td><td>Step the simulation</td></tr>"
        "<tr><td>Ctrl+Shift+R</td><td>Reset the simulation; simulation "
        "time resets to 0</td></tr>"
        "<tr><td>Delete / Backspace</td><td>Delete the selection</td></tr>"
        "<tr><td>Esc</td><td>Exit the current subcircuit level, applying "
        "its edits</td></tr>"
        "<tr><td>F</td><td>Fit the view</td></tr>"
        "<tr><td>+ / -</td><td>Zoom in / out</td></tr>"
        "<tr><td>← / → / ↑ / ↓</td><td>Pan the view</td></tr>"
        "<tr><td>Alt+L</td><td>Show or hide the Components dock</td></tr>"
        "<tr><td>Alt+Enter</td><td>Show or hide the Properties panel</td></tr>"
        "</table>"
        "<h2>Menus, toolbar and panels</h2>"
        "<ul>"
        "<li><b>Menus</b>: File, Edit, Collaborate, View, Simulator and "
        "Help.</li>"
        "<li><b>Toolbar</b>: Open, Save, buttons for Input, Output and the "
        "gates, plus Delete, Clear, Fit and Select All. Subcircuits are "
        "placed from the Circuits folder in the Components dock: "
        "double-click or Enter places, dragging onto the canvas drops "
        "at the cursor.</li>"
        "<li><b>Panels</b>: the Components and Properties docks can be "
        "shown or hidden from the View menu (Alt+L, Alt+Enter); the status "
        "bar shows simulation and session state.</li>"
        "<li><b>Launch window</b>: start a new project, open a saved one, "
        "collaborate or open the demo circuit; recent projects open with a "
        "double-click.</li>"
        "</ul>");
}

void MainWindow::createActions()
{
    new_act_ = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::DocumentNew),
                           tr("&New Project..."), this);
    new_act_->setShortcuts(QKeySequence::New);
    new_act_->setStatusTip(
        tr("Close this project and return to the start screen"));
    connect(new_act_, &QAction::triggered, this, &MainWindow::newFile);

    open_act_ = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::DocumentOpen),
                            tr("&Open..."), this);
    open_act_->setShortcuts(QKeySequence::Open);
    open_act_->setStatusTip(tr("Open an existing file"));
    connect(open_act_, &QAction::triggered, this, &MainWindow::open);

    save_act_ = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::DocumentSave),
                            tr("&Save"), this);
    save_act_->setShortcuts(QKeySequence::Save);
    save_act_->setStatusTip(tr("Save the document to disk"));
    connect(save_act_, &QAction::triggered, this, &MainWindow::save);

    exit_act_ = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::ApplicationExit),
                            tr("E&xit"), this);
    exit_act_->setShortcuts(QKeySequence::Quit);
    exit_act_->setStatusTip(tr("Exit the application"));
    connect(exit_act_, &QAction::triggered, this, &QWidget::close);

    // Undo/redo route to the ACTIVE scene (a drill-down level has its own
    // stack); enablement is rebound on every scene change.
    undo_act_ = new QAction(tr("&Undo"), this);
    undo_act_->setShortcuts(QKeySequence::Undo);
    undo_act_->setStatusTip(tr("Undo the last operation"));
    connect(undo_act_, &QAction::triggered, this, [this] {
        if (auto* scene = activeScene())
            scene->undoStack()->undo();
    });

    redo_act_ = new QAction(tr("&Redo"), this);
    redo_act_->setShortcuts(QKeySequence::Redo);
    redo_act_->setStatusTip(tr("Redo the last operation"));
    connect(redo_act_, &QAction::triggered, this, [this] {
        if (auto* scene = activeScene())
            scene->undoStack()->redo();
    });

    select_all_act_ = new QAction(tr("Select &All"), this);
    select_all_act_->setShortcuts(QKeySequence::SelectAll);
    select_all_act_->setStatusTip(tr("Select every component and wire"));
    // D7: Select All follows the ACTIVE scene like placement does, so at
    // depth it selects the level's items and leaves the hidden root alone.
    connect(select_all_act_, &QAction::triggered, this, [this] {
        if (auto* scene = activeScene())
            scene->selectAllItems();
    });

    cut_act_ = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::EditCut),
                           tr("Cu&t"), this);
    cut_act_->setShortcuts(QKeySequence::Cut);
    cut_act_->setStatusTip(tr("Cut the selected components to the clipboard"));
    connect(cut_act_, &QAction::triggered, this, [this] {
        if (auto* scene = activeScene())
            scene->cutSelection();
    });

    copy_act_ = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::EditCopy),
                            tr("&Copy"), this);
    copy_act_->setShortcuts(QKeySequence::Copy);
    copy_act_->setStatusTip(
        tr("Copy the selected components to the clipboard"));
    connect(copy_act_, &QAction::triggered, this, [this] {
        if (auto* scene = activeScene())
        {
            // D1=c: a component-less selection (e.g. a lone wire) still
            // clears the clipboard, so the status bar says why nothing was
            // copied instead of the action looking broken.
            if (!scene->copySelection())
                statusBar()->showMessage(tr("No components to copy"));
        }
    });

    paste_act_ = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::EditPaste),
                             tr("&Paste"), this);
    paste_act_->setShortcuts(QKeySequence::Paste);
    paste_act_->setStatusTip(tr("Paste components from the clipboard"));
    connect(paste_act_, &QAction::triggered, this, [this] {
        if (auto* scene = activeScene())
            scene->paste();
    });

    // Cut needs a selected component and Copy a non-empty selection in the
    // ACTIVE scene; Paste copied components on the clipboard. The selection
    // source follows the scene.
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this,
            &MainWindow::updateClipboardActions);
    connect(circuitview_, &CircuitView::sceneChanged, this,
            &MainWindow::rebindSceneActions);

    // ----- Simulator --------------------------------------------------------
    auto_run_act_ = new QAction(tr("&AutoRun"), this);
    auto_run_act_->setCheckable(true);
    auto_run_act_->setChecked(circuitscene_->autoRun());
    auto_run_act_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_E));
    auto_run_act_->setStatusTip(tr("Simulate after every change. Turn off to "
                                   "run or step the simulation by hand"));
    connect(auto_run_act_, &QAction::toggled, this, [this](bool on) {
        if (auto* scene = activeScene())
            scene->setAutoRun(on);
        updateActions();
    });

    run_act_ =
        new QAction(QIcon::fromTheme(QIcon::ThemeIcon::MediaPlaybackStart),
                    tr("&Run Simulation"), this);
    run_act_->setShortcut(QKeySequence(Qt::Key_F5));
    run_act_->setStatusTip(tr("Run until the circuit settles"));
    // Run, Step and Reset act on the ACTIVE scene: a drill-down level has
    // its own simulation, and the hidden root must not be touched.
    connect(run_act_, &QAction::triggered, this, [this] {
        if (auto* scene = activeScene())
            scene->simulate();
    });

    step_act_ =
        new QAction(QIcon::fromTheme(QIcon::ThemeIcon::MediaSkipForward),
                    tr("&Step Simulation"), this);
    step_act_->setShortcut(QKeySequence(Qt::Key_F10));
    step_act_->setStatusTip(tr("Run one simulation pass"));
    connect(step_act_, &QAction::triggered, this, [this] {
        if (auto* scene = activeScene())
            scene->stepSimulation();
    });

    reset_sim_act_ =
        new QAction(QIcon::fromTheme(QIcon::ThemeIcon::ViewRefresh),
                    tr("R&eset Simulation"), this);
    reset_sim_act_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R));
    reset_sim_act_->setStatusTip(
        tr("Set every signal back to unknown (U); switches keep their "
           "positions; simulation time resets to 0"));
    connect(reset_sim_act_, &QAction::triggered, this, [this] {
        if (auto* scene = activeScene())
            scene->resetSimulation();
    });

    updateActions();
    rebindSceneActions(); // bind edit enablement to the root scene

    controls_act_ = new QAction(tr("&Controls"), this);
    controls_act_->setObjectName(QStringLiteral("helpControlsAction"));
    controls_act_->setStatusTip(
        tr("Show a reference of the controls and shortcuts"));
    connect(controls_act_, &QAction::triggered, this,
            &MainWindow::showControlsHelp);

    about_act_ = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::HelpAbout),
                             tr("&About"), this);
    about_act_->setStatusTip(tr("Show the application's About box"));
    connect(about_act_, &QAction::triggered, this, &MainWindow::about);

    start_session_act_ = new QAction(tr("&Host or Join Session..."), this);
    start_session_act_->setStatusTip(
        tr("Work on this circuit together with others"));
    connect(start_session_act_, &QAction::triggered, this,
            &MainWindow::startSession);

    leave_session_act_ = new QAction(tr("&Leave Session"), this);
    leave_session_act_->setStatusTip(tr("Stop sharing this circuit"));
    connect(leave_session_act_, &QAction::triggered, this,
            &MainWindow::confirmLeaveSession);

    // Logs every message sent or received (cursor moves excepted) through the
    // logicsim.proto category. The choice is remembered between runs.
    net_debug_act_ = new QAction(tr("Network &Debug Log"), this);
    net_debug_act_->setCheckable(true);
    net_debug_act_->setStatusTip(
        tr("Print every collaboration message sent or received to the "
           "debug output"));
    const bool net_debug_on =
        QSettings()
            .value(QStringLiteral("debug/network"), lcProto().isDebugEnabled())
            .toBool();
    const auto apply_net_debug = [](bool on) {
        QLoggingCategory::setFilterRules(
            on ? QStringLiteral("logicsim.proto.debug=true")
               : QStringLiteral("logicsim.proto.debug=false"));
    };
    apply_net_debug(net_debug_on);
    net_debug_act_->setChecked(net_debug_on);
    connect(net_debug_act_, &QAction::toggled, this,
            [apply_net_debug](bool on) {
                apply_net_debug(on);
                QSettings().setValue(QStringLiteral("debug/network"), on);
            });

    about_qt_act_ = new QAction(tr("About &Qt"), this);
    about_qt_act_->setStatusTip(tr("Show the Qt library's About box"));
    connect(about_qt_act_, &QAction::triggered, qApp, &QApplication::aboutQt);
    connect(about_qt_act_, &QAction::triggered, this, &MainWindow::aboutQt);
}

void MainWindow::createMenus()
{
    file_menu_ = menuBar()->addMenu(tr("&File"));
    file_menu_->addAction(new_act_);
    file_menu_->addAction(open_act_);
    file_menu_->addAction(save_act_);
    file_menu_->addSeparator();
    file_menu_->addAction(exit_act_);

    edit_menu_ = menuBar()->addMenu(tr("&Edit"));
    edit_menu_->addAction(undo_act_);
    edit_menu_->addAction(redo_act_);
    edit_menu_->addSeparator();
    edit_menu_->addAction(cut_act_);
    edit_menu_->addAction(copy_act_);
    edit_menu_->addAction(paste_act_);
    edit_menu_->addSeparator();
    edit_menu_->addAction(select_all_act_);

    collab_menu_ = menuBar()->addMenu(tr("&Collaborate"));
    collab_menu_->addAction(start_session_act_);
    collab_menu_->addAction(leave_session_act_);
    collab_menu_->addSeparator();
    collab_menu_->addAction(net_debug_act_);

    view_menu_ = menuBar()->addMenu(tr("&View"));
    view_menu_->addAction(library_dock_->toggleViewAction());
    view_menu_->addAction(properties_dock_->toggleViewAction());

    sim_menu_ = menuBar()->addMenu(tr("&Simulator"));
    sim_menu_->addAction(auto_run_act_);
    sim_menu_->addSeparator();
    sim_menu_->addAction(run_act_);
    sim_menu_->addAction(step_act_);
    sim_menu_->addSeparator();
    sim_menu_->addAction(reset_sim_act_);

    help_menu_ = menuBar()->addMenu(tr("&Help"));
    help_menu_->addAction(controls_act_);
    help_menu_->addAction(about_act_);
    help_menu_->addAction(about_qt_act_);
}

/*****************************************************************************
 * @brief MainWindow createLibraryDock puts the component library in a dock
 *        on the left
 * @details
 * Double-click (or Enter) adds a component or subcircuit in the middle of
 * the view; dragging one onto the canvas drops it under the cursor.
 *****************************************************************************/
void MainWindow::createLibraryDock()
{
    component_library_ = new ComponentLibrary(
        [this](BasicComponents kind) { return iconFor(kind); });

    library_dock_ = new QDockWidget(tr("Components"), this);
    library_dock_->setObjectName(QStringLiteral("ComponentsDock"));
    library_dock_->setAllowedAreas(Qt::LeftDockWidgetArea |
                                   Qt::RightDockWidgetArea);
    library_dock_->setWidget(component_library_);
    library_dock_->setMinimumWidth(200);
    addDockWidget(Qt::LeftDockWidgetArea, library_dock_);

    QAction* toggle = library_dock_->toggleViewAction();
    toggle->setShortcut(QKeySequence(Qt::ALT | Qt::Key_L));
    toggle->setStatusTip(tr("Show or hide the component library"));

    connect(component_library_, &ComponentLibrary::placeRequested, this,
            [this](BasicComponents kind) { place(makeNew(kind)); });
    connect(component_library_, &ComponentLibrary::subcircuitPlaceRequested,
            this, &MainWindow::placeSubcircuit);
    connect(circuitview_, &CircuitView::componentDropped, this,
            [this](BasicComponents kind, const QPointF& pos) {
                placeAt(makeNew(kind), pos);
            });
    connect(circuitview_, &CircuitView::subcircuitDropped, this,
            [this](const QString& name, const QPointF& pos) {
                if (QtComponent* c = makeSubcircuit(name))
                    placeAt(c, pos);
            });

    // Every library mutation (add, rename, delete, definition edit) refills
    // the Circuits folder. Rename collisions are rejected with feedback;
    // delete only drops the library entry, leaving instances untouched.
    // Successful renames and deletes also travel to the session, so the
    // collaborators' libraries and docks follow. Edit definition opens the
    // library definition as a drill-down level; inside an open level the
    // push is refused with feedback, since the level's edits would
    // otherwise be dropped on exit (05-r1 R3).
    circuitview_->library().on_change = [this] { refreshSubcircuits(); };
    connect(
        component_library_, &ComponentLibrary::subcircuitRenameRequested, this,
        [this](const QString& from, const QString& to) {
            if (!circuitview_->library().rename(from.toStdString(),
                                                to.toStdString()))
                QMessageBox::warning(
                    this, tr("Rename Subcircuit"),
                    tr("A subcircuit named \"%1\" already exists.").arg(to));
            else
                circuit_sync_->sendLibraryRename(from.toStdString(),
                                                 to.toStdString());
        });
    connect(component_library_, &ComponentLibrary::subcircuitDeleteRequested,
            this, [this](const QString& name) {
                if (circuitview_->library().remove(name.toStdString()))
                    circuit_sync_->sendLibraryDelete(name.toStdString());
            });
    connect(component_library_, &ComponentLibrary::subcircuitEditDefRequested,
            this, [this](const QString& name) {
                if (circuitview_->navDepth() > 0)
                {
                    QMessageBox::warning(
                        this, tr("Edit Definition"),
                        tr("Close the open level first: editing a definition "
                           "inside a level would discard the level's edits."));
                    return;
                }
                circuitview_->pushDefinition(name.toStdString());
            });

    refreshSubcircuits();
}


/*****************************************************************************
 * @brief MainWindow createPropertiesDock puts the properties panel in a
 *        dock on the right
 * @details
 * The dock can be closed, floated or moved; View > Properties (Alt+Enter)
 * brings it back. Right-click > Properties on a component opens it too.
 *****************************************************************************/
void MainWindow::createPropertiesDock()
{
    properties_panel_ = new PropertiesPanel(circuitscene_);

    properties_dock_ = new QDockWidget(tr("Properties"), this);
    properties_dock_->setObjectName(QStringLiteral("PropertiesDock"));
    properties_dock_->setAllowedAreas(Qt::LeftDockWidgetArea |
                                      Qt::RightDockWidgetArea);
    properties_dock_->setWidget(properties_panel_);
    properties_dock_->setMinimumWidth(220);
    addDockWidget(Qt::LeftDockWidgetArea, properties_dock_);

    splitDockWidget(library_dock_, properties_dock_, Qt::Vertical);
    resizeDocks({library_dock_, properties_dock_}, {380, 240}, Qt::Vertical);

    QAction* toggle = properties_dock_->toggleViewAction();
    toggle->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Return));
    toggle->setStatusTip(tr("Show or hide the properties panel"));

    connect(circuitview_, &CircuitView::propertiesRequested, this,
            &MainWindow::showProperties);
}

/*****************************************************************************
 * @brief MainWindow showProperties selects a component and opens the
 *        properties panel on it, with the label ready to edit
 * @param[in] c Component
 *****************************************************************************/
void MainWindow::showProperties(QtComponent* c)
{
    if (!c)
        return;
    // The component comes from the ACTIVE scene's context menu: clear that
    // scene's selection, not the (possibly hidden) root's.
    if (CircuitScene* scene = activeScene())
        scene->clearSelection();
    c->setSelected(true);
    properties_dock_->show();
    properties_dock_->raise();
    properties_panel_->focusLabel();
}

/*****************************************************************************
 * @brief MainWindow createStatusBar shows the simulation time and state
 * @details
 * Creating the status bar also makes the actions' status tips visible.
 *****************************************************************************/
void MainWindow::createStatusBar()
{
    sim_status_label_ = new QLabel;
    sim_status_label_->setObjectName(QStringLiteral("simStatusLabel"));
    statusBar()->addPermanentWidget(sim_status_label_);
    // The simulationChanged subscription lives in rebindSceneActions(), so
    // it follows the active scene on every drill-down change.
    updateSimStatus();
}

/*****************************************************************************
 * @brief MainWindow updateSimStatus shows the scene's time and state
 *****************************************************************************/
void MainWindow::updateSimStatus()
{
    // The ACTIVE scene's status: drilling into a level shows that level's
    // simulation, not the hidden root's.
    const CircuitScene* scene = activeScene();
    QString state;
    switch (scene->simStatus())
    {
    case CircuitScene::SimStatus::SETTLED: state = tr("Stable"); break;
    case CircuitScene::SimStatus::PENDING:
        state = tr("Changes pending: Step (F10) or Run (F5)");
        break;
    case CircuitScene::SimStatus::UNSTABLE:
        state = tr("Did not settle: oscillating?");
        break;
    }
    sim_status_label_->setText(
        tr("%1  |  Time %2  |  %3")
            .arg(scene->autoRun() ? tr("AutoRun") : tr("Manual"))
            .arg(scene->time())
            .arg(state));
}

/*****************************************************************************
 * @brief MainWindow updateActions enables actions that can do something
 * @details
 * Cut/Copy need a selected component, Paste a circuit on the clipboard,
 * and Run is only needed with the ACTIVE scene's AutoRun off.
 *****************************************************************************/
void MainWindow::updateActions()
{
    if (CircuitScene* scene = activeScene())
        run_act_->setEnabled(!scene->autoRun());
}

/*****************************************************************************
 * @brief MainWindow activeScene, the scene the editing actions act on
 * @return The view's active drill-down level, or the root scene at root
 *****************************************************************************/
CircuitScene* MainWindow::activeScene() const
{
    return circuitview_ ? circuitview_->currentScene() : circuitscene_;
}

/*****************************************************************************
 * @brief MainWindow updateClipboardActions refreshes the edit enablement
 * @details
 * Cut needs a selected component, Copy a non-empty selection (a
 * component-less copy clears the clipboard), Paste copied components on
 * the clipboard.
 *****************************************************************************/
void MainWindow::updateClipboardActions()
{
    bool any_comp = false;
    bool any_item = false;
    if (CircuitScene* scene = activeScene())
    {
        for (QGraphicsItem* it : scene->selectedItems())
        {
            any_item = true;
            if (dynamic_cast<QtComponent*>(it))
            {
                any_comp = true;
                break;
            }
        }
    }
    cut_act_->setEnabled(any_comp);
    // Copy runs for ANY non-empty selection: copying a component-less
    // selection (e.g. a lone wire) clears the clipboard (QA D2), so gating
    // it on a selected component would grey the action out before the
    // shortcut ever reaches the clearing copySelection() path.
    copy_act_->setEnabled(any_item);
    paste_act_->setEnabled(CircuitScene::canPaste());
}

/*****************************************************************************
 * @brief MainWindow rebindSceneActions rebinds edit enablement, the status
 *        bar and the properties panel to the active scene
 * @details
 * Undo/redo enablement follows the active scene's stack, the clipboard
 * enablement its selection, the status bar its simulation status, and the
 * properties panel its selection — all after a drill-down push or pop
 * swapped the scene.
 *****************************************************************************/
void MainWindow::rebindSceneActions()
{
    QObject::disconnect(scene_sel_conn_);
    QObject::disconnect(undo_conn_);
    QObject::disconnect(redo_conn_);
    QObject::disconnect(sim_conn_);

    CircuitScene* scene = activeScene();
    if (!scene)
        return;

    scene_sel_conn_ = connect(scene, &QGraphicsScene::selectionChanged, this,
                              &MainWindow::updateClipboardActions);
    undo_conn_ = connect(scene->undoStack(), &QUndoStack::canUndoChanged,
                         undo_act_, &QAction::setEnabled);
    redo_conn_ = connect(scene->undoStack(), &QUndoStack::canRedoChanged,
                         redo_act_, &QAction::setEnabled);
    sim_conn_ = connect(scene, &CircuitScene::simulationChanged, this,
                        &MainWindow::updateSimStatus);
    // The signals only fire on CHANGE, so rebind alone would leave the old
    // scene's enablement on the actions: apply the new stack's state now.
    undo_act_->setEnabled(scene->undoStack()->canUndo());
    redo_act_->setEnabled(scene->undoStack()->canRedo());

    auto_run_act_->setChecked(scene->autoRun());
    updateClipboardActions();
    // The status bar and the properties panel do not exist yet on the first
    // rebind (inside createActions); both bind to the root scene at
    // construction, so only a real drill-down change needs this.
    if (sim_status_label_)
        updateSimStatus();
    if (properties_panel_)
        properties_panel_->setScene(scene);
}

// Render a component's own paint() into a pixmap for the toolbar icon.
QIcon MainWindow::iconFor(BasicComponents kind) const
{
    const std::unique_ptr<QtComponent> c(makeNew(kind));
    const QRectF br = c->boundingRect();
    const int w = 64, h = 44;
    QPixmap pm(w * 2, h * 2);
    pm.setDevicePixelRatio(2);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const double s = qMin(w / br.width(), h / br.height());
    p.translate(w / 2.0, h / 2.0);
    p.scale(s, s);
    p.translate(-br.center());
    QStyleOptionGraphicsItem opt;
    c->paint(&p, &opt, nullptr);

    return {pm};
}

void MainWindow::addTool(QToolBar* tb, const QString& text,
                         BasicComponents kind)
{
    QAction* a = tb->addAction(iconFor(kind), text);
    a->setToolTip(QStringLiteral("Add %1").arg(text));
    a->setData(static_cast<int>(kind));
    connect(a, &QAction::triggered, this,
            &MainWindow::onComponentToolTriggered);
}

void MainWindow::onComponentToolTriggered()
{
    auto* a = qobject_cast<QAction*>(sender());
    place(makeNew(static_cast<BasicComponents>(a->data().toInt())));
}

void MainWindow::buildToolbar()
{
    QToolBar* tb = addToolBar(QStringLiteral("Components"));
    tb->setMovable(false);
    tb->setIconSize(QSize(48, 32));
    tb->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);

    tb->addAction(open_act_);
    tb->addAction(save_act_);
    tb->addSeparator();

    addTool(tb, QStringLiteral("Input"), BasicComponents::SWITCH);

    addTool(tb, QStringLiteral("Output"), BasicComponents::LED);

    tb->addSeparator();
    addTool(tb, QStringLiteral("NOT"), BasicComponents::NOT);
    addTool(tb, QStringLiteral("AND"), BasicComponents::AND);
    addTool(tb, QStringLiteral("OR"), BasicComponents::OR);
    addTool(tb, QStringLiteral("XOR"), BasicComponents::XOR);
    addTool(tb, QStringLiteral("NAND"), BasicComponents::NAND);
    addTool(tb, QStringLiteral("NOR"), BasicComponents::NOR);
    tb->addSeparator();

    QAction* del = tb->addAction(QStringLiteral("Delete"));
    del->setShortcuts({QKeySequence::Delete, QKeySequence(Qt::Key_Backspace)});
    // Delete routes to the ACTIVE scene, never blindly to the root.
    connect(del, &QAction::triggered, this, [this] {
        if (auto* scene = activeScene())
            scene->deleteSelected();
    });

    QAction* clear = tb->addAction(QStringLiteral("Clear"));
    // Clear acts on the ACTIVE scene, like the sim actions and Delete:
    // inside a level it empties the level, not the hidden root.
    connect(clear, &QAction::triggered, this, [this] {
        if (auto* scene = activeScene())
            scene->clearCircuit();
        input_count_ = output_count_ = place_count_ = 0;
    });

    QAction* fit = tb->addAction(QStringLiteral("Fit"));
    fit->setShortcut(QKeySequence(Qt::Key_F));
    connect(fit, &QAction::triggered, circuitview_, &CircuitView::fitCircuit);

    tb->addAction(select_all_act_);

    auto* zin = new QAction(this);
    zin->setShortcut(QKeySequence::ZoomIn);
    zin->setShortcut(QKeySequence(Qt::Key_Equal));
    connect(zin, &QAction::triggered, circuitview_, &CircuitView::zoomIn);

    auto* zout = new QAction(this);
    zout->setShortcut(QKeySequence::ZoomOut);
    zout->setShortcut(QKeySequence(Qt::Key_Minus));
    connect(zout, &QAction::triggered, circuitview_, &CircuitView::zoomOut);

    addActions({zin, zout, undo_act_, redo_act_});
}

/*****************************************************************************
 * @brief Refills the library dock's Circuits folder from the view's library
 *****************************************************************************/
void MainWindow::refreshSubcircuits()
{
    if (!component_library_)
        return;
    QStringList names;
    for (const SubcircuitDef& def : circuitview_->library().definitions())
        names << QString::fromStdString(def.name);
    component_library_->setSubcircuits(names);
}

void MainWindow::adoptSceneSubcircuits()
{
    bool added = false;
    for (QtComponent* c : circuitscene_->components())
        if (const auto* circuit = dynamic_cast<const QtCircuit*>(c))
            added |= circuitview_->library().add(circuit->definition());
    if (added)
        refreshSubcircuits();
}

/*****************************************************************************
 * @brief Places a fresh instance of the named library definition at the
 *        view centre
 * @details Goes through place()/addComponent() so each placement is undoable.
 *****************************************************************************/
void MainWindow::placeSubcircuit(const QString& name)
{
    if (QtComponent* c = makeSubcircuit(name))
        place(c);
}

// Make a new component of a kind, named the way the toolbar names them.
QtComponent* MainWindow::makeNew(BasicComponents kind) const
{
    switch (kind)
    {
    case BasicComponents::SWITCH:
        return new QtSwitch(
            std::string(1, static_cast<char>('A' + (input_count_ % 26))));
    case BasicComponents::LED:
        return new QtLed("Q" + std::to_string(output_count_));
    default: return new QtGate(kind);
    }
}

// Make a new, unplaced instance of a named library subcircuit, or nullptr
// when the library doesn't know the name.
QtComponent* MainWindow::makeSubcircuit(const QString& name) const
{
    const SubcircuitDef* def = circuitview_->library().get(name.toStdString());
    return def ? new QtCircuit(*def) : nullptr;
}

// Place a new component near the centre of the view, cascading so
// repeated clicks don't stack items exactly on top of each other.
void MainWindow::place(QtComponent* c)
{
    const QPointF centre =
        circuitview_->mapToScene(circuitview_->viewport()->rect().center());
    const QPointF offset(20 * (place_count_ % 6), 20 * (place_count_ % 6));
    ++place_count_;
    placeAt(c, centre + offset);
}

// Place a new component centred on scenePos (snapped to the grid by
// QtComponent) and select it.
void MainWindow::placeAt(QtComponent* c, const QPointF& scene_pos)
{
    if (dynamic_cast<QtSwitch*>(c))
        ++input_count_;
    if (dynamic_cast<QtLed*>(c))
        ++output_count_;

    // D5=a: place into the ACTIVE scene. Inside a level the caller's
    // coordinates come from the view mapped through that level, so the
    // hidden root must not be the target (Run-010 task-11).
    CircuitScene* scene = activeScene();
    scene->clearSelection();
    scene->addComponent(c, scene_pos - c->boundingRect().center());
    c->setSelected(true);
}

// A small starter circuit that uses every gate type.
void MainWindow::buildDemo()
{
    auto* a = new QtSwitch("A");
    auto* b = new QtSwitch("B");
    circuitscene_->addComponent(a, {-20, 0});
    circuitscene_->addComponent(b, {0, 100});
    input_count_ = 2;

    struct Row
    {
        BasicComponents kind;
        std::string label;
        double y;
    };

    const Row rows[] = {
        {BasicComponents::XOR, "A ⊕ B", -180},
        {BasicComponents::NAND, "¬(A ∧ B)", -80},
        {BasicComponents::AND, "A ∧ B", 20},
        {BasicComponents::OR, "A ∨ B", 120},
        {BasicComponents::NOR, "¬(A ∨ B)", 220},
        {BasicComponents::NOT, "¬A", 320},
    };

    for (const Row& r : rows)
    {
        auto* g = new QtGate(r.kind);
        auto* led = new QtLed(r.label);
        circuitscene_->addComponent(g, {200, r.y});
        circuitscene_->addComponent(led, {360, r.y});

        circuitscene_->connectPins(a->outputPin(0), g->inputPin(0));

        if (g->inputPins().size() > 1)
            circuitscene_->connectPins(b->outputPin(0), g->inputPin(1));

        circuitscene_->connectPins(g->outputPin(0), led->inputPin(0));
    }
    output_count_ = 2;

    a->set(State::ON); // drives A's net (set_state would not)
    circuitscene_->simulate();
}


// ===========================================================================
// Collaboration
// ===========================================================================

/*****************************************************************************
 * @brief MainWindow startSession shows the collaboration window and hosts or
 *        joins
 * @details
 * The host runs a CircuitSyncServer (on its own thread, see
 * serverthread.h) and joins it like everyone else, so
 * there is only one code path for sending and receiving circuits.
 *****************************************************************************/
void MainWindow::startSession()
{
    CollabDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    beginSession(dialog.sessionRole(), dialog.hostAddress(), dialog.port());
}

/*****************************************************************************
 * @brief MainWindow beginSession hosts or joins with already-chosen settings
 *****************************************************************************/
bool MainWindow::beginSession(CollabDialog::SessionRole role,
                              const QString& host, quint16 port)
{
    if (role == CollabDialog::SessionRole::HOST)
    {
        // on its own thread, so relaying never waits for this window
        sync_server_ = new CircuitSyncServerThread(port, this);
        if (!sync_server_->isListening())
        {
            QMessageBox::warning(this, tr("Host Session"),
                                 tr("Could not host on port %1: %2")
                                     .arg(port)
                                     .arg(sync_server_->errorString()));
            delete sync_server_;
            sync_server_ = nullptr;
            return false;
        }

        // Show an address others on the network can type into "Join"
        QString lan_address = QStringLiteral("localhost");
        for (const QHostAddress& a : QNetworkInterface::allAddresses())
            if (a.protocol() == QAbstractSocket::IPv4Protocol &&
                !a.isLoopback())
            {
                lan_address = a.toString();
                break;
            }
        session_address_ = QStringLiteral("%1:%2").arg(lan_address).arg(port);
    }
    else
    {
        session_address_ = QStringLiteral("%1:%2").arg(host).arg(port);
    }

    updateSessionUi(tr("Connecting to %1...").arg(session_address_));
    start_session_act_->setEnabled(false);
    leave_session_act_->setEnabled(true); // lets the user cancel a slow connect
    sync_client_->joinSession(host, port);
    return true;
}

/*****************************************************************************
 * @brief MainWindow leaveSession disconnects, and stops the server if this
 *        window is hosting (which ends the session for everyone)
 *****************************************************************************/
void MainWindow::leaveSession()
{
    sync_client_->leaveSession();
    onSessionLeft(); // safe to run twice; covers a connect that never finished
}

/*****************************************************************************
 * @brief MainWindow confirmLeaveSession warns the host before ending a
 *        session that other people are still connected to
 *****************************************************************************/
void MainWindow::confirmLeaveSession()
{
    if (sync_server_)
    {
        // The host is connected to its own server, so don't count it
        const int others = sync_server_->connectionCount() -
                           (sync_client_->inSession() ? 1 : 0);
        if (others > 0)
        {
            const auto answer = QMessageBox::question(
                this, tr("End Session"),
                tr("%n collaborator(s) still connected. Ending the session "
                   "will disconnect them.\n\nEnd the session anyway?",
                   "", others),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
            if (answer != QMessageBox::Yes)
                return;
        }
    }
    leaveSession();
}

/*****************************************************************************
 * @brief MainWindow onSessionJoined updates the UI; the host also shares its
 *        circuit and pushes its library, so collaborators who join start from
 *        both
 *****************************************************************************/
void MainWindow::onSessionJoined()
{
    if (sync_server_)
    {
        updateSessionUi(tr("Hosting at %1").arg(session_address_));
        circuit_sync_->shareCircuit();
        // Library work predating the session never reached the server (the
        // op queue drops while not in a session), so push the whole library
        // now: from here on the server tracks the entries and hands them to
        // joiners in their snapshot
        for (const SubcircuitDef& def : circuitview_->library().definitions())
            circuit_sync_->sendLibrarySet(def);
    }
    else
    {
        updateSessionUi(tr("Joined session at %1").arg(session_address_));
    }
}

/*****************************************************************************
 * @brief MainWindow onSessionLeft stops the server (if hosting) and resets
 *        the UI. Safe to call more than once.
 *****************************************************************************/
void MainWindow::onSessionLeft()
{
    circuit_sync_->reset();

    if (sync_server_)
    {
        sync_server_->deleteLater(); // disconnects the other collaborators
        sync_server_ = nullptr;
    }

    updateSessionUi(tr("Not in a session"));
}

/*****************************************************************************
 * @brief MainWindow onSessionError tells the user and ends the session
 * @param[in] message Error text from the socket
 *****************************************************************************/
void MainWindow::onSessionError(const QString& message)
{
    QMessageBox::warning(this, tr("Collaboration"),
                         tr("Connection to %1 lost or failed: %2")
                             .arg(session_address_, message));
    leaveSession();
}

/*****************************************************************************
 * @brief MainWindow updateSessionUi shows the session state
 * @param[in] status Text for the status bar
 *****************************************************************************/
void MainWindow::updateSessionUi(const QString& status)
{
    const bool active = sync_client_->inSession() || sync_server_;
    start_session_act_->setEnabled(!active);
    leave_session_act_->setEnabled(active);
    statusBar()->showMessage(status);
}
