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
// File: mainwindow.cpp
#include <QtWidgets>

#include <QNetworkInterface>
#include <utility>

#include "mainwindow.h"
#include "../qtwrappers/qtcircuit/qtcircuit.h"
#include "../subcircuitlibrary.h"
#include "../circuitsync/circuitsync.h"
#include "../collabdialog/collabdialog.h"
#include "../recentprojects/recentprojects.h"
#include "../launchwindow/launchwindow.h"
#include "../../client.h"
#include "../../save.h"
#include "../../server.h"


/*****************************************************************************
 * @brief MainWindow constructor, initializes the window with the scene and
 *        view
 * @details
 * Creates the central widget, the CircuitScene and CircuitView, builds the
 * toolbar and menus, starts a demo circuit, and fits the view.
 *****************************************************************************/
MainWindow::MainWindow()
{
    QWidget* centralWidget = new QWidget;
    setCentralWidget(centralWidget);

    // QWidget *topFiller = new QWidget;
    // topFiller->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    circuitscene =
        new CircuitScene("main", this); // parented so it is freed on exit
    circuitview = new CircuitView(circuitscene);

    createActions();   
    buildToolbar();
    connect(circuitview, &CircuitView::subcircuitAdded, this,
            &MainWindow::refreshSubcircuits);
    refreshSubcircuits();

    QVBoxLayout* layout = new QVBoxLayout;
    layout->setContentsMargins(5, 5, 5, 5);
    layout->addWidget(circuitview);
    centralWidget->setLayout(layout);

    createLibraryDock();
    createPropertiesDock();
    createMenus();
    createStatusBar();

    // Collaboration: CircuitSync sends each edit of the scene as it happens
    // and applies the edits of the other collaborators
    syncClient = new CircuitSyncClient(this);
    connect(syncClient, &CircuitSyncClient::sessionJoined, this, &MainWindow::onSessionJoined);
    connect(syncClient, &CircuitSyncClient::sessionLeft, this, &MainWindow::onSessionLeft);
    connect(syncClient, &CircuitSyncClient::sessionError, this, &MainWindow::onSessionError);

    circuitSync = new CircuitSync(circuitscene, syncClient, this);
    connect(circuitSync, &CircuitSync::remoteEditsApplied, this, &MainWindow::recountLabels);

    // Presence: our cursor goes out, everyone else's is drawn on the canvas
    connect(circuitview, &CircuitView::cursorMoved, circuitSync, &CircuitSync::sendCursor);
    connect(circuitview, &CircuitView::cursorLeft, circuitSync, &CircuitSync::hideCursor);
    connect(circuitSync, &CircuitSync::remoteCursorMoved, circuitview, &CircuitView::setRemoteCursor);
    connect(circuitSync, &CircuitSync::remoteCursorHidden, circuitview, &CircuitView::removeRemoteCursor);
    connect(circuitSync, &CircuitSync::presenceCleared, circuitview, &CircuitView::clearRemoteCursors);
    connect(circuitSync, &CircuitSync::userIdAssigned, this, [this](quint16 user) {
        updateSessionUi(tr("%1 · You are User %2").arg(statusBar()->currentMessage()).arg(user));
    });

    updateSessionUi(tr("Not in a session"));

    QTimer::singleShot(0, circuitview, &CircuitView::fitCircuit);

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
    const bool inSession = leaveSessionAct->isEnabled();
    if (!circuitscene->components().isEmpty() || inSession)
    {
        QString text = tr("Close this project and start a new one? "
                          "Anything not saved will be lost.");
        if (inSession)
            text += tr("\n\nThis will also leave the collaboration session.");
        if (QMessageBox::question(this, tr("New Project"), text) != QMessageBox::Yes)
            return;
    }

    if (inSession)
        leaveSession();

    // Show the launcher before closing, so the app never has zero windows
    // (which would quit it)
    auto *launcher = new LaunchWindow;   // deletes itself on close
    launcher->show();
    close();   // MainWindow is deleted on close
}

/*****************************************************************************
 * @brief MainWindow open handler, loads a circuit from a JSON file
 *****************************************************************************/
