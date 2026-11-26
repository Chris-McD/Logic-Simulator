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
#include "mainwindow.h"
#include <QtWidgets>
#include "../subcircuitlibrary.h"
#include "../qtwrappers/qtcircuit/qtcircuit.h"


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

    buildToolbar();
    connect(circuitview, &CircuitView::subcircuitAdded, this,
            &MainWindow::refreshSubcircuits);
    refreshSubcircuits();

    QVBoxLayout* layout = new QVBoxLayout;
    layout->setContentsMargins(5, 5, 5, 5);
    layout->addWidget(circuitview);
    centralWidget->setLayout(layout);

    createActions();
    createMenus();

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
 * @brief MainWindow newFile handler, currently a no-op
 *****************************************************************************/
void MainWindow::newFile()
{
    return;
}

/*****************************************************************************
 * @brief MainWindow open handler, currently a no-op
 *****************************************************************************/
void MainWindow::open()
{
    return;
}

/*****************************************************************************
 * @brief MainWindow save handler, currently a no-op
 *****************************************************************************/
void MainWindow::save()
{
    return;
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

    selectAllAct = new QAction(tr("Select &All"), this);
    selectAllAct->setShortcuts(QKeySequence::SelectAll);
    selectAllAct->setStatusTip(tr("Select every component and wire"));
    connect(selectAllAct, &QAction::triggered, circuitscene,
            &CircuitScene::selectAllItems);

    aboutAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::HelpAbout),
                           tr("&About"), this);
    aboutAct->setStatusTip(tr("Show the application's About box"));
    connect(aboutAct, &QAction::triggered, this, &MainWindow::about);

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
    editMenu->addAction(selectAllAct);

    helpMenu = menuBar()->addMenu(tr("&Help"));
    helpMenu->addAction(aboutAct);
    helpMenu->addAction(aboutQtAct);
}

// Render a component's own paint() into a pixmap for the toolbar icon.
QIcon MainWindow::iconFor(QtComponent* c) const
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
    QToolBar* tb = addToolBar(QStringLiteral("Components"));
    tb->setMovable(false);
    tb->setIconSize(QSize(48, 32));
    tb->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);

    auto addTool = [&](const QString& text,
                       const std::function<QtComponent*()>& make) {
        QAction* a = tb->addAction(iconFor(make()), text);
        a->setToolTip(QStringLiteral("Add %1").arg(text));
        connect(a, &QAction::triggered, this, [this, make] { place(make()); });
    };

    addTool(QStringLiteral("Input"), [this] {
        return new QtSwitch(std::string(1, 'A' + (inputCount % 26)));
    });
    addTool(QStringLiteral("Output"),
            [this] { return new QtLed("Q" + std::to_string(outputCount)); });

    tb->addSeparator();
    addTool(QStringLiteral("NOT"),
            [] { return new QtGate(BasicComponents::NOT); });
    addTool(QStringLiteral("AND"),
            [] { return new QtGate(BasicComponents::AND); });
    addTool(QStringLiteral("OR"),
            [] { return new QtGate(BasicComponents::OR); });
    addTool(QStringLiteral("XOR"),
            [] { return new QtGate(BasicComponents::XOR); });
    addTool(QStringLiteral("NAND"),
            [] { return new QtGate(BasicComponents::NAND); });
    addTool(QStringLiteral("NOR"),
            [] { return new QtGate(BasicComponents::NOR); });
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
    connect(placeSub, &QAction::triggered, this,
            &MainWindow::placeSubcircuit);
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


// Place a new component near the centre of the view, cascading so
// repeated clicks don't stack items exactly on top of each other.
void MainWindow::place(QtComponent* c)
{
    if (dynamic_cast<QtSwitch*>(c))
        ++inputCount;
    if (dynamic_cast<QtLed*>(c))
        ++outputCount;

    const QPointF centre =
        circuitview->mapToScene(circuitview->viewport()->rect().center());
    const QPointF offset(20 * (placeCount % 6), 20 * (placeCount % 6));
    ++placeCount;

    circuitscene->clearSelection();
    circuitscene->addComponent(c, centre - c->boundingRect().center() + offset);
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
