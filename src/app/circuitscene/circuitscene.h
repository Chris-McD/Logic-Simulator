// File: circuitscene.h
#pragma once
#include <QGraphicsScene>
#include "../qtwrappers.h"
#include "../../circuit.h"
#include "../theme.h"

#include <QGraphicsPathItem>
#include <QGraphicsSceneMouseEvent>
#include <QHash>
#include <QJsonObject>
#include <QPainter>

#include <map>
#include <memory>

class QGraphicsPathItem;

// Owns the circuit: draws the grid, handles drag-to-wire, deletion,
// and propagates signals through the gates.
//
// The engine wires components to nets at construction and has no way to
// remove them, so the scene keeps a separate Circuit (sim_) that mirrors
// the items on screen and is rebuilt whenever the wiring changes.
//
// Every edit is reported through logEvent() as the collab protocol message
// a client would send for it (see server.h), and toJson() produces the same
// layout as CollabServer::snapshot(), so a saved file can seed a session.
class CircuitScene : public QGraphicsScene, public Circuit
{
    Q_OBJECT
public:
    explicit CircuitScene(std::string label, QObject *parent = nullptr);

    void addComponent(QtComponent *c, const QPointF &pos);
    QtWire *connectPins(QtPin *a, QtPin *b, qint64 id = 0);
    bool connectComponents(QtComponent *a, QtComponent *b);
    void switchToggled(InputSwitch *s);
    void componentMoved(QtComponent *c);
    void deleteSelected();
    void clearCircuit();

    QJsonObject toJson() const;
    bool fromJson(const QJsonObject &doc, QString *error = nullptr);
    QJsonObject componentJson(const QtComponent *c) const;

signals:
    // type is a protocol message name ("add_component", "connect", ...) or
    // "state" for a simulation result, which is local and never sent.
    void logEvent(const QString &type, const QJsonObject &data);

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
    QList<QtComponent *> components() const;
    QList<QtWire *> wires() const;
    void rebuild();
    void log(const QString &type, const QJsonObject &data);
    void logStates();

    std::unique_ptr<Circuit> sim_;
    std::map<const QtPin *, Net *> netOf_;              // pin -> net it sits on
    std::map<const InputSwitch *, BasicComponent *> switchOf_;
    bool structureDirty_ = true;

    qint64 nextId_ = 1;                    // shared by components and wires
    bool quiet_ = false;                   // loading: no log, no simulate
    QHash<qint64, QString> lastState_;     // last logged pin states per id

    QtPin *dragPin = nullptr;              // pin where the wire drag started
    QtPin *target = nullptr;               // valid pin under cursor while dragging
    QGraphicsPathItem *preview = nullptr;
};