void MainWindow::open()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Open Circuit"), QFileInfo(projectPath).absolutePath(),
        tr("Logic circuit (*.json)"));
    if (path.isEmpty()) return;   // cancelled

    if (!openProject(path))
        QMessageBox::warning(this, tr("Open"), tr("Could not read %1").arg(path));
}

/*****************************************************************************
 * @brief MainWindow openProject replaces the scene with a file's circuit
 * @details
 * Resets the switch/LED counters so new names don't collide with the loaded
 * ones. In a session, CircuitSync queues the loaded circuit for the others.
 *****************************************************************************/
bool MainWindow::openProject(const QString &path)
{
    if (!loadCircuit(*circuitscene, path.toStdString()))
        return false;

    recountLabels();
    circuitview->fitCircuit();
    setProjectPath(path);
    return true;
}

/*****************************************************************************
 * @brief MainWindow loadDemo replaces the scene with the starter circuit
 *****************************************************************************/
void MainWindow::loadDemo()
{
    circuitscene->clearCircuit();
    inputCount = outputCount = placeCount = 0;
    buildDemo();
    circuitview->fitCircuit();
    setProjectPath({});
}

/*****************************************************************************
 * @brief MainWindow setProjectPath tracks the open file and the title
 *****************************************************************************/
void MainWindow::setProjectPath(const QString &path)
{
    projectPath = path;
    const QString name = path.isEmpty() ? tr("Untitled")
                                        : QFileInfo(path).completeBaseName();
    setWindowTitle(tr("%1 - LogiSim").arg(name));
    setWindowFilePath(path);   // macOS proxy icon in the title bar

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
    inputCount = outputCount = placeCount = 0;
    for (QtComponent *c : circuitscene->components())
    {
        if (dynamic_cast<QtSwitch *>(c)) ++inputCount;
        if (dynamic_cast<QtLed *>(c))   ++outputCount;
    }
}

/*****************************************************************************
 * @brief MainWindow save handler, writes the circuit to a JSON file
 *****************************************************************************/
void MainWindow::save()
{
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Save Circuit"), projectPath, tr("Logic circuit (*.json)"));
    if (path.isEmpty()) return;   // cancelled

    if (!saveCircuit(*circuitscene, path.toStdString()))
    {
        QMessageBox::warning(this, tr("Save"), tr("Could not write %1").arg(path));
        return;
    }
    setProjectPath(path);
}

/*****************************************************************************
 * @brief MainWindow about handler, shows the application About box
 * @details
 * Shows the About box with a message about the menu example.
 *****************************************************************************/
void MainWindow::about()
{
    QMessageBox::about(this, tr("About Menu"),
                       tr("The <b>Menu</b> example shows how to create "
                          "menu-bar menus and context menus."));
}

/*****************************************************************************
 * @brief MainWindow aboutQt handler, currently a no-op
 *****************************************************************************/
void MainWindow::aboutQt()
{
    return;
}

