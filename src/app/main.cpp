// File: main.cpp
#include "mainwindow/mainwindow.h"
#include <QtGui>
#include <QApplication>
#include <qcheckbox.h>
#include <QGraphicsView>
#include <QGraphicsScene>
#include <qwidget.h>


int main(int argc, char** argv)
{
    QApplication app(argc, argv);

    MainWindow w;
    w.setFixedSize(1200, 800);
    w.show();

    return app.exec();
}

