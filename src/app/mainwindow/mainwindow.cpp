// File: mainwindow.cpp
#include <QtWidgets>

#include "mainwindow.h"

MainWindow::MainWindow()
{
    QWidget *centralWidget = new QWidget;
    setCentralWidget(centralWidget);

    //QWidget *topFiller = new QWidget;
    //topFiller->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);


    circuitscene = new CircuitScene("main");
    circuitview = new CircuitView(circuitscene);
    infoLabel = new QLabel(tr("<i>Choose a menu option, or right-click to "
                              "invoke a context menu</i>"));
    infoLabel->setFrameStyle(QFrame::StyledPanel | QFrame::Sunken);
    infoLabel->setAlignment(Qt::AlignCenter);

    QWidget *bottomFiller = new QWidget;
    bottomFiller->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    QVBoxLayout *layout = new QVBoxLayout;
    layout->setContentsMargins(5, 5, 5, 5);
    //layout->addWidget(topFiller);
    layout->addWidget(circuitview);
    //layout->addWidget(bottomFiller);
    centralWidget->setLayout(layout);

    // Debug log first, so the demo circuit's edits show up in it.
    debugConsole = new DebugConsole(circuitscene);
    debugDock = new QDockWidget(tr("Debug log"), this);
    debugDock->setObjectName(QStringLiteral("debugDock"));
    debugDock->setWidget(debugConsole);
    addDockWidget(Qt::BottomDockWidgetArea, debugDock);
    resizeDocks({debugDock}, {220}, Qt::Vertical);

    createActions();
    createMenus();
    buildToolbar();
    buildDemo();

    QString message = tr("A context menu is available by right-clicking");
    statusBar()->showMessage(message);

    setWindowTitle(tr("Logic Simulator"));
    setMinimumSize(160, 160);
    resize(480, 320);
}

#ifndef QT_NO_CONTEXTMENU
void MainWindow::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);
    menu.addAction(cutAct);
    menu.addAction(copyAct);
    menu.addAction(pasteAct);
    menu.exec(event->globalPos());
}
#endif

void MainWindow::newFile()
{
    circuitscene->clearCircuit();
    inputCount = outputCount = placeCount = 0;
    currentFile.clear();
    setWindowTitle(tr("Logic Simulator"));
}

void MainWindow::open()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Open circuit"), currentFile, tr("Circuit JSON (*.json);;All files (*)"));
    if (path.isEmpty())
        return;

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("Open circuit"),
                             tr("Can't read %1:\n%2").arg(path, f.errorString()));
        return;
    }
    QJsonParseError perr;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &perr);
    QString err;
    if (!doc.isObject())
        err = perr.error != QJsonParseError::NoError ? perr.errorString()
                                                     : tr("top level is not a JSON object");
    else if (!circuitscene->fromJson(doc.object(), &err))
        err = err.isEmpty() ? tr("invalid circuit") : err;
    if (!err.isEmpty()) {
        QMessageBox::warning(this, tr("Open circuit"),
                             tr("%1 isn't a valid circuit:\n%2").arg(path, err));
        return;
    }

    // Keep new switch/LED names from colliding with the loaded ones.
    inputCount = outputCount = placeCount = 0;
    for (const QJsonValue &v : circuitscene->toJson().value("components").toArray()) {
        const QString kind = v.toObject().value("kind").toString();
        if (kind == QLatin1String("SWITCH")) ++inputCount;
        if (kind == QLatin1String("LED"))    ++outputCount;
    }
    currentFile = path;
    setWindowTitle(tr("Logic Simulator - %1").arg(QFileInfo(path).fileName()));
    circuitview->fitCircuit();
    statusBar()->showMessage(tr("Opened %1").arg(path), 5000);
}

void MainWindow::save()
{
    if (currentFile.isEmpty())
        saveAs();
    else
        writeFile(currentFile);
}

bool MainWindow::saveAs()
{
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Save circuit"),
        currentFile.isEmpty() ? QStringLiteral("circuit.json") : currentFile,
        tr("Circuit JSON (*.json)"));
    if (path.isEmpty())
        return false;
    if (!writeFile(path))
        return false;
    currentFile = path;
    setWindowTitle(tr("Logic Simulator - %1").arg(QFileInfo(path).fileName()));
    return true;
}

