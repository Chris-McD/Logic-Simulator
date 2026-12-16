/****************************************************************************
 *
 * @file qtcomponent.h
 * @author Ninjune
 * @date 2026-10-30
 *
 * @details
 * Defines the QtComponent class of the GUI.
 * Combines a QGraphicsItem with the simulator's BasicComponent so a component
 * can be drawn and dragged in the scene while still participating in the
 * simulation. Each kind of component gets its input/output pins and nets,
 * and the class owns the simulation hooks the scene uses.
 *
 ****************************************************************************/

#pragma once

#include <QGraphicsItem>
#include <QGraphicsSceneMouseEvent>
#include <QPainter>
#include <QPainterPathStroker>
#include <QStyleOptionGraphicsItem>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>
#include "core/basic-component.h"
#include "core/net.h"
#include "core/utils.h"
#include "ui/qtwrappers/facing.h"
#include "ui/theme.h"

class QtWire;
class CircuitScene;
class QtPin;

/*****************************************************************************
 * @brief QtComponent Class. A QGraphicsItem that is also a simulator
 *        component.
 * @details
 * Merges the drawing side of the GUI with the simulator side, so a gate
 * placed in the scene keeps its simulator behavior (inputs, outputs, nets,
 * scheduler) while being drawn, selected, and draggable as a Qt item.
 *
 *****************************************************************************/
class QtComponent : public QGraphicsItem, public BasicComponent
{
public:
    // Needed by qgraphicsitem_cast<QtComponent *>. Without its own value the
    // cast matches EVERY item (pins and wires too).
    enum { Type = UserType + 2 }; // NOLINT(readability-identifier-naming)

    /*************************************************************************
     * @brief QtComponent destructor, cleans up wires and the shared net
     * @details
     * Deletes the wires attached to the pins (copying first, since the
     * pins are already being torn down) and releases the shared floating net.
     *************************************************************************/
    ~QtComponent() override;

    [[nodiscard]] int type() const override { return Type; }

    // Changes the component's label (drawn as the label).
    /*************************************************************************
     * @brief Changes the component's label (drawn as the label)
     * @param[in] label New label
     *************************************************************************/
    void setLabel(const QString& label);

    /*************************************************************************
     * @brief Id that names this component on every collaborator's machine.
     *        0 until the scene assigns one; kept across undo/redo.
     *************************************************************************/
    [[nodiscard]] quint64 netId() const { return net_id_; }
    void setNetId(quint64 id) { net_id_ = id; }

    [[nodiscard]] QList<QtPin*> pins() const { return in_pins_ + out_pins_; }
    [[nodiscard]] const QList<QtPin*>& inputPins() const { return in_pins_; }
    [[nodiscard]] const QList<QtPin*>& outputPins() const { return out_pins_; }
    [[nodiscard]] QtPin* inputPin(int i) const
    {
        return in_pins_.value(i); // nullptr if out of range
    }
    [[nodiscard]] QtPin* outputPin(int i) const { return out_pins_.value(i); }

    /*************************************************************************
     * @brief Display name of this component's kind ("AND", "Switch", ...)
     *************************************************************************/
    [[nodiscard]] QString typeName() const;

    /*************************************************************************
     * @brief Fewest / most inputs this kind can have
     * @details
     * Equal for kinds with a fixed count (NOT, LED, controlled buffers);
     * both 0 for a switch. Virtual so a kind can pin its count (QtPort
     * fixes it per direction); no other subclass overrides them.
     *************************************************************************/
    [[nodiscard]] virtual int minInputs() const;
    [[nodiscard]] virtual int maxInputs() const;

    /*************************************************************************
     * @brief Changes how many input pins this component has
     * @param[in] n New count, clamped to minInputs()..maxInputs()
     * @details
     * Call only through CircuitScene (it deletes the wires on removed
     * inputs first). Removed pins are hidden and parked, never deleted,
     * because undo commands keep QtPin pointers; growing reuses them, so
     * undo gets back the same pin objects. Pins are spread 20 apart,
     * centred on y = 20.
     *************************************************************************/
    void setInputCount(int n);

    /*************************************************************************
     * @brief Whether inputs of this kind can be negated (not a switch or LED)
     *************************************************************************/
    [[nodiscard]] bool canNegateInputs() const;

