/****************************************************************************
 *
 * @file main.cpp
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the program entry point of the GUI.
 * Creates the QApplication, shows the LaunchWindow (which opens the
 * MainWindow once a project is chosen), and runs the Qt event loop until
 * the last window is closed.
 *
 ****************************************************************************/
// File: main.cpp
#include "ui/launchwindow/launchwindow.h"
#include <QApplication>

/*****************************************************************************
 * @brief Program entry point, creates the app and the launch window
 * @param[in] argc Argument count for the Qt application
 * @param[in] argv Argument vector for the Qt application
 * @return The application exit code
 *****************************************************************************/
int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    // QSettings (recent projects) is stored under these names
    QApplication::setOrganizationName(QStringLiteral("LogiSim"));
    QApplication::setApplicationName(QStringLiteral("LogiSim"));

    auto *launcher = new LaunchWindow;   // deletes itself on close
    launcher->show();

    return app.exec();
}
