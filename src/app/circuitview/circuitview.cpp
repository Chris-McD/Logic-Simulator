// File: circuitview.cpp
#include "circuitview.h"

#include <QWheelEvent>
#include <QScrollBar>
#include <QtMath>


CircuitView::CircuitView(QGraphicsScene *scene, QWidget *parent)
    : QGraphicsView(scene, parent)
{
    setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing
                   | QPainter::SmoothPixmapTransform);
    setDragMode(RubberBandDrag);
    setTransformationAnchor(AnchorUnderMouse);
    setViewportUpdateMode(BoundingRectViewportUpdate);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
}


void CircuitView::zoomBy(double factor)
{
    const double current = transform().m11();
    const double next = qBound(0.25, current * factor, 4.0);
    scale(next / current, next / current);
}

void CircuitView::zoomIn()    { zoomBy(1.2); }
void CircuitView::zoomOut()   { zoomBy(1 / 1.2); }
void CircuitView::resetZoom() { resetTransform(); }


void CircuitView::fitCircuit()
{
    QRectF r = scene()->itemsBoundingRect();
    if (r.isEmpty())
        return;
    fitInView(r.adjusted(-60, -60, 60, 60), Qt::KeepAspectRatio);
    if (transform().m11() > 2.0) {
        const double f = 2.0 / transform().m11();
        scale(f, f);
    }
}

void CircuitView::wheelEvent(QWheelEvent *e)
{
    zoomBy(qPow(1.0015, e->angleDelta().y()));
    e->accept();
}

void CircuitView::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::MiddleButton) {
        m_panning = true;
        m_lastPan = e->position().toPoint();
        setCursor(Qt::ClosedHandCursor);
        e->accept();
        return;
    }
    QGraphicsView::mousePressEvent(e);
}

void CircuitView::mouseMoveEvent(QMouseEvent *e)
{
    if (m_panning) {
        const QPoint d = e->position().toPoint() - m_lastPan;
        m_lastPan = e->position().toPoint();
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - d.x());
        verticalScrollBar()->setValue(verticalScrollBar()->value() - d.y());
        e->accept();
        return;
    }
    QGraphicsView::mouseMoveEvent(e);
}

void CircuitView::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_panning && e->button() == Qt::MiddleButton) {
        m_panning = false;
        unsetCursor();
        e->accept();
        return;
    }
    QGraphicsView::mouseReleaseEvent(e);
}