// QSaveFile writes to a temp file and renames it, so a failed save
// never leaves a half-written circuit behind.
bool MainWindow::writeFile(const QString &path)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)
        || f.write(QJsonDocument(circuitscene->toJson()).toJson(QJsonDocument::Indented)) < 0
        || !f.commit()) {
        QMessageBox::warning(this, tr("Save circuit"),
                             tr("Can't write %1:\n%2").arg(path, f.errorString()));
        return false;
    }
    statusBar()->showMessage(tr("Saved %1").arg(path), 5000);
    return true;
}

void MainWindow::print()
{
    infoLabel->setText(tr("Invoked <b>File|Print</b>"));
}

void MainWindow::undo()
{
    infoLabel->setText(tr("Invoked <b>Edit|Undo</b>"));
}

void MainWindow::redo()
{
    infoLabel->setText(tr("Invoked <b>Edit|Redo</b>"));
}

void MainWindow::cut()
{
    infoLabel->setText(tr("Invoked <b>Edit|Cut</b>"));
}

void MainWindow::copy()
{
    infoLabel->setText(tr("Invoked <b>Edit|Copy</b>"));
}

void MainWindow::paste()
{
    infoLabel->setText(tr("Invoked <b>Edit|Paste</b>"));
}

void MainWindow::bold()
{
    infoLabel->setText(tr("Invoked <b>Edit|Format|Bold</b>"));
}

void MainWindow::italic()
{
    infoLabel->setText(tr("Invoked <b>Edit|Format|Italic</b>"));
}

void MainWindow::leftAlign()
{
    infoLabel->setText(tr("Invoked <b>Edit|Format|Left Align</b>"));
}

void MainWindow::rightAlign()
{
    infoLabel->setText(tr("Invoked <b>Edit|Format|Right Align</b>"));
}

void MainWindow::justify()
{
    infoLabel->setText(tr("Invoked <b>Edit|Format|Justify</b>"));
}

void MainWindow::center()
{
    infoLabel->setText(tr("Invoked <b>Edit|Format|Center</b>"));
}

void MainWindow::setLineSpacing()
{
    infoLabel->setText(tr("Invoked <b>Edit|Format|Set Line Spacing</b>"));
}

void MainWindow::setParagraphSpacing()
{
    infoLabel->setText(tr("Invoked <b>Edit|Format|Set Paragraph Spacing</b>"));
}

void MainWindow::about()
{
    infoLabel->setText(tr("Invoked <b>Help|About</b>"));
    QMessageBox::about(this, tr("About Menu"),
            tr("The <b>Menu</b> example shows how to create "
               "menu-bar menus and context menus."));
}

