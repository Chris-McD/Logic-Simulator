// File: main.cpp
#include "grid.h"
#include "mainwindow.h"
#include <QtGui>
#include <QApplication>
#include <qcheckbox.h>
#include <QGraphicsView>
#include <QGraphicsScene>
#include <iostream>
#include <qwidget.h>


int main(int argc, char** argv)
{
    QApplication app(argc, argv);

    MainWindow w;
    w.setFixedSize(800, 800);
    w.show();
    //w.show();

    /*QGraphicsScene scene;
    scene.addText("Hello, world!");

    QGraphicsView view(&scene);
    view.show();*/

    return app.exec();
}