void MainWindow::createActions()
{
    newAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::DocumentNew),
                         tr("&New Project..."), this);
    newAct->setShortcuts(QKeySequence::New);
    newAct->setStatusTip(tr("Close this project and return to the start screen"));
    connect(newAct, &QAction::triggered, this, &MainWindow::newFile);

    openAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::DocumentOpen),
                          tr("&Open..."), this);
    openAct->setShortcuts(QKeySequence::Open);
    openAct->setStatusTip(tr("Open an existing file"));
    connect(openAct, &QAction::triggered, this, &MainWindow::open);

    saveAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::DocumentSave),
                          tr("&Save"), this);
    saveAct->setShortcuts(QKeySequence::Save);
    saveAct->setStatusTip(tr("Save the document to disk"));
    connect(saveAct, &QAction::triggered, this, &MainWindow::save);

    exitAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::ApplicationExit),
                          tr("E&xit"), this);
    exitAct->setShortcuts(QKeySequence::Quit);
    exitAct->setStatusTip(tr("Exit the application"));
    connect(exitAct, &QAction::triggered, this, &QWidget::close);

    undoAct = circuitscene->undoStack()->createUndoAction(this, tr("&Undo"));
    undoAct->setShortcuts(QKeySequence::Undo);
    undoAct->setStatusTip(tr("Undo the last operation"));

    redoAct = circuitscene->undoStack()->createRedoAction(this, tr("&Redo"));
    redoAct->setShortcuts(QKeySequence::Redo);
    redoAct->setStatusTip(tr("Redo the last operation"));

    selectAllAct = new QAction(tr("Select &All"), this);
    selectAllAct->setShortcuts(QKeySequence::SelectAll);
    selectAllAct->setStatusTip(tr("Select every component and wire"));
    connect(selectAllAct, &QAction::triggered, circuitscene,
            &CircuitScene::selectAllItems);

    cutAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::EditCut),
                         tr("Cu&t"), this);
    cutAct->setShortcuts(QKeySequence::Cut);
    cutAct->setStatusTip(tr("Cut the selected components to the clipboard"));
    connect(cutAct, &QAction::triggered, circuitscene, &CircuitScene::cutSelection);

    copyAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::EditCopy),
                          tr("&Copy"), this);
    copyAct->setShortcuts(QKeySequence::Copy);
    copyAct->setStatusTip(tr("Copy the selected components to the clipboard"));
    connect(copyAct, &QAction::triggered, circuitscene, &CircuitScene::copySelection);

    pasteAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::EditPaste),
                           tr("&Paste"), this);
    pasteAct->setShortcuts(QKeySequence::Paste);
    pasteAct->setStatusTip(tr("Paste components from the clipboard"));
    connect(pasteAct, &QAction::triggered, circuitscene, &CircuitScene::paste);

    // Cut/Copy need a selected component, Paste needs copied components
    auto updateClipboardActions = [this] {
        bool anyComp = false;
        for (QGraphicsItem *it : circuitscene->selectedItems())
            if (qgraphicsitem_cast<QtComponent *>(it)) { anyComp = true; break; }
        cutAct->setEnabled(anyComp);
        copyAct->setEnabled(anyComp);
        pasteAct->setEnabled(CircuitScene::canPaste());
    };
    connect(circuitscene, &QGraphicsScene::selectionChanged, this, updateClipboardActions);
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, updateClipboardActions);
    updateClipboardActions();

    // ----- Simulator --------------------------------------------------------
    autoRunAct = new QAction(tr("&AutoRun"), this);
    autoRunAct->setCheckable(true);
    autoRunAct->setChecked(circuitscene->autoRun());
    autoRunAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_E));
    autoRunAct->setStatusTip(tr("Simulate after every change. Turn off to "
                                "run or step the simulation by hand"));
    connect(autoRunAct, &QAction::toggled, this, [this](bool on) {
        circuitscene->setAutoRun(on);
        updateActions();
    });

    runAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::MediaPlaybackStart),
                         tr("&Run Simulation"), this);
    runAct->setShortcut(QKeySequence(Qt::Key_F5));
    runAct->setStatusTip(tr("Run until the circuit settles"));
    connect(runAct, &QAction::triggered, this,
            [this] { circuitscene->simulate(); });

    stepAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::MediaSkipForward),
                          tr("&Step Simulation"), this);
    stepAct->setShortcut(QKeySequence(Qt::Key_F10));
    stepAct->setStatusTip(tr("Run one simulation pass"));
    connect(stepAct, &QAction::triggered, this,
            [this] { circuitscene->stepSimulation(); });

    resetSimAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::ViewRefresh),
                              tr("R&eset Simulation"), this);
    resetSimAct->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_R));
    resetSimAct->setStatusTip(tr("Set every signal back to unknown (U); "
                                 "switches keep their positions"));
    connect(resetSimAct, &QAction::triggered,
            circuitscene, &CircuitScene::resetSimulation);

    updateActions();

    aboutAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::HelpAbout),
                           tr("&About"), this);
    aboutAct->setStatusTip(tr("Show the application's About box"));
    connect(aboutAct, &QAction::triggered, this, &MainWindow::about);

    startSessionAct = new QAction(tr("&Host or Join Session..."), this);
    startSessionAct->setStatusTip(tr("Work on this circuit together with others"));
    connect(startSessionAct, &QAction::triggered, this, &MainWindow::startSession);

    leaveSessionAct = new QAction(tr("&Leave Session"), this);
    leaveSessionAct->setStatusTip(tr("Stop sharing this circuit"));
    connect(leaveSessionAct, &QAction::triggered, this, &MainWindow::confirmLeaveSession);

    aboutQtAct = new QAction(tr("About &Qt"), this);
    aboutQtAct->setStatusTip(tr("Show the Qt library's About box"));
    connect(aboutQtAct, &QAction::triggered, qApp, &QApplication::aboutQt);
    connect(aboutQtAct, &QAction::triggered, this, &MainWindow::aboutQt);
    
}

