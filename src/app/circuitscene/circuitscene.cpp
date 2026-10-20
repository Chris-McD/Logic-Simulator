// File: circuitscene.cpp
#include "circuitscene.h"
#include "../../server.h"

#include <QJsonArray>
#include <QSet>
#include <algorithm>

namespace {

QJsonObject pinRef(const QtPin *p)
{
    const QtComponent *c = p->owner();
    const auto &list = p->direction() == QtPin::Output ? c->outputPins() : c->inputPins();
    return {{"id", c->id()}, {"pin", int(list.indexOf(const_cast<QtPin *>(p)))}};
}

QJsonArray pinStates(const QList<QtPin *> &pins)
{
    QJsonArray a;
    for (const QtPin *p : pins)
        a.append(state_name(p->state()));
    return a;
}

} // namespace

CircuitScene::CircuitScene(std::string label, QObject *parent)
    : QGraphicsScene(parent), Circuit(label)
{
    setSceneRect(-2000, -2000, 4000, 4000);
    setBackgroundBrush(Theme::Background);
}

void CircuitScene::log(const QString &type, const QJsonObject &data)
{
    if (!quiet_)
        emit logEvent(type, data);
}

QJsonObject CircuitScene::componentJson(const QtComponent *c) const
{
    State s = State::U;
    if (auto *sw = dynamic_cast<const InputSwitch *>(c))
        s = sw->isOn() ? State::ON : State::OFF;
    else if (!c->outputPins().isEmpty())
        s = c->outputPins().first()->state();
    else if (!c->inputPins().isEmpty())
        s = c->inputPins().first()->state();
    return {{"id", c->id()},
            {"kind", kind_name(c->kind())},
            {"label", QString::fromStdString(c->label())},
            {"x", c->pos().x()},
            {"y", c->pos().y()},
            {"state", state_name(s)}};
}

void CircuitScene::addComponent(QtComponent *c, const QPointF &pos)
{
    if (c->id() == 0)
        c->setId(nextId_++);
    nextId_ = std::max(nextId_, c->id() + 1);

    const bool wasQuiet = quiet_;
    quiet_ = true;           // the add itself carries the position
    addItem(c);
    c->setPos(pos);          // snapped by QtComponent::itemChange
    quiet_ = wasQuiet;

    log(QStringLiteral("add_component"), componentJson(c));
    structureDirty_ = true;
    simulate();
}

void CircuitScene::componentMoved(QtComponent *c)
{
    if (c->id() != 0)
        log(QStringLiteral("move_component"),
            {{"id", c->id()}, {"x", c->pos().x()}, {"y", c->pos().y()}});
}

QtWire *CircuitScene::connectPins(QtPin *a, QtPin *b, qint64 id)
{
    if (!a || !a->canConnectTo(b))
        return nullptr;
    QtPin *out = a->direction() == QtPin::Output ? a : b;
    QtPin *in  = a->direction() == QtPin::Input  ? a : b;

    // An input can only be driven by one wire: replace any existing one.
    const QList<QtWire *> old = in->wires();
    const QJsonValue replaced = old.isEmpty() ? QJsonValue() : QJsonValue(old.first()->id());
    qDeleteAll(old);

    auto *w = new QtWire(out, in);
    w->setId(id ? id : nextId_++);
    nextId_ = std::max(nextId_, w->id() + 1);
    addItem(w);

    log(QStringLiteral("connect"), {{"id", w->id()},
                                    {"from", pinRef(out)},
                                    {"to", pinRef(in)},
                                    {"replaced", replaced}});
    structureDirty_ = true;
    simulate();
    return w;
}

// Wire a's first output to b's first free input (or its last input).
bool CircuitScene::connectComponents(QtComponent *a, QtComponent *b)
{
    if (!a || !b || a->outputPins().isEmpty() || b->inputPins().isEmpty())
        return false;
    QtPin *in = b->inputPins().last();
    for (QtPin *p : b->inputPins())
        if (p->wires().isEmpty()) { in = p; break; }
    return connectPins(a->outputPins().first(), in) != nullptr;
}

void CircuitScene::switchToggled(InputSwitch *s)
{
    log(QStringLiteral("set_input"),
        {{"id", s->id()}, {"state", state_name(s->isOn() ? State::ON : State::OFF)}});

    auto it = switchOf_.find(s);
    if (structureDirty_ || it == switchOf_.end())
        structureDirty_ = true;   // not mirrored yet: rebuild picks up isOn()
    else
        it->second->set(s->isOn() ? State::ON : State::OFF);
    simulate();
}

