// File: circuitscene.h
// Documented mostly 10-21-26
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
    /*
    * @brief Draws the background for the CircuitScene
    * @param[in] p Painter
    * @param[in] rect Rect
    */
    void drawBackground(QPainter *p, const QRectF &rect) override;
    void mousePressEvent(QGraphicsSceneMouseEvent *e) override;
    void mouseMoveEvent(QGraphicsSceneMouseEvent *e) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *e) override;

private:
    /*
     * @brief Fetches pin.
     * @param[in] scenePos Clicked position
     * @return The pin at the position scenePos or nullptr.
     */
    QtPin* pinAt(const QPointF &scenePos) const;

    /*
    * @brief Updates the preview of where a wire will go.
    * @param[in] scenePos Mouse position.
    */
    void updatePreview(const QPointF &scenePos);
    void setTarget(QtPin *p);

    QtPin *dragPin = nullptr; // pin where the wire drag started
    QtPin *target = nullptr; // valid pin under cursor while dragging
    QGraphicsPathItem *wirePreview = nullptr;
};