void MainWindow::createMenus()
{
    fileMenu = menuBar()->addMenu(tr("&File"));
    fileMenu->addAction(newAct);
    fileMenu->addAction(openAct);
    fileMenu->addAction(saveAct);
    fileMenu->addSeparator();
    fileMenu->addAction(exitAct);

    editMenu = menuBar()->addMenu(tr("&Edit"));
    editMenu->addAction(undoAct);
    editMenu->addAction(redoAct);
    editMenu->addSeparator();
    editMenu->addAction(cutAct);
    editMenu->addAction(copyAct);
    editMenu->addAction(pasteAct);
    editMenu->addSeparator();
    editMenu->addAction(selectAllAct);

    collabMenu = menuBar()->addMenu(tr("&Collaborate"));
    collabMenu->addAction(startSessionAct);
    collabMenu->addAction(leaveSessionAct);

    viewMenu = menuBar()->addMenu(tr("&View"));
    viewMenu->addAction(libraryDock->toggleViewAction());
    viewMenu->addAction(propertiesDock->toggleViewAction());

    simMenu = menuBar()->addMenu(tr("&Simulator"));
    simMenu->addAction(autoRunAct);
    simMenu->addSeparator();
    simMenu->addAction(runAct);
    simMenu->addAction(stepAct);
    simMenu->addSeparator();
    simMenu->addAction(resetSimAct);

    helpMenu = menuBar()->addMenu(tr("&Help"));
    helpMenu->addAction(aboutAct);
    helpMenu->addAction(aboutQtAct);
}

/*****************************************************************************
 * @brief MainWindow createLibraryDock puts the component library in a dock
 *        on the left
 * @details
 * Double-click (or Enter) adds a component in the middle of the view;
 * dragging one onto the canvas drops it under the cursor.
 *****************************************************************************/
void MainWindow::createLibraryDock()
{
    componentLibrary = new ComponentLibrary(
        [this](BasicComponents kind) { return iconFor(kind); });

    libraryDock = new QDockWidget(tr("Components"), this);
    libraryDock->setObjectName(QStringLiteral("ComponentsDock"));
    libraryDock->setAllowedAreas(Qt::LeftDockWidgetArea
                                 | Qt::RightDockWidgetArea);
    libraryDock->setWidget(componentLibrary);
    libraryDock->setMinimumWidth(200);
    addDockWidget(Qt::LeftDockWidgetArea, libraryDock);

    QAction *toggle = libraryDock->toggleViewAction();
    toggle->setShortcut(QKeySequence(Qt::ALT | Qt::Key_L));
    toggle->setStatusTip(tr("Show or hide the component library"));

    connect(componentLibrary, &ComponentLibrary::placeRequested, this,
            [this](BasicComponents kind) { place(makeNew(kind)); });
    connect(circuitview, &CircuitView::componentDropped, this,
            [this](BasicComponents kind, const QPointF &pos) {
                placeAt(makeNew(kind), pos);
            });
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
    propertiesPanel = new PropertiesPanel(circuitscene);

    propertiesDock = new QDockWidget(tr("Properties"), this);
    propertiesDock->setObjectName(QStringLiteral("PropertiesDock"));
    propertiesDock->setAllowedAreas(Qt::LeftDockWidgetArea
                                    | Qt::RightDockWidgetArea);
    propertiesDock->setWidget(propertiesPanel);
    propertiesDock->setMinimumWidth(220);
    addDockWidget(Qt::LeftDockWidgetArea, propertiesDock);

    splitDockWidget(libraryDock, propertiesDock, Qt::Vertical);
    resizeDocks({libraryDock, propertiesDock}, {380, 240}, Qt::Vertical);
    
    QAction *toggle = propertiesDock->toggleViewAction();
    toggle->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Return));
    toggle->setStatusTip(tr("Show or hide the properties panel"));

    connect(circuitview, &CircuitView::propertiesRequested,
            this, &MainWindow::showProperties);
}

