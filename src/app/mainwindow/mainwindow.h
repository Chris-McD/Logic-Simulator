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

#include <QMainWindow>
#include "../circuitscene/circuitscene.h"
#include "../circuitview/circuitview.h"

QT_BEGIN_NAMESPACE
class QAction;
class QActionGroup;
class QComboBox;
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
    void contextMenuEvent(QContextMenuEvent* event) override;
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
    /*************************************************************************
     * @brief Places a fresh instance of the selected library definition
     *************************************************************************/
    void placeSubcircuit();
private:
    /*************************************************************************
     * @brief Renders a component's own paint() into a pixmap for the toolbar
     *        icon
     * @param[in] c The component to render
     *************************************************************************/
    QIcon iconFor(QtComponent* c) const;

    /*************************************************************************
     * @brief Places a new component near the centre of the view
     * @param[in] c The component to place
     *************************************************************************/
    void place(QtComponent* c);

    /*************************************************************************
     * @brief adds a tool to the toolbar
     * @param[in] tb toolbar
     * @param[in] text The text on the tool
     * @param[in] comp The component to place
     *************************************************************************/
    void addTool(QToolBar* tb, const QString& text, QtComponent* component);

    /*************************************************************************
     * @brief Builds a small starter circuit using every gate type
     *************************************************************************/
    void buildDemo();

    /*************************************************************************
     * @brief Builds the toolbar with component and view actions
     *************************************************************************/
    void buildToolbar();
    /*************************************************************************
     * @brief Refills the subcircuit combo from the library
     * @param[in] preferred Name to select after refilling, if present
     *************************************************************************/
    void refreshSubcircuits(const QString& preferred = QString());
    /*************************************************************************
     * @brief Creates the actions (menu actions and view actions)
     *************************************************************************/
    void createActions();
    /*************************************************************************
     * @brief Creates the file/edit/help menus
     *************************************************************************/
    void createMenus();

    CircuitView* circuitview;
    CircuitScene* circuitscene;

    QMenu* fileMenu;
    QMenu* editMenu;
    QMenu* helpMenu;
    QActionGroup* alignmentGroup;
    QAction* newAct;
    QAction* openAct;
    QAction* saveAct;
    QAction* exitAct;
    QAction* undoAct;
    QAction* redoAct;
    QAction* selectAllAct;
    QAction* aboutAct;
    QAction* aboutQtAct;
    QComboBox* subcircuitCombo = nullptr;

    int inputCount = 0;
    int outputCount = 0;
    int placeCount = 0;
};
