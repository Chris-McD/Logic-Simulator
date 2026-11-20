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
// File: circuitvew.h
#pragma once
#include <QGraphicsView>
#include <QGraphicsItem>
#include <QContextMenuEvent>
#include "../circuitscene/circuitscene.h"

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
    explicit CircuitView(CircuitScene *scene, QWidget *parent = nullptr);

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

signals:
    /*************************************************************************
     * @brief The user chose Properties from a component's context menu
     * @param[in] c The component under the cursor
     ***********************************************************************/
    void propertiesRequested(QtComponent *c);

    /***********************************************************************p**
     * @brief A component was dragged from the library and dropped
     * @param[in] kind Which component
     * @param[in] scenePos Where it was dropped, in scene coordinates
     ***********************************************************************/
    void componentDropped(BasicComponents kind, const QPointF &scenePos);

protected:
    /*************************************************************************
     * @brief Wheel event: zoom the view by a factor of angleDelta
     ***********************************************************************/
    void wheelEvent(QWheelEvent *e) override;
    /*************************************************************************
     * @brief Context menu: rename the component under the cursor, or open
     *        its properties
     ***********************************************************************/
    void contextMenuEvent(QContextMenuEvent *event) override;
    /*************************************************************************
     * @brief Mouse press event: start panning with the middle button, or
     *         fall back to the view's own press handling
     ***********************************************************************/
    void mousePressEvent(QMouseEvent *e) override;
    /*************************************************************************
     * @brief Mouse move event: pan with the middle button held, otherwise
     *         fall back to the view's own move handling
     ***********************************************************************/
    void mouseMoveEvent(QMouseEvent *e) override;
    /*************************************************************************
     * @brief Mouse release event: stop panning if the middle button was
     *         pressed, otherwise fall back to the view's own release
     ***********************************************************************/
    void mouseReleaseEvent(QMouseEvent *e) override;
    /*************************************************************************
     * @brief Drag handlers: accept components dragged from the library
     ***********************************************************************/
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dropEvent(QDropEvent *e) override;

private:
    /*************************************************************************
     * @brief Scales the view transform by a fixed factor, clamped to a range
     ***********************************************************************/
    void zoomBy(double factor);
    CircuitScene *circuitscene;
    bool panning = false;
    QPoint lastPan;
};