/*****************************************************************************
 * @brief MainWindow showProperties selects a component and opens the
 *        properties panel on it, with the label ready to edit
 * @param[in] c Component
 *****************************************************************************/
void MainWindow::showProperties(QtComponent *c)
{
    if (!c)
        return;
    circuitscene->clearSelection();
    c->setSelected(true);
    propertiesDock->show();
    propertiesDock->raise();
    propertiesPanel->focusLabel();
}

/*****************************************************************************
 * @brief MainWindow createStatusBar shows the simulation time and state
 * @details
 * Creating the status bar also makes the actions' status tips visible.
 *****************************************************************************/
void MainWindow::createStatusBar()
{
    simStatusLabel = new QLabel;
    statusBar()->addPermanentWidget(simStatusLabel);
    connect(circuitscene, &CircuitScene::simulationChanged,
            this, &MainWindow::updateSimStatus);
    updateSimStatus();
}

/*****************************************************************************
 * @brief MainWindow updateSimStatus shows the scene's time and state
 *****************************************************************************/
void MainWindow::updateSimStatus()
{
    QString state;
    switch (circuitscene->simStatus())
    {
        case CircuitScene::SimStatus::Settled:
            state = tr("Stable");
            break;
        case CircuitScene::SimStatus::Pending:
            state = tr("Changes pending: Step (F10) or Run (F5)");
            break;
        case CircuitScene::SimStatus::Unstable:
            state = tr("Did not settle: oscillating?");
            break;
    }
    simStatusLabel->setText(tr("%1  |  Time %2  |  %3")
        .arg(circuitscene->autoRun() ? tr("AutoRun") : tr("Manual"))
        .arg(circuitscene->time())
        .arg(state));
}

/*****************************************************************************
 * @brief MainWindow updateActions enables actions that can do something
 * @details
 * Cut/Copy need a selected component, Paste a circuit on the clipboard,
 * and Run is only needed with AutoRun off.
 *****************************************************************************/
