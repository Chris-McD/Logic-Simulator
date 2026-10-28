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
    ~CircuitScene() override;

    /*
     * @brief Places a component in the scene and in the simulation.
     * @param[in] c Component, the scene takes ownership
     * @param[in] pos Where to put it (snapped to the grid)
     */
    void addComponent(QtComponent *c, const QPointF &pos);

    /*
     * @brief Wires an output pin to an input pin (either order).
     * @return false if the pins can't be connected (same direction, same
     *         component, null). An input already wired is re-wired.
     */
    bool connectPins(QtPin *a, QtPin *b);

    /* @brief Deletes the selected wires and components. */
    void deleteSelected();

    /* @brief Deletes everything. */
    void clearCircuit();

    /* @brief Every QtComponent in the scene (not their pins or wires). */
    QList<QtComponent *> components() const;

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

    /* @brief Queues every component and net so the whole circuit is recomputed. */
    void requeueAll();

    QtPin *dragPin = nullptr; // pin where the wire drag started
    QtPin *target = nullptr; // valid pin under cursor while dragging
    QGraphicsPathItem *wirePreview = nullptr;
};
