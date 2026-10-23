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
    void print();
    void undo();
    void redo();
    void about();
    void aboutQt();
private:
    QIcon iconFor(QtComponent *c) const;
    void place(QtComponent *c);
    void buildDemo();
    void buildToolbar();
    void createActions();
    void createMenus();

    CircuitView *circuitview;
    CircuitScene *circuitscene;

    QMenu *fileMenu;
    QMenu *editMenu;
    QMenu *helpMenu;
    QActionGroup *alignmentGroup;
    QAction *newAct;
    QAction *openAct;
    QAction *saveAct;
    QAction *printAct;
    QAction *exitAct;
    QAction *undoAct;
    QAction *redoAct;
    QAction *aboutAct;
    QAction *aboutQtAct;

    int inputCount = 0;
    int outputCount = 0;
    int placeCount = 0;
};
