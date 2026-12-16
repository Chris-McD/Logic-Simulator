/****************************************************************************
 *
 * @file circuitview.h
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the CircuitView class of the GUI.
 * A Canvas view that hosts the CircuitScene's items: wheel to zoom (around
 * the cursor), middle-drag to pan, and left-drag on empty space for
 * rubber-band selection.
 *
 ****************************************************************************/

#pragma once
#include <QContextMenuEvent>
#include <QGraphicsItem>
#include <QGraphicsView>
#include <QHash>
#include <QResizeEvent>
#include <QShowEvent>
#include <QTimer>
#include <memory>
#include <string>
#include "ui/circuitscene/circuitscene.h"
#include "ui/circuitview/navstack.h"

class QKeyEvent;
class QMenu;
class NavBreadcrumbs;
class SubcircuitLibrary;

/*****************************************************************************
 * @brief CircuitView Class. Canvas view that renders the circuit scene.
 * @details
 * Subclasses QGraphicsView and adds zoom, pan, rubber-band selection, and
 * context-menu handling on top of the scene's items.
 *****************************************************************************/
class CircuitView : public QGraphicsView
{
    Q_OBJECT
public:
    explicit CircuitView(CircuitScene* scene, QWidget* parent = nullptr);
    /*************************************************************************
     * @brief Destroys the view after the owned library
     *************************************************************************/
    ~CircuitView() override;

    /*************************************************************************
     * @brief Registry of definitions created from this view's selections
     *************************************************************************/
    [[nodiscard]] SubcircuitLibrary& library() const;

    /*************************************************************************
     * @brief Collapses the ACTIVE scene's selection into a named subcircuit
     * @param[in] name Name of the definition to register
     * @details Registers the extracted definition in the library and notifies
     *          listeners. Does nothing when nothing is selected.
     *************************************************************************/
    void createSubcircuitFromSelection(const QString& name);

    /*************************************************************************
     * @brief Renames a component through the scene's undoable edit
     * @param[in] comp Component to rename
     * @param[in] text New label
     *************************************************************************/
    void renameComponent(QtComponent* comp, const QString& text);

    /*************************************************************************
     * @brief The scene the view shows now: the top drill-down level, or the
     *        root scene when no level is open
     *************************************************************************/
    [[nodiscard]] CircuitScene* currentScene() const;

    /*************************************************************************
     * @brief Number of open drill-down levels above the root scene
     *************************************************************************/
    [[nodiscard]] int navDepth() const;

    /*************************************************************************
     * @brief Opens one instance's definition as a new drill-down level
     * @param[in] instance The instance to drill into
     * @details
     * Builds the level scene from the instance's definition, inherits the
     * outgoing scene's AutoRun state and swaps the view to the level. Does
     * nothing for a null instance.
     *************************************************************************/
    void pushInstance(QtCircuit* instance);

    /*************************************************************************
     * @brief Opens a library definition as a new drill-down level
     * @param[in] name Name of the definition to drill into
     * @details Does nothing when the library holds no such definition.
     *************************************************************************/
    void pushDefinition(const std::string& name);

    /*************************************************************************
     * @brief Closes the top level, applying its edits (the Esc key)
     *************************************************************************/
    void popOneLevel();

Q_SIGNALS:
    /*************************************************************************
     * @brief A new definition was registered and can now be placed
     * @param[in] name Name of the registered definition
     *************************************************************************/
    void subcircuitAdded(const QString& name);

    /*************************************************************************
     * @brief The view switched to another scene (a level was opened or
     *        closed)
     * @param[in] scene The scene the view shows now
     *************************************************************************/
    void sceneChanged(CircuitScene* scene);

public slots:
    /*************************************************************************
     * @brief Zooms the view in about the cursor by a fixed factor
     ***********************************************************************/
    void zoomIn();
    /*************************************************************************
     * @brief Zooms the view out about the cursor by a fixed factor
     ***********************************************************************/
    void zoomOut();
    /*************************************************************************
     * @brief Restores the view to its previous zoom/transform state
     ***********************************************************************/
    void resetZoom();
    /*************************************************************************
     * @brief Fits the whole scene into the view, keeping aspect ratio
     ***********************************************************************/
    void fitCircuit();
private slots:
    /*************************************************************************
     * @brief Prompts for a name, then creates the selected subcircuit
     *************************************************************************/
    void createFromContext();
    /*************************************************************************
     * @brief Prompts for a label, then renames the context component
     *************************************************************************/
    void renameFromContext();
    /*************************************************************************
     * @brief Closes every level above the clicked breadcrumb segment
     * @param[in] index Index of the clicked segment (0 = root)
     *************************************************************************/
    void onCrumbClicked(int index);
public slots:

    /*************************************************************************
     * @brief Shows another collaborator's cursor at @p scenePos. It glides
     *        there rather than jumping, since updates arrive ~30 times a
     *        second.
     *************************************************************************/
    void setRemoteCursor(quint16 user, const QPointF& scene_pos,
                         const QColor& color);
    void removeRemoteCursor(quint16 user);
    void clearRemoteCursors();

signals:
    /*************************************************************************
     * @brief Our mouse moved over the canvas (scene coordinates)
     ***********************************************************************/
    void cursorMoved(const QPointF& scene_pos);

    /*************************************************************************
     * @brief Our mouse left the canvas
     ***********************************************************************/
    void cursorLeft();