void MainWindow::updateActions()
{
    runAct->setEnabled(!circuitscene->autoRun());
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

void MainWindow::addTool(QToolBar* tb, const QString& text, BasicComponents kind)
{
    QAction* a = tb->addAction(iconFor(kind), text);
    a->setToolTip(QStringLiteral("Add %1").arg(text));
    a->setData(static_cast<int>(kind));
    connect(a, &QAction::triggered, this, &MainWindow::onComponentToolTriggered);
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

    tb->addAction(openAct);
    tb->addAction(saveAct);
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
    connect(del, &QAction::triggered, circuitscene,
            &CircuitScene::deleteSelected);

    QAction* clear = tb->addAction(QStringLiteral("Clear"));
    connect(clear, &QAction::triggered, this, [this] {
        circuitscene->clearCircuit();
        inputCount = outputCount = placeCount = 0;
    });

    QAction* fit = tb->addAction(QStringLiteral("Fit"));
    fit->setShortcut(QKeySequence(Qt::Key_F));
    connect(fit, &QAction::triggered, circuitview, &CircuitView::fitCircuit);

    tb->addAction(selectAllAct);

    auto* zin = new QAction(this);
    zin->setShortcut(QKeySequence::ZoomIn);
    zin->setShortcut(QKeySequence(Qt::Key_Equal));
    connect(zin, &QAction::triggered, circuitview, &CircuitView::zoomIn);

    auto* zout = new QAction(this);
    zout->setShortcut(QKeySequence::ZoomOut);
    zout->setShortcut(QKeySequence(Qt::Key_Minus));
    connect(zout, &QAction::triggered, circuitview, &CircuitView::zoomOut);

    addActions({zin, zout, undoAct, redoAct});

    QToolBar* subTB = addToolBar(QStringLiteral("Subcircuits"));
    subTB->setMovable(false);
    subcircuitCombo = new QComboBox(subTB);
    subcircuitCombo->setObjectName(QStringLiteral("subcircuitCombo"));
    subcircuitCombo->setMinimumWidth(120);
    subTB->addWidget(subcircuitCombo);

    QAction* placeSub = subTB->addAction(QStringLiteral("Place"));
    placeSub->setObjectName(QStringLiteral("placeSubcircuit"));
    placeSub->setToolTip(QStringLiteral("Place the selected subcircuit"));
    connect(placeSub, &QAction::triggered, this, &MainWindow::placeSubcircuit);
    connect(subcircuitCombo, &QComboBox::textActivated, this,
            &MainWindow::placeSubcircuit);
}

/*****************************************************************************
 * @brief Refills the subcircuit combo from the view's library
 *****************************************************************************/
void MainWindow::refreshSubcircuits(const QString& preferred)
{
    if (!subcircuitCombo)
        return;
    subcircuitCombo->clear();
    for (const SubcircuitDef& def : circuitview->library().definitions())
        subcircuitCombo->addItem(QString::fromStdString(def.name));
    if (!preferred.isEmpty())
    {
        const int index = subcircuitCombo->findText(preferred);
        if (index >= 0)
            subcircuitCombo->setCurrentIndex(index);
    }
}

/*****************************************************************************
 * @brief Places a fresh instance of the selected library definition
 * @details Goes through place()/addComponent() so each placement is undoable.
 *****************************************************************************/
void MainWindow::placeSubcircuit()
{
    if (!subcircuitCombo || subcircuitCombo->currentIndex() < 0)
        return;
    const SubcircuitDef* def = circuitview->library().get(
        subcircuitCombo->currentText().toStdString());
    if (!def)
        return;
    place(new QtCircuit(*def));
}

// Make a new component of a kind, named the way the toolbar names them.
QtComponent *MainWindow::makeNew(BasicComponents kind) const
{
    switch (kind)
    {
        case BasicComponents::SWITCH:
            return new QtSwitch(std::string(1, 'A' + (inputCount % 26)));
        case BasicComponents::LED:
            return new QtLed("Q" + std::to_string(outputCount));
        default:
            return new QtGate(kind);
    }
}

// Place a new component near the centre of the view, cascading so
// repeated clicks don't stack items exactly on top of each other.
void MainWindow::place(QtComponent* c)
{
    const QPointF centre =
        circuitview->mapToScene(circuitview->viewport()->rect().center());
    const QPointF offset(20 * (placeCount % 6), 20 * (placeCount % 6));
    ++placeCount;
    placeAt(c, centre + offset);
}

// Place a new component centred on scenePos (snapped to the grid by
// QtComponent) and select it.
void MainWindow::placeAt(QtComponent *c, const QPointF &scenePos)
{
    if (dynamic_cast<QtSwitch *>(c)) ++inputCount;
    if (dynamic_cast<QtLed *>(c))   ++outputCount;

    circuitscene->clearSelection();
    circuitscene->addComponent(c, scenePos - c->boundingRect().center());
    c->setSelected(true);
}

// A small starter circuit that uses every gate type.
void MainWindow::buildDemo()
{
    auto* a = new QtSwitch("A");
    auto* b = new QtSwitch("B");
    circuitscene->addComponent(a, {-20, 0});
    circuitscene->addComponent(b, {0, 100});
    inputCount = 2;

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
        circuitscene->addComponent(g, {200, r.y});
        circuitscene->addComponent(led, {360, r.y});

        circuitscene->connectPins(a->outputPin(0), g->inputPin(0));

        if (g->inputPins().size() > 1)
            circuitscene->connectPins(b->outputPin(0), g->inputPin(1));

        circuitscene->connectPins(g->outputPin(0), led->inputPin(0));
    }
    outputCount = 2;

    a->set(State::ON); // drives A's net (set_state would not)
    circuitscene->simulate();
}


// ===========================================================================
// Collaboration
// ===========================================================================

