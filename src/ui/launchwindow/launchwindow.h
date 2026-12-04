/****************************************************************************
 *
 * @file launchwindow.h
 * @author B. Landis
 * @date 2026-11-21
 *
 * @details
 * Defines the LaunchWindow class of the GUI.
 * The first window shown on startup: create a new project, open one from
 * disk or the recent list, start/join a collaboration session, or open the
 * demo circuit. Each choice opens a MainWindow and closes the launcher.
 *
 ****************************************************************************/
#pragma once

#include <QWidget>

QT_BEGIN_NAMESPACE
class QListWidget;
class QListWidgetItem;
QT_END_NAMESPACE

class MainWindow;

/*****************************************************************************
 * @brief LaunchWindow Class. Startup screen for picking a project.
 *****************************************************************************/
class LaunchWindow : public QWidget
{
    Q_OBJECT
public:
    explicit LaunchWindow(QWidget* parent = nullptr);

private slots:
    /*************************************************************************
     * @brief Opens an empty, untitled project
     *************************************************************************/
    void newProject();
    /*************************************************************************
     * @brief Asks for a project file and opens it
     *************************************************************************/
    void openProject();
    /*************************************************************************
     * @brief Opens the recent project that was activated in the list
     * @param[in] item The activated list entry
     *************************************************************************/
    void openRecent(QListWidgetItem* item);
    /*************************************************************************
     * @brief Shows the collaboration window, then hosts or joins
     *************************************************************************/
    void collaborate();
    /*************************************************************************
     * @brief Opens the starter demo circuit
     *************************************************************************/
    void openDemo();
private:
    /*************************************************************************
     * @brief Opens a project file in a new MainWindow
     * @param[in] path Project file to load
     * @return false (and the launcher stays open) if it could not be read
     *************************************************************************/
    bool openPath(const QString& path);
    /*************************************************************************
     * @brief Makes the MainWindow a launcher choice opens into
     *************************************************************************/
    MainWindow* createMainWindow();
    /*************************************************************************
     * @brief Shows the MainWindow and closes the launcher
     * @param[in] w Window to show; ownership passes to Qt (delete on close)
     *************************************************************************/
    void finish(MainWindow* w);
    /*************************************************************************
     * @brief Refills the recent list from settings
     *************************************************************************/
    void refreshRecent();

    QListWidget* recent_list_ = nullptr;
};
