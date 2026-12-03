/****************************************************************************
 *
 * @author C. McDonald
 * @file propertiespanel.h
 * @date 2026-11-19
 *
 * @details
 * Defines the PropertiesPanel class of the GUI.
 * Shows the properties of the one selected component and lets the user
 * edit them: label, facing direction, number of inputs, and which inputs
 * are negated. Every edit goes through the CircuitScene's undoable
 * methods, so it can be undone like any other edit.
 *
 ****************************************************************************/
// File: propertiespanel.h
#pragma once
#include <QList>
#include <QWidget>

#include "/src/ui/circuitscene/circuitscene.h"

QT_BEGIN_NAMESPACE
class QCheckBox;
class QComboBox;
class QFormLayout;
class QGridLayout;
class QGroupBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QStackedWidget;
QT_END_NAMESPACE

/*****************************************************************************
 * @brief PropertiesPanel Class. Editor for the selected component.
 * @details
 * Put it in a QDockWidget. It follows the scene's selection on its own:
 * with exactly one component selected it shows that component's
 * properties, otherwise a short message.
 *
 * The panel never changes a component directly. It reads from the
 * component and writes through CircuitScene::renameLabel(), setFacing(),
 * setInputCount() and setInputNegated(). It refreshes after every
 * selection change, undo stack change and CircuitScene::componentChanged,
 * so undo/redo and edits made elsewhere (the context-menu rename) show up.
 * Refreshes are queued to the event loop, so a widget is never rebuilt
 * from inside its own signal.
 *****************************************************************************/
class PropertiesPanel : public QWidget
{
    Q_OBJECT
public:
    /*************************************************************************
     * @brief PropertiesPanel constructor
     * @param[in] scene Scene whose selection is shown and edited
     * @param[in] parent Parent widget
     *************************************************************************/
    explicit PropertiesPanel(CircuitScene *scene, QWidget *parent = nullptr);

    /*************************************************************************
     * @brief Puts keyboard focus in the label field, selecting its text
     *************************************************************************/
    void focusLabel();

public slots:
    /*************************************************************************
     * @brief Re-reads the selected component into the widgets now
     *************************************************************************/
    void refresh();

private:
    /*************************************************************************
     * @brief Queues one refresh() for the next event loop pass
     *************************************************************************/
    void scheduleRefresh();

    /*************************************************************************
     * @brief The single selected component, or nullptr if the selection is
     *        empty, several items, or a wire
     *************************************************************************/
    QtComponent *selectedComponent() const;

    /*************************************************************************
     * @brief Whether the component being shown is still in the scene
     *************************************************************************/
    bool shownIsAlive() const;

    /*************************************************************************
     * @brief Makes one negate checkbox per input, reusing existing ones
     * @param[in] n Number of inputs
     *************************************************************************/
    void rebuildNegateBoxes(int n);

    // Edit handlers: push an undoable command through the scene.
    void commitLabel();
    void commitFacing(int comboIndex);
    void commitInputCount(int n);
    void commitNegated(int index, bool negated);

    CircuitScene *scene;
    QtComponent *shown = nullptr;  // component in the widgets, may be stale
    bool refreshQueued = false;

    QStackedWidget *stack;
    QLabel *emptyText;             // page 0: nothing / several selected

    QFormLayout *form;             // page 1: one component
    QLabel *typeValue;
    QLineEdit *labelEdit;
    QComboBox *facingBox;
    QSpinBox *inputSpin;
    QGroupBox *negateGroup;
    QGridLayout *negateGrid;
    QList<QCheckBox *> negateBoxes;
};
