// File: mainwindow.h
#pragma once

#include "../circuitview/circuitview.h"
#include "../circuitscene/circuitscene.h"
#include "../debugconsole/debugconsole.h"
#include <QMainWindow>

QT_BEGIN_NAMESPACE
class QAction;
class QActionGroup;
class QDockWidget;
class QLabel;
class QMenu;
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow();

protected:
#ifndef QT_NO_CONTEXTMENU
    void contextMenuEvent(QContextMenuEvent *event) override;
#endif

private slots:
    void newFile();
    void open();
    void save();
    bool saveAs();
void print();
    void undo();
    void redo();
    void cut();
    void copy();
    void paste();
    void bold();
    void italic();
    void leftAlign();
    void rightAlign();
    void justify();
    void center();
    void setLineSpacing();
    void setParagraphSpacing();
    void about();
    void aboutQt();
private:
    QIcon iconFor(QtComponent *c) const;
    void place(QtComponent *c);
    void buildDemo();
    void buildToolbar();
    void createActions();
    void createMenus();
    bool writeFile(const QString &path);

    CircuitView *circuitview;
    CircuitScene *circuitscene;
    DebugConsole *debugConsole;
    QDockWidget *debugDock;
    QString currentFile;

    QMenu *fileMenu;
    QMenu *editMenu;
    QMenu *formatMenu;
    QMenu *helpMenu;
    QMenu *viewMenu;
QActionGroup *alignmentGroup;
    QAction *newAct;
    QAction *openAct;
    QAction *saveAct;
    QAction *saveAsAct;
QAction *printAct;
    QAction *exitAct;
    QAction *undoAct;
    QAction *redoAct;
    QAction *cutAct;
    QAction *copyAct;
    QAction *pasteAct;
    QAction *boldAct;
    QAction *italicAct;
    QAction *leftAlignAct;
    QAction *rightAlignAct;
    QAction *justifyAct;
    QAction *centerAct;
    QAction *setLineSpacingAct;
    QAction *setParagraphSpacingAct;
    QAction *aboutAct;
    QAction *aboutQtAct;
    QLabel *infoLabel;

    int inputCount = 0;
    int outputCount = 0;
    int placeCount = 0;
};
