// File: qtcomponent.h
#pragma once

#include <QGraphicsItem>

#include <QPainter>
#include <QGraphicsSceneMouseEvent>
#include <QPainterPathStroker>
#include <QStyleOptionGraphicsItem>

#include <memory>
#include <string>
#include <vector>

#include "../theme.h"
#include "../../basic-component.h"
#include "../../net.h"
#include "../../utils.h"

class QtWire;
class CircuitScene;
class QtPin;
class QtComponent : public QGraphicsItem, public BasicComponent
{
public:
    // Needed by qgraphicsitem_cast<QtComponent *>. Without its own value the
    // cast matches EVERY item (pins and wires too).
    enum { Type = UserType + 2 };

    QtComponent(BasicComponents kind, std::string label = "");
    ~QtComponent() override;

    int type() const override { return Type; }
    QRectF boundingRect() const override;
    void paint(QPainter *p, const QStyleOptionGraphicsItem *, QWidget *) override;

    // Changes the component's label (drawn as the label).
    void setLabel(const QString &label);

    QList<QtPin *> pins() const { return in_pins_ + out_pins_; }
    const QList<QtPin *> &inputPins() const  { return in_pins_; }
    const QList<QtPin *> &outputPins() const { return out_pins_; }
    QtPin *inputPin(int i) const  { return in_pins_.value(i); }   // nullptr if out of range
    QtPin *outputPin(int i) const { return out_pins_.value(i); }

    /* Simulator hooks ---------------------------------------------------- */

    // Joins the scheduler of the circuit this component was placed in.
    void attachScheduler(Scheduler *s) { p_scheduler_ = s; }

    // Queues this component and its output nets so the next pass recomputes them.
    void queueAll(Scheduler *s);

    // Forces a state (input switches). Safe to call before attachScheduler().
    void set(State s) override;

    // BasicComponent::evaluate() plus LED handling and a repaint.
    void evaluate() override;

    // The net currently seen by a pin of this component.
    Net *netOf(const QtPin *pin) const;

    // Called by QtPin when a wire is added to / removed from one of its INPUT
    // pins. Re-points the simulator input at the right net.
    void inputWiresChanged(QtPin *pin);

    // Copies the committed net values onto the pins so leads/wires recolour.
    void syncPins();

protected:
    // Asks the owning CircuitScene to settle the circuit and refresh the pins.
    void requestSimulate();

    QtPin* addInput(const QPointF &pos);
    QtPin* addOutput(const QPointF &pos);

    QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;

    // Shared drawing helpers
    /*
     * @brief Draws the line between the component and Qtpin.
     * @param[in] p Painter
     * @param[in] a Point A
     * @param[in] b Point B
     * @param[in] v The state--affects the color of the lead.
     */
    void drawLead(QPainter *p, const QPointF &a, const QPointF &b, State v) const;
    /*
     * @brief Draws the selection box around the component.
     * @param[in] p Painter
     * @param[in] r The box to draw
     */
    void drawSelection(QPainter *p, const QRectF &r) const;
    void drawLabel(QPainter *p, const QRectF &r) const;

    QPainterPath bodyPath() const;
    double inputLeadEnd() const;
    double outputLeadStart() const;

    QList<QtPin*> in_pins_;
    QList<QtPin*> out_pins_;

private:
    // Nets are built BEFORE BasicComponent's constructor runs because it
    // registers this component as a driver of them there, and the slot index
    // it keeps (out_slots_) is private and can't be added to afterwards.
    static std::vector<Component *> makeOutputNets(BasicComponents kind,
                                                   const std::string &label);

    std::vector<std::unique_ptr<Net>> out_nets_;  ///< one per output pin, driven by this component
    Net *floating_ = nullptr;                    ///< shared net all unwired input pins point at (stays U until wired; wired pins repoint to their source net); owned and deleted by this component
};
