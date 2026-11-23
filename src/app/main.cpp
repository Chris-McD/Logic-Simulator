/****************************************************************************
 *
 * @file main.cpp
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the program entry point of the GUI.
 * Creates the QApplication, shows the MainWindow, and runs the Qt event
 * loop until the window is closed.
 *
 ****************************************************************************/
// File: main.cpp
#include <QApplication>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QtGui>
#include <qcheckbox.h>
#include <qwidget.h>
#include "mainwindow/mainwindow.h"

/*****************************************************************************
 * @brief Program entry point, creates the app and main window
 * @param[in] argc Argument count for the Qt application
 * @param[in] argv Argument vector for the Qt application
 * @return The application exit code
 *****************************************************************************/
int main(int argc, char** argv)
{
    QApplication app(argc, argv);

    MainWindow w;
    w.setFixedSize(1200, 800);
    w.show();

    return app.exec();
}
