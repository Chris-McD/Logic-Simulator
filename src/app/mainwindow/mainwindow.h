/****************************************************************************
 *
 * @file mainwindow.h
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the MainWindow class of the GUI.
 * Owns the CircuitView and CircuitScene, builds the toolbar, menus, and
 * actions, and shows a small starter demo circuit on startup.
 *
 ****************************************************************************/
// File: mainwindow.h
#pragma once

#include "../circuitview/circuitview.h"
#include "../circuitscene/circuitscene.h"
#include "../propertiespanel/propertiespanel.h"
#include <QMainWindow>

QT_BEGIN_NAMESPACE
class QAction;
class QActionGroup;
class QDockWidget;
class QLabel;
class QMenu;
QT_END_NAMESPACE

/*****************************************************************************
 * @brief MainWindow Class. Top-level window of the GUI.
 * @details
 * Shows the circuit view inside a central widget, adds toolbar/menu actions,
 * and starts a demo circuit so the viewer has something to look at.
 *****************************************************************************/
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow();

protected:
#ifndef QT_NO_CONTEXTMENU
    /*************************************************************************
     * @brief Context menu handler, shows an empty menu
     * @param[in] event The context menu event
     *************************************************************************/
    void contextMenuEvent(QContextMenuEvent *event) override;
#endif

private slots:
    /*************************************************************************
     * @brief New file action handler, currently a no-op
     *************************************************************************/
    void newFile();
    /*************************************************************************
     * @brief Open file action handler, currently a no-op
     *************************************************************************/
    void open();
    /*************************************************************************
     * @brief Save file action handler, currently a no-op
     *************************************************************************/
    void save();
    /*************************************************************************
     * @brief About action handler, shows the application About box
     *************************************************************************/
    void about();
    /*************************************************************************
     * @brief About Qt action handler, currently a no-op
     *************************************************************************/
    void aboutQt();
private:
    /*************************************************************************
     * @brief Renders a component's own paint() into a pixmap for the toolbar
     *        icon
     * @param[in] c The component to render
     *************************************************************************/
    QIcon iconFor(QtComponent *c) const;
    /*************************************************************************
     * @brief Places a new component near the centre of the view
     * @param[in] c The component to place
     *************************************************************************/
    void place(QtComponent *c);
    /*************************************************************************
     * @brief Builds a small starter circuit using every gate type
     *************************************************************************/
    void buildDemo();
    /*************************************************************************
     * @brief Builds the toolbar with component and view actions
     *************************************************************************/
    void buildToolbar();
    /*************************************************************************
     * @brief Creates the actions (menu actions and view actions)
     *************************************************************************/
    void createActions();
    /*************************************************************************
     * @brief Creates the file/edit/help menus
     *************************************************************************/
    void createMenus();
    /*************************************************************************
     * @brief Creates the dockable properties panel on the right
     *************************************************************************/
    void createPropertiesDock();
        /*************************************************************************
     * @brief Creates the status bar with the simulation time and state
     *************************************************************************/
    void createStatusBar();
    /*************************************************************************
     * @brief Shows the scene's simulation time and state in the status bar
     *************************************************************************/
    void updateSimStatus();
    /*************************************************************************
     * @brief Enables Cut/Copy/Paste/Run to match the selection, clipboard
     *        and AutoRun
     *************************************************************************/
    void updateActions();
    /*************************************************************************
     * @brief Shows and raises the properties panel for a component
     * @param[in] c Component to select and show
     *************************************************************************/
    void showProperties(QtComponent *c);

    CircuitView *circuitview = nullptr;
    CircuitScene *circuitscene = nullptr;
    QDockWidget *propertiesDock = nullptr;
    PropertiesPanel *propertiesPanel = nullptr;
    
    QMenu *fileMenu = nullptr;
    QMenu *editMenu = nullptr;
    QMenu *viewMenu = nullptr;
    QMenu *simMenu  = nullptr;
    QMenu *helpMenu = nullptr;
    QActionGroup *alignmentGroup = nullptr;
    QAction *newAct  = nullptr;
    QAction *openAct = nullptr;
    QAction *saveAct = nullptr;
    QAction *exitAct = nullptr;
    QAction *undoAct = nullptr;
    QAction *redoAct = nullptr;
    QAction *autoRunAct = nullptr;
    QAction *runAct = nullptr;
    QAction *stepAct = nullptr;
    QAction *resetSimAct = nullptr;
    QLabel *simStatusLabel = nullptr;
    QAction *aboutAct = nullptr;
    QAction *aboutQtAct = nullptr;

    int inputCount = 0;
    int outputCount = 0;
    int placeCount = 0;
};
