// File: circuitvew.h
#pragma once
#include <QGraphicsView>
#include <QGraphicsItem>
#include <QContextMenuEvent>

// Canvas view: wheel to zoom (around the cursor), middle-drag to pan,
// left-drag on empty space for rubber-band selection.
class CircuitView : public QGraphicsView
{
    Q_OBJECT
public:
    explicit CircuitView(QGraphicsScene *scene, QWidget *parent = nullptr);

public slots:
    void zoomIn();
    void zoomOut();
    void resetZoom();
    void fitCircuit();

protected:
    void wheelEvent(QWheelEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    void zoomBy(double factor);
    bool m_panning = false;
    QPoint m_lastPan;
};