void MainWindow::aboutQt()
{
    infoLabel->setText(tr("Invoked <b>Help|About Qt</b>"));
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

    saveAsAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::DocumentSaveAs),
                            tr("Save &As..."), this);
    saveAsAct->setShortcuts(QKeySequence::SaveAs);
    saveAsAct->setStatusTip(tr("Save the circuit to a new JSON file"));
    connect(saveAsAct, &QAction::triggered, this, &MainWindow::saveAs);

    printAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::DocumentPrint),
                           tr("&Print..."), this);
    printAct->setShortcuts(QKeySequence::Print);
    printAct->setStatusTip(tr("Print the document"));
    connect(printAct, &QAction::triggered, this, &MainWindow::print);

    exitAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::ApplicationExit),
                          tr("E&xit"), this);
    exitAct->setShortcuts(QKeySequence::Quit);
    exitAct->setStatusTip(tr("Exit the application"));
    connect(exitAct, &QAction::triggered, this, &QWidget::close);

    undoAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::EditUndo),
                          tr("&Undo"), this);
    undoAct->setShortcuts(QKeySequence::Undo);
    undoAct->setStatusTip(tr("Undo the last operation"));
    connect(undoAct, &QAction::triggered, this, &MainWindow::undo);

    redoAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::EditRedo),
                          tr("&Redo"), this);
    redoAct->setShortcuts(QKeySequence::Redo);
    redoAct->setStatusTip(tr("Redo the last operation"));
    connect(redoAct, &QAction::triggered, this, &MainWindow::redo);

    cutAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::EditCut),
                         tr("Cu&t"), this);
    cutAct->setShortcuts(QKeySequence::Cut);
    cutAct->setStatusTip(tr("Cut the current selection's contents to the "
                            "clipboard"));
    connect(cutAct, &QAction::triggered, this, &MainWindow::cut);

    copyAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::EditCopy),
                          tr("&Copy"), this);
    copyAct->setShortcuts(QKeySequence::Copy);
    copyAct->setStatusTip(tr("Copy the current selection's contents to the "
                             "clipboard"));
    connect(copyAct, &QAction::triggered, this, &MainWindow::copy);

    pasteAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::EditPaste),
                           tr("&Paste"), this);
    pasteAct->setShortcuts(QKeySequence::Paste);
    pasteAct->setStatusTip(tr("Paste the clipboard's contents into the current "
                              "selection"));
    connect(pasteAct, &QAction::triggered, this, &MainWindow::paste);

    boldAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::FormatTextBold),
                          tr("&Bold"), this);
    boldAct->setCheckable(true);
    boldAct->setShortcut(QKeySequence::Bold);
    boldAct->setStatusTip(tr("Make the text bold"));
    connect(boldAct, &QAction::triggered, this, &MainWindow::bold);

    QFont boldFont = boldAct->font();
    boldFont.setBold(true);
    boldAct->setFont(boldFont);

    italicAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::FormatTextItalic),
                            tr("&Italic"), this);
    italicAct->setCheckable(true);
    italicAct->setShortcut(QKeySequence::Italic);
    italicAct->setStatusTip(tr("Make the text italic"));
    connect(italicAct, &QAction::triggered, this, &MainWindow::italic);

    QFont italicFont = italicAct->font();
    italicFont.setItalic(true);
    italicAct->setFont(italicFont);

    setLineSpacingAct = new QAction(tr("Set &Line Spacing..."), this);
    setLineSpacingAct->setStatusTip(tr("Change the gap between the lines of a "
                                       "paragraph"));
    connect(setLineSpacingAct, &QAction::triggered, this, &MainWindow::setLineSpacing);

    setParagraphSpacingAct = new QAction(tr("Set &Paragraph Spacing..."), this);
    setParagraphSpacingAct->setStatusTip(tr("Change the gap between paragraphs"));
    connect(setParagraphSpacingAct, &QAction::triggered,
            this, &MainWindow::setParagraphSpacing);

    aboutAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::HelpAbout),
                           tr("&About"), this);
    aboutAct->setStatusTip(tr("Show the application's About box"));
    connect(aboutAct, &QAction::triggered, this, &MainWindow::about);

    aboutQtAct = new QAction(tr("About &Qt"), this);
    aboutQtAct->setStatusTip(tr("Show the Qt library's About box"));
    connect(aboutQtAct, &QAction::triggered, qApp, &QApplication::aboutQt);
    connect(aboutQtAct, &QAction::triggered, this, &MainWindow::aboutQt);

    leftAlignAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::FormatJustifyLeft),
                               tr("&Left Align"), this);
    leftAlignAct->setCheckable(true);
    leftAlignAct->setShortcut(tr("Ctrl+L"));
    leftAlignAct->setStatusTip(tr("Left align the selected text"));
    connect(leftAlignAct, &QAction::triggered, this, &MainWindow::leftAlign);

    rightAlignAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::FormatJustifyRight),
                                tr("&Right Align"), this);
    rightAlignAct->setCheckable(true);
    rightAlignAct->setShortcut(tr("Ctrl+R"));
    rightAlignAct->setStatusTip(tr("Right align the selected text"));
    connect(rightAlignAct, &QAction::triggered, this, &MainWindow::rightAlign);

    justifyAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::FormatJustifyFill),
                             tr("&Justify"), this);
    justifyAct->setCheckable(true);
    justifyAct->setShortcut(tr("Ctrl+J"));
    justifyAct->setStatusTip(tr("Justify the selected text"));
    connect(justifyAct, &QAction::triggered, this, &MainWindow::justify);

    centerAct = new QAction(QIcon::fromTheme(QIcon::ThemeIcon::FormatJustifyCenter),
                            tr("&Center"), this);
    centerAct->setCheckable(true);
    centerAct->setShortcut(tr("Ctrl+E"));
    centerAct->setStatusTip(tr("Center the selected text"));
    connect(centerAct, &QAction::triggered, this, &MainWindow::center);

    alignmentGroup = new QActionGroup(this);
    alignmentGroup->addAction(leftAlignAct);
    alignmentGroup->addAction(rightAlignAct);
    alignmentGroup->addAction(justifyAct);
    alignmentGroup->addAction(centerAct);
    leftAlignAct->setChecked(true);
}