    /*************************************************************************
     * @brief The user chose Properties from a component's context menu
     * @param[in] c The component under the cursor
     ***********************************************************************/
    void propertiesRequested(QtComponent* c);

    /***********************************************************************p**
     * @brief A component was dragged from the library and dropped
     * @param[in] kind Which component
     * @param[in] scenePos Where it was dropped, in scene coordinates
     ***********************************************************************/
    void componentDropped(BasicComponents kind, const QPointF& scene_pos);

    /***********************************************************************
     * @brief A subcircuit was dragged from the library and dropped
     * @param[in] name The subcircuit's name
     * @param[in] scenePos Where it was dropped, in scene coordinates
     ***********************************************************************/
    void subcircuitDropped(const QString& name, const QPointF& scene_pos);
protected:
    /*************************************************************************
     * @brief Builds the menu for an item under the cursor
     * @param[in] item Item found at the cursor position
     * @return Menu with Rename and Properties for a component, Create
     *         Subcircuit for a component selection, and Edit instance /
     *         Edit definition for a subcircuit instance or its pin
     *************************************************************************/
    std::unique_ptr<QMenu> buildContextMenu(QGraphicsItem* item);
    /*************************************************************************
     * @brief Wheel event: zoom the view by a factor of angleDelta
     ***********************************************************************/
    void wheelEvent(QWheelEvent* e) override;
    /*************************************************************************
     * @brief Context menu: rename the component under the cursor, or open
     *        its properties
     ***********************************************************************/
    void contextMenuEvent(QContextMenuEvent* event) override;
    /*************************************************************************
     * @brief Mouse press event: start panning with the middle button, or
     *         fall back to the view's own press handling
     ***********************************************************************/
    void mousePressEvent(QMouseEvent* e) override;
    /*************************************************************************
     * @brief Mouse move event: pan with the middle button held, otherwise
     *         fall back to the view's own move handling
     ***********************************************************************/
    void mouseMoveEvent(QMouseEvent* e) override;
    /*************************************************************************
     * @brief Mouse release event: stop panning if the middle button was
     *         pressed, otherwise fall back to the view's own release
     ***********************************************************************/
    void mouseReleaseEvent(QMouseEvent* e) override;
    /*************************************************************************
     * @brief Drag handlers: accept components dragged from the library
     ***********************************************************************/
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dragMoveEvent(QDragMoveEvent* e) override;
    void dropEvent(QDropEvent* e) override;
    /*************************************************************************
     * @brief Draws the other collaborators' cursors over the circuit
     ***********************************************************************/
    void drawForeground(QPainter* p, const QRectF& rect) override;
    /*************************************************************************
     * @brief Reports the mouse leaving the canvas
     ***********************************************************************/
    bool viewportEvent(QEvent* e) override;
    /*************************************************************************
     * @brief Key press: Esc closes one level while any level is open
     *************************************************************************/
    void keyPressEvent(QKeyEvent* e) override;
    /*************************************************************************
     * @brief Show: re-pin the breadcrumb strip — the view's first show
     *        re-centers the viewport's children, overriding earlier pins
     *************************************************************************/
    void showEvent(QShowEvent* e) override;
    /*************************************************************************
     * @brief Resize: re-pin the breadcrumb strip to the viewport corner
     *************************************************************************/
    void resizeEvent(QResizeEvent* e) override;
    /*************************************************************************
     * @brief Viewport scroll (pan, Fit, scrollbars): re-pin the breadcrumb
     *        strip, since scrolling carries the viewport's child widgets
     *        along with it
     *************************************************************************/
    void scrollContentsBy(int dx, int dy) override;
private:
    /*************************************************************************
     * @brief Scales the view transform by a fixed factor, clamped to a range
     ***********************************************************************/
    void zoomBy(double factor);
    /*************************************************************************
     * @brief Builds a level from a definition and pushes it onto the stack
     * @param[in] def Definition the level shows
     * @param[in] mode Which side of the definition the level was opened from
     * @param[in] source Drilled instance (Instance mode), null otherwise
     * @param[in] lib_name Library definition name (Definition mode)
     *************************************************************************/
    void pushLevel(const SubcircuitDef& def, NavMode mode, QtCircuit* source,
                   const std::string& lib_name);
    /*************************************************************************
     * @brief Closes every level above keep, applying their edits as it goes
     * @param[in] keep Index of the deepest level to keep; -1 for the root
     * @details
     * Nested exits commit straight into the parent scene's source item;
     * the root-level exit records its task 03 command as ONE undo macro on
     * the root stack.
     *************************************************************************/
    void popTo(int keep);
    /*************************************************************************
     * @brief Rebuilds the breadcrumb trail and its visibility from the stack
     *************************************************************************/
    void updateBreadcrumbs();

    CircuitScene* circuitscene_;
    NavStack nav_stack_;
    NavBreadcrumbs* p_crumbs_ = nullptr;
    std::unique_ptr<SubcircuitLibrary> p_library_;
    QtComponent* p_context_component_ = nullptr;
    bool panning_ = false;
    QPoint last_pan_;

    // Remote cursors are painted over the scene rather than being scene
    // items, so they never get selected, saved, or counted by Fit
    struct RemoteCursor
    {
        QPointF shown;  // where it is drawn now (scene coordinates)
        QPointF target; // where the last update put it
        QColor color;
    };
    QHash<quint16, RemoteCursor> cursors_;
    QTimer cursor_anim_;
    void animateCursors();
    [[nodiscard]] QRect cursorRect(
        const QPointF& scene_pos) const; // viewport area it covers
};
