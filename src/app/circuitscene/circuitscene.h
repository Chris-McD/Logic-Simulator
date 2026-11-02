/****************************************************************************
 *
 * @file circuitscene.h
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the CircuitScene class of the GUI.
 * Owns the circuit: draws the grid, handles drag-to-wire, deletion, and
 * propagates the simulation through the gates.
 *
 ****************************************************************************/
// File: circuitscene.h
#pragma once
#include <QGraphicsScene>
#include "../qtwrappers/qtwrappers.h"
#include "../../circuit.h"

#include <QGraphicsPathItem>
#include <QGraphicsSceneMouseEvent>
#include <QPainter>

class QGraphicsPathItem;

/*****************************************************************************
 * @brief CircuitScene Class. Graphic scene that owns the circuit and its
 *        drag/wire interaction.
 * @details
 * Combines QGraphicsScene with the Circuit base so it is both a Qt
 * graphics item container and a full simulator. Draws the grid background,
 * handles drag-to-wire and pin connections, deletion, and propagation of
 * the simulation through the gates.
 *****************************************************************************/
class CircuitScene : public QGraphicsScene, public Circuit
{
    Q_OBJECT
public:
    /*************************************************************************
     * @brief CircuitScene constructor, creates the scene with a label
     * @param[in] label Label for the scene/circuit
     * @param[in] parent Parent object for the scene
     *************************************************************************/
    explicit CircuitScene(std::string label, QObject *parent = nullptr);
    /*************************************************************************
     * @brief CircuitScene destructor, clears the circuit before cleanup
     * @details
     * Runs clearCircuit() so the scheduler and nets are gone before the
     * base Circuit is destroyed.
     *************************************************************************/
    ~CircuitScene() override;

    /*************************************************************************
     * @brief Places a component in the scene and in the simulation
     * @param[in] c Component, the scene takes ownership
     * @param[in] pos Where to put it (snapped to the grid)
     *************************************************************************/
    void addComponent(QtComponent *c, const QPointF &pos);

    /*************************************************************************
     * @brief Wires an output pin to an input pin (either order)
     * @param[in] a First pin
     * @param[in] b Second pin
     * @return false if the pins can't be connected (same direction, same
     *         component, null). An input already wired is re-wired.
     *************************************************************************/
    bool connectPins(QtPin *a, QtPin *b);

    /*************************************************************************
     * @brief Deletes the selected wires and components
     *************************************************************************/
    void deleteSelected();

    /*************************************************************************
     * @brief Deletes everything
     *************************************************************************/
    void clearCircuit();

    /*************************************************************************
     * @brief Every QtComponent in the scene (not their pins or wires)
     *************************************************************************/
    QList<QtComponent *> components() const;

    /*************************************************************************
     * @brief Runs the simulator until the circuit settles, then syncs pins
     * @details
     * Calls settle() on the circuit, copies the committed net values back
     * onto the pins (so wires change colour), and repaints.
     *************************************************************************/
    void simulate();
protected:
    /*************************************************************************
     * @brief Draws the background for the CircuitScene
     * @param[in] p Painter
     * @param[in] rect Rect
     *************************************************************************/
    void drawBackground(QPainter *p, const QRectF &rect) override;
    void mousePressEvent(QGraphicsSceneMouseEvent *e) override;
    void mouseMoveEvent(QGraphicsSceneMouseEvent *e) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent *e) override;

private:
    /*************************************************************************
     * @brief Fetches pin at the given scene position
     * @param[in] scenePos Clicked position
     * @return The pin at the position scenePos or nullptr.
     *************************************************************************/
    QtPin* pinAt(const QPointF &scenePos) const;

    /*************************************************************************
     * @brief Updates the preview of where a wire will go
     * @param[in] scenePos Mouse position
     *************************************************************************/
    void updatePreview(const QPointF &scenePos);
    void setTarget(QtPin *p);

    /*************************************************************************
     * @brief Queues every component and net so the whole circuit is
     *        recomputed
     *************************************************************************/
    void requeueAll();

    QtPin *dragPin = nullptr; // pin where the wire drag started
    QtPin *target = nullptr; // valid pin under cursor while dragging
    QGraphicsPathItem *wirePreview = nullptr;
};