QList<QtComponent *> CircuitScene::components() const
{
    QList<QtComponent *> comps;
    for (QGraphicsItem *it : items())
        if (auto *c = qgraphicsitem_cast<QtComponent *>(it))
            comps << c;
    std::sort(comps.begin(), comps.end(),
              [](auto *a, auto *b) { return a->id() < b->id(); });
    return comps;
}

QList<QtWire *> CircuitScene::wires() const
{
    QList<QtWire *> ws;
    for (QGraphicsItem *it : items())
        if (auto *w = qgraphicsitem_cast<QtWire *>(it))
            ws << w;
    std::sort(ws.begin(), ws.end(),
              [](auto *a, auto *b) { return a->id() < b->id(); });
    return ws;
}

// Mirror the items on screen into a fresh engine circuit: one net per
// output pin, shared by every input wired to it. Unwired inputs get a
// net of their own that nothing drives, so they read as Z.
void CircuitScene::rebuild()
{
    sim_ = std::make_unique<Circuit>("scene");
    netOf_.clear();
    switchOf_.clear();

    int count = 0;
    auto newNet = [&] { return sim_->add_net("n" + std::to_string(count++)); };

    const QList<QtComponent *> comps = components();
    for (QtComponent *c : comps)
        for (QtPin *out : c->outputPins())
            netOf_[out] = newNet();
    for (QtComponent *c : comps)
        for (QtPin *in : c->inputPins())
            netOf_[in] = in->wires().isEmpty() ? newNet()
                                               : netOf_.at(in->wires().first()->from());

    for (QtComponent *c : comps) {
        std::vector<Component *> ins, outs;
        for (QtPin *p : c->inputPins())  ins.push_back(netOf_.at(p));
        for (QtPin *p : c->outputPins()) outs.push_back(netOf_.at(p));

        if (auto *sw = dynamic_cast<InputSwitch *>(c))
            switchOf_[sw] = sim_->add({}, outs, sw->label(), BasicComponents::SWITCH,
                                      sw->isOn() ? State::ON : State::OFF);
        else if (!dynamic_cast<OutputLed *>(c))   // an LED just reads its net
            sim_->add(ins, outs, c->label(), c->kind());
    }
    structureDirty_ = false;
}

void CircuitScene::deleteSelected()
{
    QList<QtWire *> wires;
    QList<QtComponent *> comps;
    for (QGraphicsItem *it : selectedItems()) {
        if (auto *w = qgraphicsitem_cast<QtWire *>(it))
            wires << w;
        else if (auto *c = qgraphicsitem_cast<QtComponent *>(it))
            comps << c;
    }
    if (wires.isEmpty() && comps.isEmpty())
        return;

    for (QtWire *w : wires)
        log(QStringLiteral("disconnect"), {{"id", w->id()}});
    qDeleteAll(wires);   // first, so components don't delete them twice

    for (QtComponent *c : comps) {
        QJsonArray gone;
        for (QtPin *p : c->pins())
            for (QtWire *w : p->wires())
                if (!gone.contains(w->id()))
                    gone.append(w->id());
        log(QStringLiteral("remove_component"), {{"id", c->id()}, {"wires", gone}});
        delete c;        // deletes its attached wires too
    }
    structureDirty_ = true;
    simulate();
}

void CircuitScene::clearCircuit()
{
    log(QStringLiteral("clear"), {});
    const bool wasQuiet = quiet_;
    quiet_ = true;
    qDeleteAll(components());
    quiet_ = wasQuiet;
    lastState_.clear();
    structureDirty_ = true;
    simulate();
}

// Same layout as CollabServer::snapshot(), plus a format tag and version.
QJsonObject CircuitScene::toJson() const
{
    QJsonArray comps;
    for (const QtComponent *c : components())
        comps.append(componentJson(c));
    QJsonArray ws;
    for (const QtWire *w : wires())
        ws.append(QJsonObject{{"id", w->id()},
                              {"from", pinRef(w->from())},
                              {"to", pinRef(w->to())}});
    return {{"format", "logic-sim-circuit"},
            {"version", 1},
            {"components", comps},
            {"wires", ws}};
}