void MainWindow::createMenus()
{
    fileMenu = menuBar()->addMenu(tr("&File"));
    fileMenu->addAction(newAct);
    fileMenu->addAction(openAct);
    fileMenu->addAction(saveAct);
    fileMenu->addAction(saveAsAct);
fileMenu->addAction(printAct);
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

    viewMenu = menuBar()->addMenu(tr("&View"));
    QAction *toggleLog = debugDock->toggleViewAction();
    toggleLog->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_QuoteLeft));
    viewMenu->addAction(toggleLog);

    helpMenu = menuBar()->addMenu(tr("&Help"));
helpMenu->addAction(aboutAct);
    helpMenu->addAction(aboutQtAct);

    formatMenu = editMenu->addMenu(tr("&Format"));
    formatMenu->addAction(boldAct);
    formatMenu->addAction(italicAct);
    formatMenu->addSeparator()->setText(tr("Alignment"));
    formatMenu->addAction(leftAlignAct);
    formatMenu->addAction(rightAlignAct);
    formatMenu->addAction(justifyAct);
    formatMenu->addAction(centerAct);
    formatMenu->addSeparator();
    formatMenu->addAction(setLineSpacingAct);
    formatMenu->addAction(setParagraphSpacingAct);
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

    auto addTool = [&](const QString &text, std::function<QtComponent *()> make) {
        QAction *a = tb->addAction(iconFor(make()), text);
        a->setToolTip(QStringLiteral("Add %1").arg(text));
        connect(a, &QAction::triggered, this, [this, make] { place(make()); });
    };

    addTool(QStringLiteral("Input"), [this] {
        return new InputSwitch(std::string(1, 'A' + (inputCount % 26)));
    });
    addTool(QStringLiteral("Output"), [this] {
        return new OutputLed("Q" + std::to_string(outputCount));
    });

    tb->addSeparator();
    addTool(QStringLiteral("NOT"), [] { return new QtComponent(BasicComponents::NOT); });
    addTool(QStringLiteral("AND"), [] { return new QtComponent(BasicComponents::AND); });
    addTool(QStringLiteral("OR"),  [] { return new QtComponent(BasicComponents::OR);  });
    addTool(QStringLiteral("XOR"), [] { return new QtComponent(BasicComponents::XOR); });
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
    connect(zin, &QAction::triggered, circuitview, &CircuitView::zoomIn);
    auto *zout = new QAction(this);
    zout->setShortcut(QKeySequence::ZoomOut);
    connect(zout, &QAction::triggered, circuitview, &CircuitView::zoomOut);
    addActions({zin, zout});
}


// Place a new component near the centre of the view, cascading so
// repeated clicks don't stack items exactly on top of each other.
void MainWindow::place(QtComponent *c)
{
    if (dynamic_cast<InputSwitch *>(c)) ++inputCount;
    if (dynamic_cast<OutputLed *>(c))   ++outputCount;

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
    auto *a = new InputSwitch("A");
    auto *b = new InputSwitch("B");
    circuitscene->addComponent(a, {0, 0});
    circuitscene->addComponent(b, {-40, 100});
    inputCount = 2;

    struct Row { BasicComponents kind; std::string label; double y; };

    const Row rows[] = {
        {BasicComponents::XOR, "A ⊕ B", -80},
        {BasicComponents::AND, "A · B",  20},
        {BasicComponents::OR,  "A + B", 120},
        {BasicComponents::NOT, "¬A",    220},
    };

    for (const Row &r : rows) {
        auto *g = new QtComponent(r.kind);
        auto *led = new OutputLed(r.label);
        circuitscene->addComponent((QtComponent*)g, {200, r.y});
        circuitscene->addComponent(led, {360, r.y});

        circuitscene->connectComponents(a, g);

        if (g->inputPins().size() > 1)
            circuitscene->connectComponents(b, g);

        circuitscene->connectComponents(g, led);
    }
    outputCount = 4;

    a->setOn(true);
}