/*****************************************************************************
 * @brief MainWindow startSession shows the collaboration window and hosts or
 *        joins
 * @details
 * The host runs a CircuitSyncServer and joins it like everyone else, so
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
bool MainWindow::beginSession(CollabDialog::SessionRole role, const QString &host,
                              quint16 port)
{
    if (role == CollabDialog::SessionRole::Host)
    {
        syncServer = new CircuitSyncServer(port, this);
        if (!syncServer->isListening())
        {
            QMessageBox::warning(this, tr("Host Session"),
                                 tr("Could not host on port %1: %2")
                                     .arg(port)
                                     .arg(syncServer->errorString()));
            delete syncServer;
            syncServer = nullptr;
            return false;
        }

        // Show an address others on the network can type into "Join"
        QString lanAddress = QStringLiteral("localhost");
        for (const QHostAddress &a : QNetworkInterface::allAddresses())
            if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback())
            {
                lanAddress = a.toString();
                break;
            }
        sessionAddress = QStringLiteral("%1:%2").arg(lanAddress).arg(port);
    }
    else
    {
        sessionAddress = QStringLiteral("%1:%2").arg(host).arg(port);
    }

    updateSessionUi(tr("Connecting to %1...").arg(sessionAddress));
    startSessionAct->setEnabled(false);
    leaveSessionAct->setEnabled(true);   // lets the user cancel a slow connect
    syncClient->joinSession(host, port);
    return true;
}

/*****************************************************************************
 * @brief MainWindow leaveSession disconnects, and stops the server if this
 *        window is hosting (which ends the session for everyone)
 *****************************************************************************/
void MainWindow::leaveSession()
{
    syncClient->leaveSession();
    onSessionLeft();   // safe to run twice; covers a connect that never finished
}

/*****************************************************************************
 * @brief MainWindow confirmLeaveSession warns the host before ending a
 *        session that other people are still connected to
 *****************************************************************************/
void MainWindow::confirmLeaveSession()
{
    if (syncServer)
    {
        // The host is connected to its own server, so don't count it
        const int others = syncServer->connectionCount() - (syncClient->inSession() ? 1 : 0);
        if (others > 0)
        {
            const auto answer = QMessageBox::question(
                this, tr("End Session"),
                tr("%n collaborator(s) still connected. Ending the session "
                   "will disconnect them.\n\nEnd the session anyway?", "", others),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
            if (answer != QMessageBox::Yes)
                return;
        }
    }
    leaveSession();
}

/*****************************************************************************
 * @brief MainWindow onSessionJoined updates the UI; the host also shares its
 *        circuit so collaborators who join start from it
 *****************************************************************************/
void MainWindow::onSessionJoined()
{
    if (syncServer)
    {
        updateSessionUi(tr("Hosting at %1").arg(sessionAddress));
        circuitSync->shareCircuit();
    }
    else
    {
        updateSessionUi(tr("Joined session at %1").arg(sessionAddress));
    }
}

/*****************************************************************************
 * @brief MainWindow onSessionLeft stops the server (if hosting) and resets
 *        the UI. Safe to call more than once.
 *****************************************************************************/
void MainWindow::onSessionLeft()
{
    circuitSync->reset();

    if (syncServer)
    {
        syncServer->deleteLater();   // disconnects the other collaborators
        syncServer = nullptr;
    }

    updateSessionUi(tr("Not in a session"));
}

/*****************************************************************************
 * @brief MainWindow onSessionError tells the user and ends the session
 * @param[in] message Error text from the socket
 *****************************************************************************/
void MainWindow::onSessionError(const QString &message)
{
    QMessageBox::warning(this, tr("Collaboration"),
                         tr("Connection to %1 lost or failed: %2").arg(sessionAddress, message));
    leaveSession();
}

/*****************************************************************************
 * @brief MainWindow updateSessionUi shows the session state
 * @param[in] status Text for the status bar
 *****************************************************************************/
void MainWindow::updateSessionUi(const QString &status)
{
    const bool active = syncClient->inSession() || syncServer;
    startSessionAct->setEnabled(!active);
    leaveSessionAct->setEnabled(active);
    statusBar()->showMessage(status);
}