// Accepts a saved file or a bare server snapshot. Everything is checked
// before the scene is touched, so a bad file leaves the circuit as it was.
bool CircuitScene::fromJson(const QJsonObject &doc, QString *error)
{
    auto fail = [&](const QString &why) {
        if (error) *error = why;
        return false;
    };
    if (!doc.value("components").isArray() || !doc.value("wires").isArray())
        return fail(tr("missing \"components\" or \"wires\" array"));

    struct Comp { qint64 id; BasicComponents kind; QString label; QPointF pos; bool on; };
    struct Wire { qint64 id, from, fromPin, to, toPin; };
    QList<Comp> comps;
    QList<Wire> ws;
    QHash<qint64, BasicComponents> kinds;

    for (const QJsonValue &v : doc.value("components").toArray()) {
        const QJsonObject o = v.toObject();
        const qint64 id = o.value("id").toInteger();
        const auto kind = kind_from_name(o.value("kind").toString());
        if (id <= 0 || kinds.contains(id))
            return fail(tr("component has a missing or duplicate id (%1)").arg(id));
        if (!kind)
            return fail(tr("component %1 has unknown kind \"%2\"")
                            .arg(id).arg(o.value("kind").toString()));
        if (!o.value("x").isDouble() || !o.value("y").isDouble())
            return fail(tr("component %1 has no x/y").arg(id));
        kinds.insert(id, *kind);
        comps.append({id, *kind, o.value("label").toString(),
                      {o.value("x").toDouble(), o.value("y").toDouble()},
                      o.value("state").toString() == "ON"});
    }

    // Pin counts per kind, matching the constructors in qtwrappers.cpp.
    auto pinCount = [](BasicComponents k, bool output) -> int {
        if (k == BasicComponents::SWITCH) return output ? 1 : 0;
        if (k == BasicComponents::LED)    return output ? 0 : 1;
        if (k == BasicComponents::NOT)    return 1;
        return output ? 1 : 2;
    };
    QSet<qint64> wireIds;
    for (const QJsonValue &v : doc.value("wires").toArray()) {
        const QJsonObject o = v.toObject();
        const QJsonObject f = o.value("from").toObject(), t = o.value("to").toObject();
        Wire w{o.value("id").toInteger(), f.value("id").toInteger(), f.value("pin").toInteger(),
               t.value("id").toInteger(), t.value("pin").toInteger()};
        if (w.id <= 0 || wireIds.contains(w.id) || kinds.contains(w.id))
            return fail(tr("wire has a missing or duplicate id (%1)").arg(w.id));
        if (!kinds.contains(w.from) || !kinds.contains(w.to))
            return fail(tr("wire %1 refers to a component that doesn't exist").arg(w.id));
        if (w.fromPin < 0 || w.fromPin >= pinCount(kinds[w.from], true)
            || w.toPin < 0 || w.toPin >= pinCount(kinds[w.to], false))
            return fail(tr("wire %1 uses a pin that doesn't exist").arg(w.id));
        wireIds.insert(w.id);
        ws.append(w);
    }

    quiet_ = true;
    clearCircuit();
    QHash<qint64, QtComponent *> byId;
    for (const Comp &c : comps) {
        QtComponent *item;
        const std::string label = c.label.toStdString();
        if (c.kind == BasicComponents::SWITCH) {
            auto *sw = new InputSwitch(label);
            sw->setOn(c.on);
            item = sw;
        } else if (c.kind == BasicComponents::LED) {
            item = new OutputLed(label);
        } else {
            item = new QtComponent(c.kind, label);
        }
        item->setId(c.id);
        addComponent(item, c.pos);
        byId.insert(c.id, item);
    }
    for (const Wire &w : ws)
        connectPins(byId[w.from]->outputPins()[w.fromPin],
                    byId[w.to]->inputPins()[w.toPin], w.id);
    quiet_ = false;

    log(QStringLiteral("load"), {{"components", int(comps.size())}, {"wires", int(ws.size())}});
    structureDirty_ = true;
    simulate();
    return true;
}

// Log every component whose pin states changed since the last report.
void CircuitScene::logStates()
{
    QHash<qint64, QString> now;
    for (const QtComponent *c : components()) {
        const QJsonArray ins = pinStates(c->inputPins()), outs = pinStates(c->outputPins());
        QString sig;
        for (const QJsonValue &v : ins)  sig += v.toString() + ',';
        sig += '|';
        for (const QJsonValue &v : outs) sig += v.toString() + ',';
        now.insert(c->id(), sig);
        if (lastState_.value(c->id()) != sig)
            log(QStringLiteral("state"), {{"id", c->id()},
                                          {"kind", kind_name(c->kind())},
                                          {"label", QString::fromStdString(c->label())},
                                          {"inputs", ins},
                                          {"outputs", outs}});
    }
    lastState_ = now;
}

