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
#include "../collabdialog/collabdialog.h"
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
    QWidget *centralWidget = new QWidget;
    setCentralWidget(centralWidget);

    //QWidget *topFiller = new QWidget;
    //topFiller->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    circuitscene = new CircuitScene("main", this);   // parented so it is freed on exit
    circuitview = new CircuitView(circuitscene);

    createActions();   // before buildToolbar(), which uses openAct/saveAct/undoAct/redoAct
    buildToolbar();

    QVBoxLayout *layout = new QVBoxLayout;
    layout->setContentsMargins(5, 5, 5, 5);
    layout->addWidget(circuitview);
    centralWidget->setLayout(layout);

    createMenus();

    // Collaboration: every local edit goes through the undo stack (including
    // undo/redo itself), so its index changing means "the circuit changed".
    syncClient = new CircuitSyncClient(this);
    connect(syncClient, &CircuitSyncClient::sessionJoined, this, &MainWindow::onSessionJoined);
    connect(syncClient, &CircuitSyncClient::sessionLeft, this, &MainWindow::onSessionLeft);
    connect(syncClient, &CircuitSyncClient::sessionError, this, &MainWindow::onSessionError);
    connect(syncClient, &CircuitSyncClient::circuitReceived, this, &MainWindow::onCircuitReceived);

    broadcastTimer = new QTimer(this);
    broadcastTimer->setSingleShot(true);
    broadcastTimer->setInterval(100);
    connect(broadcastTimer, &QTimer::timeout, this, &MainWindow::broadcastCircuit);
    connect(circuitscene->undoStack(), &QUndoStack::indexChanged,
            this, &MainWindow::scheduleCircuitBroadcast);

    updateSessionUi(tr("Not in a session"));

    buildDemo();
    QTimer::singleShot(0, circuitview, &CircuitView::fitCircuit);

    setWindowTitle(tr("Menus"));
    setMinimumSize(160, 160);
    resize(480, 320);
}

/*****************************************************************************
 * @brief MainWindow contextMenuEvent shows an empty menu
 * @param[in] event The context menu event
 *****************************************************************************/
#ifndef QT_NO_CONTEXTMENU
void MainWindow::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);
    /*menu.addAction(cutAct);
    menu.addAction(copyAct);
    menu.addAction(pasteAct);*/
    menu.exec(event->globalPos());
}
#endif

/*****************************************************************************
 * @brief MainWindow newFile handler, currently a no-op
 *****************************************************************************/
void MainWindow::newFile()
{
    return;
}

/*****************************************************************************
 * @brief MainWindow open handler, loads a circuit from a JSON file
 * @details
 * Asks for a file, replaces the scene with its circuit, and resets the
 * switch/LED counters so new names don't collide with the loaded ones.
 *****************************************************************************/
void MainWindow::open()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Open Circuit"), {}, tr("Logic circuit (*.json)"));
    if (path.isEmpty()) return;   // cancelled

    if (!loadCircuit(*circuitscene, path.toStdString()))
    {
        QMessageBox::warning(this, tr("Open"), tr("Could not read %1").arg(path));
        return;
    }

    recountLabels();
    circuitview->fitCircuit();

    // Loading isn't an undoable edit, so share it explicitly
    scheduleCircuitBroadcast();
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
        this, tr("Save Circuit"), {}, tr("Logic circuit (*.json)"));
    if (path.isEmpty()) return;   // cancelled

    if (!saveCircuit(*circuitscene, path.toStdString()))
        QMessageBox::warning(this, tr("Save"), tr("Could not write %1").arg(path));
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
                         tr("&New"), this);
    newAct->setShortcuts(QKeySequence::New);
    newAct->setStatusTip(tr("Create a new file"));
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

    aboutAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::HelpAbout),
                           tr("&About"), this);
    aboutAct->setStatusTip(tr("Show the application's About box"));
    connect(aboutAct, &QAction::triggered, this, &MainWindow::about);

    startSessionAct = new QAction(tr("&Host or Join Session..."), this);
    startSessionAct->setStatusTip(tr("Work on this circuit together with others"));
    connect(startSessionAct, &QAction::triggered, this, &MainWindow::startSession);

    leaveSessionAct = new QAction(tr("&Leave Session"), this);
    leaveSessionAct->setStatusTip(tr("Stop sharing this circuit"));
    connect(leaveSessionAct, &QAction::triggered, this, &MainWindow::leaveSession);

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

    collabMenu = menuBar()->addMenu(tr("&Collaborate"));
    collabMenu->addAction(startSessionAct);
    collabMenu->addAction(leaveSessionAct);

    helpMenu = menuBar()->addMenu(tr("&Help"));
    helpMenu->addAction(aboutAct);
    helpMenu->addAction(aboutQtAct);
}