    /*************************************************************************
     * @brief Whether input i is inverted before the gate sees it
     *************************************************************************/
    [[nodiscard]] bool isInputNegated(int i) const
    {
        return input_negated(std::size_t(i));
    }

    /*************************************************************************
     * @brief Inverts (or stops inverting) input i. The caller queues an
     *        evaluation; CircuitScene::doSetInputNegated does.
     *************************************************************************/
    void setInputNegated(int i, bool negated);

    /*************************************************************************
     * @brief Which way this component's outputs point
     *************************************************************************/
    [[nodiscard]] Facing facing() const { return facing_; }

    /*************************************************************************
     * @brief Turns the component about its centre and re-routes its wires
     * @param[in] f New facing
     *************************************************************************/
    void setFacing(Facing f);

    /* Simulator hooks ---------------------------------------------------- */

    // Joins the scheduler of the circuit this component was placed in.
    /*************************************************************************
     * @brief Joins the scheduler of the circuit this component was placed in
     * @param[in] s The scheduler to join
     *************************************************************************/
    virtual void attachScheduler(Scheduler* s) { p_scheduler_ = s; }

    // Queues this component and its output nets so the next pass recomputes
    // them.
    /*************************************************************************
     * @brief Queues this component and its output nets so the next pass
     *        recomputes them
     * @param[in] s The scheduler to queue with
     *************************************************************************/
    virtual void queueAll(Scheduler* s);

    /*************************************************************************
     * @brief Forces a state (input switches)
     * @param[in] s The state to force
     * @details
     * Calls BasicComponent::set() to drive and commit the output nets, or
     * just sets the state if no scheduler is attached yet.
     *************************************************************************/
    void set(State s) override;

    /*************************************************************************
     * @brief BasicComponent::evaluate(). May run on a simulation worker
     *        thread, so it never touches the scene (see refreshPins())
     *************************************************************************/
    void evaluate() override;

    /*************************************************************************
     * @brief The net currently seen by a pin of this component
     * @param[in] pin The pin to look up
     * @return The net this pin reads or drives
     *************************************************************************/
    Net* netOf(const QtPin* pin) const;

    /*************************************************************************
     * @brief Called by QtPin when a wire is added/removed from an input pin
     * @param[in] pin The input pin whose wire changed
     * @details
     * Re-points the simulator input at the right net (first wire's source
     * net, or the shared floating net) so the component sees the wire's
     * net.
     *************************************************************************/
    void inputWiresChanged(QtPin* pin);

    /*************************************************************************
     * @brief Copies the committed net values onto the pins so leads/wires
     *        recolour
     *************************************************************************/
    void syncPins();

    /*************************************************************************
     * @brief Marks the component as selected by another collaborator
     * @param[in] color Their color, or an invalid QColor to unlock
     * @details
     * A locked component is drawn with a dashed outline in that color and
     * can't be selected or dragged here.
     *************************************************************************/
    void setRemoteLock(const QColor& color);
    [[nodiscard]] bool isRemotelyLocked() const
    {
        return lock_color_.isValid();
    }
protected:
    // Make sure, in all descendants, this is called
    /*************************************************************************
     * @brief QtComponent constructor, initializes the component and pins
     * @param[in] kind Which basic component this is (not, and, or, etc)
     * @param[in] label Name of this component
     * @details
     * Builds the output nets before the BasicComponent constructor runs,
     * then adds the input/output pins for the kind. Registers as a driver
     * of the output nets and as a load of the shared floating net.
     *************************************************************************/
    explicit QtComponent(BasicComponents kind, const std::string& label = "");

    /*************************************************************************
     * @brief QtComponent constructor with an explicit output-net count
     * @param[in] kind Which basic component this is
     * @param[in] outputCount How many output nets/pins to build (QTCIRCUIT
     * only)
     * @param[in] label Name of this component
     * @details
     * Ordinary gates have a fixed number of outputs. QtCircuit uses this
     * constructor to build one net (and, via addOutput, one pin) per declared
     * subcircuit output. No default pins are created for QTCIRCUIT.
     *************************************************************************/
    explicit QtComponent(BasicComponents kind, std::size_t output_count,
                         const std::string& label = "");