// Iterative propagation until the circuit settles (bounded, so
// oscillating feedback loops can't hang the UI).
void CircuitScene::simulate()
{
    if (quiet_)
        return;              // loading: run once at the end
    if (structureDirty_ || !sim_)
        rebuild();
    sim_->settle();
    for (const auto &[pin, net] : netOf_)
        const_cast<QtPin *>(pin)->setValue(net->state());
    logStates();
    /*QList<QtComponent *> comps;
    QList<QtWire *> wires;
    for (QGraphicsItem *it : items()) {
        if (auto *c = qgraphicsitem_cast<QtComponent *>(it))
            comps << c;
        else if (auto *w = qgraphicsitem_cast<QtWire *>(it))
            wires << w;
    }

    for (int iter = 0; iter < 100; ++iter) {
        bool changed = false;
        for (QtComponent *c : comps) {
            for (QtPin *in : c->inputs()) {
                const bool v = !in->wires().isEmpty() && in->wires().first()->from()->state();
                if (in->state() != v) { in->setValue(v); changed = true; }
            }
        }
        for (QtComponent *c : comps) {
            QList<bool> before;
            for (QtPin *o : c->outputs()) before << o->state();
            c->evaluate();
            for (int i = 0; i < c->outputs().size(); ++i)
                if (c->outputs()[i]->value() != before[i]) changed = true;
        }
        if (!changed)
            break;
    }

    for (QtWire *w : wires)
        w->update();*/
}

void CircuitScene::drawBackground(QPainter *p, const QRectF &rect)
{
    p->fillRect(rect, Theme::Background);

    const double g = Theme::GridSize;
    const double left = std::floor(rect.left() / g) * g;
    const double top  = std::floor(rect.top()  / g) * g;

    QVector<QPointF> minor, major;
    for (double x = left; x < rect.right(); x += g) {
        for (double y = top; y < rect.bottom(); y += g) {
            const bool isMajor = std::fmod(std::abs(x), g * 5) < 0.5
                              && std::fmod(std::abs(y), g * 5) < 0.5;
            (isMajor ? major : minor) << QPointF(x, y);
        }
    }
    p->setPen(QPen(Theme::GridDot, 1.2));
    p->drawPoints(minor.constData(), int(minor.size()));
    p->setPen(QPen(Theme::GridMajor, 2.2, Qt::SolidLine, Qt::RoundCap));
    p->drawPoints(major.constData(), int(major.size()));
}

QtPin *CircuitScene::pinAt(const QPointF &scenePos) const
{
    for (QGraphicsItem *it : items(scenePos))
        if (auto *p = qgraphicsitem_cast<QtPin *>(it))
            return p;
    return nullptr;
}

void CircuitScene::setTarget(QtPin *p)
{
    if (target == p)
        return;
    if (target) target->setHighlighted(false);
    target = p;
    if (target) target->setHighlighted(true);
}

void CircuitScene::updatePreview(const QPointF &scenePos)
{
    QtPin *hit = pinAt(scenePos);
    setTarget(hit && dragPin->canConnectTo(hit) ? hit : nullptr);

    const QPointF start = dragPin->scenePos();
    const QPointF end = target ? target->scenePos() : scenePos;
    preview->setPath(dragPin->direction() == QtPin::Output
                           ? QtWire::route(start, end)
                           : QtWire::route(end, start));
}

void CircuitScene::mousePressEvent(QGraphicsSceneMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        if (QtPin *p = pinAt(e->scenePos())) {
            dragPin = p;
            dragPin->setHighlighted(true);
            preview = new QGraphicsPathItem;
            QPen pen(Theme::Accent, 2, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin);
            preview->setPen(pen);
            preview->setZValue(10);
            addItem(preview);
            updatePreview(e->scenePos());
            e->accept();
            return;
        }
    }
    QGraphicsScene::mousePressEvent(e);
}

void CircuitScene::mouseMoveEvent(QGraphicsSceneMouseEvent *e)
{
    if (dragPin) {
        updatePreview(e->scenePos());
        e->accept();
        return;
    }
    QGraphicsScene::mouseMoveEvent(e);
}

void CircuitScene::mouseReleaseEvent(QGraphicsSceneMouseEvent *e)
{
    if (dragPin) {
        QtPin *hit = target;
        setTarget(nullptr);
        dragPin->setHighlighted(false);
        delete preview;
        preview = nullptr;
        QtPin *from = dragPin;
        dragPin = nullptr;
        if (hit)
            connectPins(from, hit);
        e->accept();
        return;
    }
    QGraphicsScene::mouseReleaseEvent(e);
}