// Render a component's own paint() into a pixmap for the toolbar icon.
QIcon MainWindow::iconFor(QtComponent *c) const
{
    std::unique_ptr<QtComponent> owner(c);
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
    return QIcon(pm);
}

void MainWindow::buildToolbar()
{
    QToolBar *tb = addToolBar(QStringLiteral("Components"));
    tb->setMovable(false);
    tb->setIconSize(QSize(48, 32));
    tb->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);

    tb->addAction(openAct);
    tb->addAction(saveAct);
    tb->addAction(startSessionAct);
    tb->addSeparator();

    auto addTool = [&](const QString &text, std::function<QtComponent *()> make) {
        QAction *a = tb->addAction(iconFor(make()), text);
        a->setToolTip(QStringLiteral("Add %1").arg(text));
        connect(a, &QAction::triggered, this, [this, make] { place(make()); });
    };

    addTool(QStringLiteral("Input"), [this] {
        return new QtSwitch(std::string(1, 'A' + (inputCount % 26)));
    });
    addTool(QStringLiteral("Output"), [this] {
        return new QtLed("Q" + std::to_string(outputCount));
    });
    
    tb->addSeparator();
    addTool(QStringLiteral("NOT"), [] { return new QtGate(BasicComponents::NOT); });
    addTool(QStringLiteral("AND"), [] { return new QtGate(BasicComponents::AND); });
    addTool(QStringLiteral("OR"),  [] { return new QtGate(BasicComponents::OR);  });
    addTool(QStringLiteral("XOR"), [] { return new QtGate(BasicComponents::XOR); });
    addTool(QStringLiteral("NAND"), [] { return new QtGate(BasicComponents::NAND); });
    addTool(QStringLiteral("NOR"), [] { return new QtGate(BasicComponents::NOR); });
    tb->addSeparator();

    QAction *del = tb->addAction(QStringLiteral("Delete"));
    del->setShortcuts({QKeySequence::Delete, QKeySequence(Qt::Key_Backspace)});
    connect(del, &QAction::triggered, circuitscene, &CircuitScene::deleteSelected);

    QAction *clear = tb->addAction(QStringLiteral("Clear"));
    connect(clear, &QAction::triggered, this, [this] {
        circuitscene->clearCircuit();
        inputCount = outputCount = placeCount = 0;
    });

    QAction *fit = tb->addAction(QStringLiteral("Fit"));
    fit->setShortcut(QKeySequence(Qt::Key_F));
    connect(fit, &QAction::triggered, circuitview, &CircuitView::fitCircuit);

    auto *zin = new QAction(this);
    zin->setShortcut(QKeySequence::ZoomIn);
    zin->setShortcut(QKeySequence(Qt::Key_Equal));
    connect(zin, &QAction::triggered, circuitview, &CircuitView::zoomIn);

    auto *zout = new QAction(this);
    zout->setShortcut(QKeySequence::ZoomOut);
    zout->setShortcut(QKeySequence(Qt::Key_Minus));
    connect(zout, &QAction::triggered, circuitview, &CircuitView::zoomOut);

    addActions({zin, zout, undoAct, redoAct});
}


// Place a new component near the centre of the view, cascading so
// repeated clicks don't stack items exactly on top of each other.
void MainWindow::place(QtComponent *c)
{
    if (dynamic_cast<QtSwitch *>(c)) ++inputCount;
    if (dynamic_cast<QtLed *>(c))   ++outputCount;

    const QPointF centre = circuitview->mapToScene(circuitview->viewport()->rect().center());
    const QPointF offset(20 * (placeCount % 6), 20 * (placeCount % 6));
    ++placeCount;

    circuitscene->clearSelection();
    circuitscene->addComponent(c, centre - c->boundingRect().center() + offset);
    c->setSelected(true);
}