    // for circuits only
    explicit QtComponent(Circuit* sub);

    /*************************************************************************
     * @brief Adds an input pin at the given position
     * @param[in] pos Position of the pin
     * @return Pointer to the new pin
     *************************************************************************/
    QtPin* addInput(const QPointF& pos);

    /*************************************************************************
     * @brief Adds an output pin at the given position
     * @param[in] pos Position of the pin
     * @return Pointer to the new pin
     *************************************************************************/
    QtPin* addOutput(const QPointF& pos);

    QVariant itemChange(GraphicsItemChange change,
                        const QVariant& value) override;

    /*************************************************************************
     * @brief The point the component turns about when its facing changes
     * @details
     * The centre of the component's body/hit rect, not of the label-
     * expanded boundingRect(), so a long label never moves the pivot.
     * Defaults to boundingRect()'s centre for kinds whose rect does not
     * grow with the label.
     *************************************************************************/
    [[nodiscard]] virtual QPointF rotationCenter() const
    {
        return boundingRect().center();
    }

    // Shared drawing helpers
    /*
     * @brief Draws the line between the component and Qtpin.
     * @param[in] p Painter
     * @param[in] a Point A
     * @param[in] b Point B
     * @param[in] v The state--affects the color of the lead.
     */
    void drawLead(QPainter* p, const QPointF& a, const QPointF& b,
                  State v) const;
    /*
     * @brief Draws the selection box around the component.
     * @param[in] p Painter
     * @param[in] r The box to draw
     */
    void drawSelection(QPainter* p, const QRectF& r) const;
    /*************************************************************************
     * @brief The font drawLabel() paints component labels with
     * @details
     * 9pt bold. labelRect() measures the label with this font, so the
     * item geometry and the painted text always agree.
     *************************************************************************/
    static QFont labelFont();
    /*
     * @brief Rect covering the whole label text
     * @param[in] center The point the label is centred on, in item
     *        coordinates (the subclass's existing label anchor)
     * @return Label rect sized from the label font metrics, or an empty
     *         rect when the label is empty
     */
    [[nodiscard]] QRectF labelRect(const QPointF& center) const;
    /*
     * @brief Rect covering the whole label text, seated above a body
     * @param[in] body The body rect the label sits above, in item
     *        coordinates
     * @return Label rect with its bottom edge at body.top() and its
     *         horizontal centre at body.center().x(), sized from the label
     *         font metrics, or an empty rect when the label is empty
     */
    [[nodiscard]] QRectF labelRectAbove(const QRectF& body) const;
    void drawLabel(QPainter* p, const QRectF& r) const;
    /*
     * @brief Draws text in r that stays upright whatever the facing.
     * @param[in] p Painter
     * @param[in] r Box in item coordinates, as if facing East
     * @param[in] flags Qt::Alignment flags
     * @param[in] text Text to draw
     */
    void drawUprightText(QPainter* p, const QRectF& r, int flags,
                         const QString& text) const;
    /*
     * @brief Re-routes every wire on this component's pins.
     */
    void updateWires();

    QList<QtPin*> in_pins_;
    QList<QtPin*> out_pins_;
private:
    /*************************************************************************
     * @brief The label text extent: font-metric width plus padding, and the
     *        font height
     *************************************************************************/
    [[nodiscard]] QSizeF labelSize() const;

    // Nets are built BEFORE BasicComponent's constructor runs because it
    // registers this component as a driver of them there, and the slot index
    // it keeps (out_slots_) is private and can't be added to afterwards.
    /*************************************************************************
     * @brief Builds the output nets for a component of the given kind
     * @param[in] kind Which basic component this is
     * @param[in] label Name of this component
     * @return The output nets (one per output pin, or none for LED)
     *************************************************************************/
    static std::vector<Component*> makeOutputNets(BasicComponents kind,
                                                  const std::string& label,
                                                  std::size_t count = 1);

    std::vector<std::unique_ptr<Net>>
        out_nets_;            // one per output pin, driven by this component
    Net* floating_ = nullptr; // shared net all unwired input pins point at

    QColor lock_color_; // valid while another collaborator has it selected
    quint64 net_id_ = 0;
    QList<QtPin*> parked_in_pins_;
    Facing facing_ = Facing::EAST;
};
