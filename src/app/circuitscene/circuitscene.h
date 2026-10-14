// File: circuitscene.h
#pragma once
#include <QGraphicsScene>
#include "../qtwrappers.h"
#include "../../circuit.h"
#include "../theme.h"

#include <QGraphicsPathItem>
#include <QGraphicsSceneMouseEvent>
#include <QPainter>

class QGraphicsPathItem;

// Owns the circuit: draws the grid, handles drag-to-wire, deletion,
// and propagates signals through the gates.
class CircuitScene : public QGraphicsScene, public Circuit
{
    Q_OBJECT
public:
    explicit CircuitScene(std::string label, QObject *parent = nullptr);

    void addComponent(QtComponent *c, const QPointF &pos);
    bool connectComponents(QtComponent *a, QtComponent *b);
    void deleteSelected();
    void clearCircuit();

public slots:
    void simulate();

protected:
    void drawBackground(QPainter *p, const QRectF &rect) override;
    void mousePressEvent(QGraphicsSceneMouseEvent *e) override;
    void mouseMoveEvent(QGraphicsSceneMouseEvent *e) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *e) override;

private:
    QtPin *pinAt(const QPointF &scenePos) const;
    void updatePreview(const QPointF &scenePos);
    void setTarget(QtPin *p);

    QtPin *dragPin = nullptr;              // pin where the wire drag started
    QtPin *target = nullptr;               // valid pin under cursor while dragging
    QGraphicsPathItem *preview = nullptr;
};