// A small starter circuit that uses every gate type.
void MainWindow::buildDemo()
{
    auto *a = new QtSwitch("A");
    auto *b = new QtSwitch("B");
    circuitscene->addComponent(a, {-20, 0});
    circuitscene->addComponent(b, {0, 100});
    inputCount = 2;

    struct Row { BasicComponents kind; std::string label; double y; };

    const Row rows[] = {
        {BasicComponents::XOR, "A ⊕ B", -180},
        {BasicComponents::NAND,  "¬(A ∧ B)", -80},
        {BasicComponents::AND, "A ∧ B",  20},
        {BasicComponents::OR,  "A ∨ B", 120},
        {BasicComponents::NOR, "¬(A ∨ B)", 220},
        {BasicComponents::NOT, "¬A", 320},
    };

    for (const Row &r : rows) {
        auto *g = new QtGate(r.kind);
        auto *led = new QtLed(r.label);
        circuitscene->addComponent(g, {200, r.y});
        circuitscene->addComponent(led, {360, r.y});

        circuitscene->connectPins(a->outputPin(0), g->inputPin(0));

        if (g->inputPins().size() > 1)
            circuitscene->connectPins(b->outputPin(0), g->inputPin(1));

        circuitscene->connectPins(g->outputPin(0), led->inputPin(0));
    }
    outputCount = 2;

    a->set(State::ON);            // drives A's net (set_state would not)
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

    if (dialog.sessionRole() == CollabDialog::SessionRole::Host)
    {
        syncServer = new CircuitSyncServer(dialog.port(), this);
        if (!syncServer->isListening())
        {
            QMessageBox::warning(this, tr("Host Session"),
                                 tr("Could not host on port %1: %2")
                                     .arg(dialog.port())
                                     .arg(syncServer->errorString()));
            delete syncServer;
            syncServer = nullptr;
            return;
        }

        // Show an address others on the network can type into "Join"
        QString lanAddress = QStringLiteral("localhost");
        for (const QHostAddress &a : QNetworkInterface::allAddresses())
            if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback())
            {
                lanAddress = a.toString();
                break;
            }
        sessionAddress = QStringLiteral("%1:%2").arg(lanAddress).arg(dialog.port());
    }
    else
    {
        sessionAddress = QStringLiteral("%1:%2").arg(dialog.hostAddress()).arg(dialog.port());
    }

    updateSessionUi(tr("Connecting to %1...").arg(sessionAddress));
    startSessionAct->setEnabled(false);
    leaveSessionAct->setEnabled(true);   // lets the user cancel a slow connect
    syncClient->joinSession(dialog.hostAddress(), dialog.port());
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
 * @brief MainWindow onSessionJoined updates the UI; the host also shares its
 *        circuit so collaborators who join start from it
 *****************************************************************************/
void MainWindow::onSessionJoined()
{
    if (syncServer)
    {
        updateSessionUi(tr("Hosting at %1").arg(sessionAddress));
        broadcastCircuit();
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
    broadcastTimer->stop();
    pendingRemoteCircuit.clear();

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
 * @brief MainWindow onCircuitReceived queues a circuit from another
 *        collaborator to replace the local one
 * @param[in] circuitJson Circuit in the save.cpp JSON format
 *****************************************************************************/
void MainWindow::onCircuitReceived(const QByteArray &circuitJson)
{
    pendingRemoteCircuit = circuitJson;   // only the newest one matters
    applyPendingRemoteCircuit();
}

/*****************************************************************************
 * @brief MainWindow applyPendingRemoteCircuit rebuilds the scene from the
 *        newest received circuit
 * @details
 * Rebuilding deletes every component, so it waits while a mouse button is
 * held: a component or wire being dragged would otherwise be deleted mid-drag.
 *****************************************************************************/
void MainWindow::applyPendingRemoteCircuit()
{
    if (pendingRemoteCircuit.isEmpty())
        return;

    if (QGuiApplication::mouseButtons() != Qt::NoButton)
    {
        QTimer::singleShot(50, this, &MainWindow::applyPendingRemoteCircuit);
        return;
    }

    const QByteArray circuitJson = std::exchange(pendingRemoteCircuit, {});

    // Loading wipes the undo stack, which fires indexChanged. Without the
    // flag that would send the circuit straight back to the session.
    applyingRemoteCircuit = true;
    broadcastTimer->stop();
    const bool ok = circuitFromJson(*circuitscene, circuitJson);
    applyingRemoteCircuit = false;

    if (!ok)
    {
        qWarning() << "Ignored an invalid circuit from the session";
        return;
    }

    recountLabels();
}

/*****************************************************************************
 * @brief MainWindow scheduleCircuitBroadcast (re)starts the send timer after
 *        a local edit
 *****************************************************************************/
void MainWindow::scheduleCircuitBroadcast()
{
    if (applyingRemoteCircuit || !syncClient->inSession())
        return;
    broadcastTimer->start();
}

/*****************************************************************************
 * @brief MainWindow broadcastCircuit sends the whole local circuit
 *****************************************************************************/
void MainWindow::broadcastCircuit()
{
    syncClient->sendCircuit(circuitToJson(*circuitscene));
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
