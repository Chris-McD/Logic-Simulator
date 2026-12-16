// Round-trip tests for the drill-down level machinery: the def <-> scene
// conversion, port editability and deletion resistance, and the level
// scene's self-simulation.
#include <QAction>
#include <QColor>
#include <QGraphicsScene>
#include <QImage>
#include <QList>
#include <QPainter>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "./tests_gfx_support.h"
#include "core/subcircuit.h"
#include "ui/circuitscene/circuitscene.h"
#include "ui/circuitview/circuitview.h"
#include "ui/mainwindow/mainwindow.h"
#include "ui/qtwrappers/qtcircuit/qtcircuit.h"
#include "ui/qtwrappers/qtport/qtport.h"
#include "ui/qtwrappers/qtswitch/qtswitch.h"
#include "ui/qtwrappers/qtwire/qtwire.h"
#include "ui/subcircuit/levelscene.h"
#include "ui/theme.h"

namespace
{
QtPort* findPort(const CircuitScene& scene, const std::string& label)
{
    for (QGraphicsItem* item : scene.items())
        if (auto* port = dynamic_cast<QtPort*>(item);
            port && port->label() == label)
            return port;
    return nullptr;
}

// Gates and nested instances only: ports have their own finder.
QtComponent* findByLabel(const CircuitScene& scene, const std::string& label)
{
    for (QGraphicsItem* item : scene.items())
        if (auto* c = dynamic_cast<QtComponent*>(item);
            c && !dynamic_cast<QtPort*>(c) && c->label() == label)
            return c;
    return nullptr;
}

int countPorts(const CircuitScene& scene)
{
    int n = 0;
    for (QGraphicsItem* item : scene.items())
        if (dynamic_cast<QtPort*>(item))
            ++n;
    return n;
}

int countWires(const CircuitScene& scene)
{
    int n = 0;
    for (QGraphicsItem* item : scene.items())
        if (dynamic_cast<QtWire*>(item))
            ++n;
    return n;
}

// Renders the scene region 1:1 into an image (one scene unit per pixel, the
// region's top-left at pixel (0,0)) over the scene background, and returns
// the pixel at the given scene position. Same convention as the wire pixel
// tests in tests_gfx_render.cpp.
QColor scenePixel(QGraphicsScene& scene, const QRectF& region,
                  const QPointF& scene_pos)
{
    QImage image(int(region.width()), int(region.height()),
                 QImage::Format_ARGB32);
    image.fill(Theme::BACKGROUND);
    QPainter painter(&image);
    scene.render(&painter, QRectF(image.rect()), region);
    painter.end();
    const int x = int(scene_pos.x() - region.left());
    const int y = int(scene_pos.y() - region.top());
    REQUIRE(x >= 0);
    REQUIRE(y >= 0);
    REQUIRE(x < image.width());
    REQUIRE(y < image.height());
    return image.pixelColor(x, y);
}

bool endpointsEqual(const SubcircuitDef::Endpoint& a,
                    const SubcircuitDef::Endpoint& b)
{
    return a.component == b.component && a.pin == b.pin &&
           a.isSubPin == b.isSubPin && a.isOutput == b.isOutput;
}

bool wiresEqual(const std::vector<SubcircuitDef::Wire>& a,
                const std::vector<SubcircuitDef::Wire>& b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (!endpointsEqual(a[i].from, b[i].from) ||
            !endpointsEqual(a[i].to, b[i].to))
            return false;
    return true;
}

// Round-trip equality ignores ComponentDef.state: it is transient sim
// state, not part of the drawn circuit.
bool defsEqual(const SubcircuitDef& a, const SubcircuitDef& b)
{
    if (a.name != b.name || a.inputs.size() != b.inputs.size() ||
        a.outputs.size() != b.outputs.size() ||
        a.components.size() != b.components.size() ||
        a.nested.size() != b.nested.size())
        return false;
    for (std::size_t i = 0; i < a.inputs.size(); ++i)
        if (a.inputs[i].label != b.inputs[i].label ||
            a.inputs[i].x != b.inputs[i].x || a.inputs[i].y != b.inputs[i].y)
            return false;
    for (std::size_t i = 0; i < a.outputs.size(); ++i)
        if (a.outputs[i].label != b.outputs[i].label ||
            a.outputs[i].x != b.outputs[i].x ||
            a.outputs[i].y != b.outputs[i].y)
            return false;
    for (std::size_t i = 0; i < a.components.size(); ++i)
        if (a.components[i].kind != b.components[i].kind ||
            a.components[i].label != b.components[i].label ||
            a.components[i].x != b.components[i].x ||
            a.components[i].y != b.components[i].y ||
            a.components[i].nested != b.components[i].nested)
            return false;
    if (!wiresEqual(a.wires, b.wires))
        return false;
    for (std::size_t i = 0; i < a.nested.size(); ++i)
        if (!defsEqual(a.nested[i], b.nested[i]))
            return false;
    return true;
}

// A definition exercising every feature of the machinery: two input ports
// (A fans out to two gates, B drives a nested instance), three output
// ports, two plain gates, and one nested subcircuit. Wires are listed in
// the extractor's canonical order: gate-driven wires first (by gate
// index), then port-driven wires (by port index, then load index).
SubcircuitDef roundTripDef()
{
    using Pin = SubcircuitDef::Pin;
    using ComponentDef = SubcircuitDef::ComponentDef;
    using Wire = SubcircuitDef::Wire;

    SubcircuitDef inner;
    inner.name = "Inner";
    inner.inputs.push_back(Pin {"I", 0, 20});
    inner.outputs.push_back(Pin {"O", 200, 20});
    inner.components.push_back(
        ComponentDef {BasicComponents::BUFFER, "IB", 100, 20, State::OFF, -1});
    // Sub-pin endpoints index inputs (isOutput false) or outputs (isOutput
    // true): I drives IB, and IB drives O.
    inner.wires.push_back(Wire {{0, 0, false, true}, {1, 0, true, true}});
    inner.wires.push_back(Wire {{0, 0, true, false}, {0, 0, false, false}});

    SubcircuitDef def;
    def.name = "roundtrip";
    def.inputs.push_back(Pin {"A", 0, 100});
    def.inputs.push_back(Pin {"B", 0, 300});
    def.outputs.push_back(Pin {"Y", 400, 100});
    def.outputs.push_back(Pin {"Z", 400, 300});
    def.outputs.push_back(Pin {"W", 400, 500});
    def.components.push_back(
        ComponentDef {BasicComponents::NOT, "N1", 200, 100, State::OFF, -1});
    def.components.push_back(
        ComponentDef {BasicComponents::BUFFER, "N2", 200, 300, State::OFF, -1});
    def.components.push_back(ComponentDef {BasicComponents::QTCIRCUIT, "U1",
                                           200, 500, State::OFF, 0});
    def.nested.push_back(std::move(inner));

    // Gate-driven wires first, by gate index: N1.out -> Y, N2.out -> Z,
    // U1.out -> W.
    def.wires.push_back(Wire {{0, 0, false, true}, {0, 0, true, true}});
    def.wires.push_back(Wire {{1, 0, false, true}, {1, 0, true, true}});
    def.wires.push_back(Wire {{2, 0, false, true}, {2, 0, true, true}});
    // Then port-driven wires, by port index: A -> N1.in0, A -> N2.in0,
    // B -> U1.in0.
    def.wires.push_back(Wire {{0, 0, true, false}, {0, 0, false, false}});
    def.wires.push_back(Wire {{0, 0, true, false}, {1, 0, false, false}});
    def.wires.push_back(Wire {{1, 0, true, false}, {2, 0, false, false}});
    return def;
}

// The smallest circuit that shows port fan-out and both port directions in
// one scene: A -> NOT -> Y and A -> BUFFER -> Z.
SubcircuitDef simpleDef()
{
    using Pin = SubcircuitDef::Pin;
    using ComponentDef = SubcircuitDef::ComponentDef;
    using Wire = SubcircuitDef::Wire;

    SubcircuitDef def;
    def.name = "simple";
    def.inputs.push_back(Pin {"A", 0, 100});
    def.outputs.push_back(Pin {"Y", 400, 100});
    def.outputs.push_back(Pin {"Z", 400, 300});
    def.components.push_back(
        ComponentDef {BasicComponents::NOT, "N1", 200, 100, State::OFF, -1});
    def.components.push_back(
        ComponentDef {BasicComponents::BUFFER, "N2", 200, 300, State::OFF, -1});
    def.wires.push_back(Wire {{0, 0, false, true}, {0, 0, true, true}});
    def.wires.push_back(Wire {{1, 0, false, true}, {1, 0, true, true}});
    def.wires.push_back(Wire {{0, 0, true, false}, {0, 0, false, false}});
    def.wires.push_back(Wire {{0, 0, true, false}, {1, 0, false, false}});
    return def;
}

// The smallest definition with a port-to-port wire: input port A drives
// output port Y directly, with no gate in between.
SubcircuitDef directDef()
{
    using Pin = SubcircuitDef::Pin;
    using Wire = SubcircuitDef::Wire;

    SubcircuitDef def;
    def.name = "direct";
    def.inputs.push_back(Pin {"A", 0, 100});
    def.outputs.push_back(Pin {"Y", 400, 100});
    // Both ends are sub_pin endpoints: the input port's output pin drives
    // the output port's input pin.
    def.wires.push_back(Wire {{0, 0, true, false}, {0, 0, true, true}});
    return def;
}

// The toolbar's component tool with the given text. The library dock lists
// components as items rather than actions, so the text is unique.
QAction* toolAction(MainWindow& win, const QString& text)
{
    for (QAction* a : win.findChildren<QAction*>())
        if (a->text() == text)
            return a;
    return nullptr;
}

// Where the toolbar drops a new component: the viewport centre mapped
// through the current view (the first placement carries no cascade offset).
QPointF viewCentre(const CircuitView& view)
{
    return view.mapToScene(view.viewport()->rect().center());
}

// True when the component's centre sits within one grid step of the target:
// QtComponent snaps its position to the grid, so the exact centre is off by
// at most half a step.
bool centreNear(const QtComponent& c, const QPointF& target)
{
    const QPointF placed = c.pos() + c.boundingRect().center();
    return std::abs(placed.x() - target.x()) <= Theme::GRID_SIZE &&
           std::abs(placed.y() - target.y()) <= Theme::GRID_SIZE;
}
} // namespace

TEST_CASE("Level builder creates the definition's items", "[drilldown]")
{
    const SubcircuitDef def = roundTripDef();
    const std::unique_ptr<CircuitScene> scene = buildLevelScene(def);

    // One port item per def port, at its Pin position with its label.
    REQUIRE(countPorts(*scene) ==
            static_cast<int>(def.inputs.size() + def.outputs.size()));
    for (const SubcircuitDef::Pin& pin : def.inputs)
    {
        QtPort* port = findPort(*scene, pin.label);
        REQUIRE(port != nullptr);
        CHECK(port->pos() == QPointF(pin.x, pin.y));
        CHECK(port->direction() == QtPin::INPUT);
    }
    for (const SubcircuitDef::Pin& pin : def.outputs)
    {
        QtPort* port = findPort(*scene, pin.label);
        REQUIRE(port != nullptr);
        CHECK(port->pos() == QPointF(pin.x, pin.y));
        CHECK(port->direction() == QtPin::OUTPUT);
    }

    // Plain gates with kind, label and position.
    QtComponent* n1 = findByLabel(*scene, "N1");
    REQUIRE(n1 != nullptr);
    CHECK(n1->kind() == BasicComponents::NOT);
    CHECK(n1->pos() == QPointF(200, 100));
    QtComponent* n2 = findByLabel(*scene, "N2");
    REQUIRE(n2 != nullptr);
    CHECK(n2->kind() == BasicComponents::BUFFER);
    CHECK(n2->pos() == QPointF(200, 300));

    // The nested component is a QtCircuit instance carrying a clone of
    // nested[0].
    QtCircuit* u1 = dynamic_cast<QtCircuit*>(findByLabel(*scene, "U1"));
    REQUIRE(u1 != nullptr);
    CHECK(u1->pos() == QPointF(200, 500));
    CHECK(defsEqual(u1->definition(), def.nested[0]));

    // Exactly the def's wires.
    CHECK(countWires(*scene) == static_cast<int>(def.wires.size()));

    // Port fan-out: A's pin carries both wires and both gate inputs read
    // A's one net.
    QtPort* a = findPort(*scene, "A");
    REQUIRE(a != nullptr);
    REQUIRE(a->outputPin(0)->wires().size() == 2);
    CHECK(n1->inputPin(0)->net() == a->outputPin(0)->net());
    CHECK(n2->inputPin(0)->net() == a->outputPin(0)->net());
}

TEST_CASE("Boundary pins sit offset from the port anchor", "[drilldown]")
{
    const SubcircuitDef def = roundTripDef();
    const std::unique_ptr<CircuitScene> scene = buildLevelScene(def);

    // The wiring pin sits 20 units from the body centre on the side the
    // wires run: an input port's pin renders RIGHT of the port marker, an
    // output port's pin LEFT. The port anchor itself stays at the stored
    // Pin position.
    constexpr double PIN_OFFSET = 20.0;

    for (const SubcircuitDef::Pin& pin : def.inputs)
    {
        QtPort* port = findPort(*scene, pin.label);
        REQUIRE(port != nullptr);
        CHECK(port->pos() == QPointF(pin.x, pin.y));
        CHECK(port->outputPin(0)->pos() == QPointF(PIN_OFFSET, 0));
        CHECK(port->outputPin(0)->scenePos() ==
              port->scenePos() + QPointF(PIN_OFFSET, 0));
        // No overlap: the pin dot (hit shape radius 7, qtpin.cpp) sits
        // fully outside the body circle (radius 12, qtport.cpp).
        CHECK(port->outputPin(0)->pos().x() - 7.0 > 12.0);
    }
    for (const SubcircuitDef::Pin& pin : def.outputs)
    {
        QtPort* port = findPort(*scene, pin.label);
        REQUIRE(port != nullptr);
        CHECK(port->pos() == QPointF(pin.x, pin.y));
        CHECK(port->inputPin(0)->pos() == QPointF(-PIN_OFFSET, 0));
        CHECK(port->inputPin(0)->scenePos() ==
              port->scenePos() + QPointF(-PIN_OFFSET, 0));
        CHECK(std::abs(port->inputPin(0)->pos().x()) - 7.0 > 12.0);
    }

    // The offsets do not drift the round trip: extract still recovers the
    // stored anchors and the committed definition.
    const SubcircuitDef back = extractLevelScene(*scene);
    CHECK(defsEqual(back, def));

    // The pin rides with the port when the user drags it.
    QtPort* a = findPort(*scene, "A");
    REQUIRE(a != nullptr);
    a->setPos(QPointF(100, 100));
    CHECK(a->outputPin(0)->scenePos() == QPointF(120, 100));
}

TEST_CASE("Port pin connects to its body with a lead", "[drilldown]")
{
    const SubcircuitDef def = roundTripDef();
    const std::unique_ptr<CircuitScene> scene = buildLevelScene(def);

    // Like the LED/switch leads, a line in the pin's state colour runs from
    // the body edge to the pin, on both sides. Input port A (0, 100): the
    // lead is visible between the body edge (radius 12 plus its pen) and the
    // pin dot (radius 3.5 plus its pen, centred at x=20), so sample x=14.
    // Output port Y (400, 100) mirrors it on the left: sample x=386.
    QtPort* a = findPort(*scene, "A");
    REQUIRE(a != nullptr);
    QtPort* y = findPort(*scene, "Y");
    REQUIRE(y != nullptr);

    const QColor a_lead = Theme::stateColor(a->outputPin(0)->state());
    const QColor y_lead = Theme::stateColor(y->inputPin(0)->state());
    CHECK(colorsClose(scenePixel(*scene, QRectF(-30, 70, 80, 60),
                                 a->scenePos() + QPointF(14, 0)),
                      a_lead));
    CHECK(colorsClose(scenePixel(*scene, QRectF(360, 70, 80, 60),
                                 y->scenePos() + QPointF(-14, 0)),
                      y_lead));
}

TEST_CASE("Level extract recovers an equal definition", "[drilldown]")
{
    const SubcircuitDef def = roundTripDef();
    const std::unique_ptr<CircuitScene> scene = buildLevelScene(def);

    const SubcircuitDef back = extractLevelScene(*scene);
    CHECK(back.name == def.name);
    CHECK(back.inputs.size() == def.inputs.size());
    CHECK(back.outputs.size() == def.outputs.size());
    CHECK(back.components.size() == def.components.size());
    CHECK(back.wires.size() == def.wires.size());
    CHECK(back.nested.size() == def.nested.size());
    CHECK(defsEqual(back, def));
}

TEST_CASE("Port-to-port wires survive the round trip", "[drilldown]")
{
    const SubcircuitDef def = directDef();
    const std::unique_ptr<CircuitScene> scene = buildLevelScene(def);

    // The wire exists between the two port items.
    QtPort* a = findPort(*scene, "A");
    QtPort* y = findPort(*scene, "Y");
    REQUIRE(a != nullptr);
    REQUIRE(y != nullptr);
    CHECK(countWires(*scene) == 1);
    CHECK(a->outputPin(0)->wires().size() == 1);
    CHECK(y->inputPin(0)->wires().size() == 1);

    // Extract re-encodes both ends as sub_pin endpoints.
    const SubcircuitDef back = extractLevelScene(*scene);
    CHECK(defsEqual(back, def));
}

TEST_CASE("Moving and renaming a port is reflected on extract", "[drilldown]")
{
    const SubcircuitDef def = simpleDef();
    const std::unique_ptr<CircuitScene> scene = buildLevelScene(def);

    QtPort* a = findPort(*scene, "A");
    REQUIRE(a != nullptr);
    a->setPos(QPointF(300, 150));
    scene->renameLabel(a, QStringLiteral("A2"));

    const SubcircuitDef back = extractLevelScene(*scene);
    REQUIRE(back.inputs.size() == 1);
    CHECK(back.inputs[0].label == "A2");
    CHECK(back.inputs[0].x == 300);
    CHECK(back.inputs[0].y == 150);
    // The rest of the definition survives the edit.
    CHECK(back.components.size() == def.components.size());
    CHECK(back.wires.size() == def.wires.size());
}

TEST_CASE("Port items cannot be deleted", "[drilldown]")
{
    const SubcircuitDef def = simpleDef();
    const std::unique_ptr<CircuitScene> scene = buildLevelScene(def);

    QtPort* a = findPort(*scene, "A");
    QtComponent* n1 = findByLabel(*scene, "N1");
    REQUIRE(a != nullptr);
    REQUIRE(n1 != nullptr);

    // Selection is refused, so no deletion path reaches the port.
    a->setSelected(true);
    CHECK(!a->isSelected());
    scene->selectAllItems();
    CHECK(!a->isSelected());
    CHECK(n1->isSelected()); // the select-all itself worked

    scene->deleteSelected();
    CHECK(a->scene() == scene.get()); // the port survived
    CHECK(a->label() == "A");
    CHECK(n1->scene() == nullptr); // the gate did not
}

TEST_CASE("Level scene simulates itself; input ports stay passive",
          "[drilldown]")
{
    const SubcircuitDef def = simpleDef();
    const std::unique_ptr<CircuitScene> scene = buildLevelScene(def);

    QtPort* a = findPort(*scene, "A");
    QtPort* y = findPort(*scene, "Y");
    QtPort* z = findPort(*scene, "Z");
    REQUIRE(a != nullptr);
    REQUIRE(y != nullptr);
    REQUIRE(z != nullptr);

    // Floating inputs: the gates settle at U and the ports stay passive.
    REQUIRE(scene->simulate());
    CHECK(scene->simStatus() == CircuitScene::SimStatus::SETTLED);
    CHECK(a->outputPin(0)->state() == State::U);
    CHECK(y->inputPin(0)->state() == State::U);
    CHECK(z->inputPin(0)->state() == State::U);

    // Driving the input port propagates through the gates.
    a->set(State::ON);
    REQUIRE(scene->simulate());
    CHECK(a->outputPin(0)->state() == State::ON);
    CHECK(y->inputPin(0)->state() == State::OFF); // NOT of ON
    CHECK(z->inputPin(0)->state() == State::ON);  // BUFFER of ON
}

TEST_CASE(
    "entering an instance seeds its level from the parent's current values",
    "[drilldown]")
{
    guiApp();
    CircuitScene root("seed-entry");
    auto* sw = new QtSwitch("S");
    auto* instance = new QtCircuit(simpleDef());
    root.addComponent(sw, QPointF(-100, 0));
    root.addComponent(instance, QPointF(0, 0));
    REQUIRE(root.connectPins(sw->outputPin(0), instance->inputPin(0)));

    // AutoRun: the toggle settles, so the instance's input pin net carries
    // the parent's driven value.
    root.toggleSwitch(sw);
    REQUIRE(instance->inputPin(0)->net()->get_state() == State::ON);

    CircuitView view(&root);
    view.pushInstance(instance);
    CircuitScene* level = view.currentScene();
    REQUIRE(level != nullptr);

    // AC1: the level's input port shows the parent's value...
    QtPort* a = findPort(*level, "A");
    QtComponent* n1 = findByLabel(*level, "N1");
    QtComponent* n2 = findByLabel(*level, "N2");
    REQUIRE(a != nullptr);
    REQUIRE(n1 != nullptr);
    REQUIRE(n2 != nullptr);
    CHECK(a->outputPin(0)->state() == State::ON);
    // ...and the level's interior propagated from the seeded boundary.
    CHECK(n1->get_state() == State::OFF); // NOT of ON
    CHECK(n2->get_state() == State::ON);  // BUFFER of ON
    CHECK(level->simStatus() == CircuitScene::SimStatus::SETTLED);
}

TEST_CASE("manual entry freezes the propagated state without settling pending "
          "parent edits",
          "[drilldown]")
{
    guiApp();
    CircuitScene root("seed-manual");
    root.setAutoRun(false);
    auto* sw = new QtSwitch("S");
    auto* instance = new QtCircuit(simpleDef());
    root.addComponent(sw, QPointF(-100, 0));
    root.addComponent(instance, QPointF(0, 0));
    REQUIRE(root.connectPins(sw->outputPin(0), instance->inputPin(0)));

    // A pending parent edit: the toggle commits its net at once, but the
    // root's simulation stays queued.
    root.toggleSwitch(sw);
    REQUIRE(root.simStatus() == CircuitScene::SimStatus::PENDING);
    REQUIRE(instance->inputPin(0)->net()->get_state() == State::ON);

    CircuitView view(&root);
    view.pushInstance(instance);
    CircuitScene* level = view.currentScene();
    REQUIRE(level != nullptr);
    CHECK_FALSE(level->autoRun()); // inherited from the Manual root

    // AC2: the level shows the parent's CURRENT state, frozen at entry.
    QtPort* a = findPort(*level, "A");
    QtComponent* n2 = findByLabel(*level, "N2");
    REQUIRE(a != nullptr);
    REQUIRE(n2 != nullptr);
    CHECK(a->outputPin(0)->state() == State::ON);
    CHECK(n2->get_state() == State::ON);

    // The entry must NOT settle the pending parent edits.
    CHECK(root.simStatus() == CircuitScene::SimStatus::PENDING);
}

TEST_CASE("instance exit commits the definition unchanged by the entry seeds",
          "[drilldown]")
{
    guiApp();
    CircuitScene root("seed-roundtrip");
    auto* sw = new QtSwitch("S");
    auto* instance = new QtCircuit(simpleDef());
    root.addComponent(sw, QPointF(-100, 0));
    root.addComponent(instance, QPointF(0, 0));
    REQUIRE(root.connectPins(sw->outputPin(0), instance->inputPin(0)));
    root.toggleSwitch(sw); // the entry will seed ON into the level

    const SubcircuitDef before = instance->definition();

    CircuitView view(&root);
    view.pushInstance(instance);
    CircuitScene* level = view.currentScene();
    REQUIRE(level != nullptr);
    // The seeds really landed: the level's input port carries ON...
    QtPort* a = findPort(*level, "A");
    REQUIRE(a != nullptr);
    CHECK(a->outputPin(0)->state() == State::ON);

    // AC3: exiting commits the level's definition; the seeded sim state
    // must not leak into it.
    view.popOneLevel();
    CHECK(defsEqual(instance->definition(), before));
}

TEST_CASE("setInputCount cannot change a port's pin count", "[drilldown]")
{
    CircuitScene scene("port-pin-count");
    auto* input_port = new QtPort(QtPin::INPUT, "A");
    auto* output_port = new QtPort(QtPin::OUTPUT, "Y");
    scene.addComponent(input_port, QPointF(0, 0));
    scene.addComponent(output_port, QPointF(0, 0));

    // An input port has no input pin; an output port has exactly its one
    // sink pin.
    REQUIRE(input_port->inputPins().empty());
    REQUIRE(output_port->inputPins().size() == 1);

    // Neither path may grow or shrink the pins: the scene's clamped edit
    // (the route any properties panel or menu would take) and the item's
    // own setter. The two addComponent calls above already sit on the undo
    // stack; no further entry may appear.
    const int before = scene.undoStack()->count();
    scene.setInputCount(input_port, 4);
    scene.setInputCount(output_port, 4);
    input_port->setInputCount(4);
    output_port->setInputCount(4);

    CHECK(input_port->inputPins().empty());
    CHECK(output_port->inputPins().size() == 1);
    // Nothing changed, so nothing was recorded on the undo stack.
    CHECK(scene.undoStack()->count() == before);
}

TEST_CASE("toolbar placement inside a level lands in the level scene",
          "[drilldown]")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    // Drill into a level built from the simple definition.
    auto* instance = new QtCircuit(simpleDef());
    root->addComponent(instance, QPointF(0, 0));
    view->pushInstance(instance);
    CircuitScene* level = view->currentScene();
    REQUIRE(level != nullptr);
    REQUIRE(level != root);

    // Snapshot both scenes, then trigger the toolbar's NOT tool.
    const QPointF centre = viewCentre(*view);
    const QList<QtComponent*> level_before = level->components();
    QAction* not_tool = toolAction(win, QStringLiteral("NOT"));
    REQUIRE(not_tool != nullptr);
    not_tool->trigger();

    // D5=a: the component lands in the LEVEL scene — the scene the view
    // shows and the coordinates were mapped through — not the hidden root.
    QList<QtComponent*> added;
    for (QtComponent* c : level->components())
        if (!level_before.contains(c))
            added << c;
    REQUIRE(added.size() == 1);
    CHECK(added.first()->scene() == level);
    CHECK(centreNear(*added.first(), centre));

    // The root scene is untouched: still just the drilled instance.
    CHECK(root->components().size() == 1);
    CHECK(root->components().contains(instance));
}

TEST_CASE("toolbar placement at root still lands at root", "[drilldown]")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    // No level open: the active scene is the root, and the placement maps
    // through the view exactly as before.
    const QPointF centre = viewCentre(*view);
    QAction* not_tool = toolAction(win, QStringLiteral("NOT"));
    REQUIRE(not_tool != nullptr);
    not_tool->trigger();

    REQUIRE(root->components().size() == 1);
    QtComponent* placed = root->components().first();
    CHECK(placed->scene() == root);
    CHECK(centreNear(*placed, centre));
}

TEST_CASE("select all at depth selects level items, not root", "[drilldown]")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    // Drill into a level built from the simple definition.
    auto* instance = new QtCircuit(simpleDef());
    root->addComponent(instance, QPointF(0, 0));
    view->pushInstance(instance);
    CircuitScene* level = view->currentScene();
    REQUIRE(level != nullptr);
    REQUIRE(level != root);

    // Nothing is selected when Edit > Select All (Ctrl+A) fires.
    root->clearSelection();
    level->clearSelection();
    QAction* select_all = toolAction(win, QStringLiteral("Select &All"));
    REQUIRE(select_all != nullptr);
    select_all->trigger();

    // D7: the selection follows the ACTIVE scene — the level's gates and
    // wires become selected...
    QtComponent* n1 = findByLabel(*level, "N1");
    QtComponent* n2 = findByLabel(*level, "N2");
    REQUIRE(n1 != nullptr);
    REQUIRE(n2 != nullptr);
    CHECK(n1->isSelected());
    CHECK(n2->isSelected());
    for (QGraphicsItem* item : level->items())
        if (dynamic_cast<QtWire*>(item))
            CHECK(item->isSelected());

    // ...while the hidden root keeps the drilled instance unselected.
    CHECK_FALSE(instance->isSelected());
}

TEST_CASE("select all at root still selects root items", "[drilldown]")
{
    guiApp();
    MainWindow win;
    auto* view = win.findChild<CircuitView*>();
    REQUIRE(view != nullptr);
    CircuitScene* root = view->currentScene();
    REQUIRE(root != nullptr);

    // No level open: the active scene is the root, so Select All acts on
    // the root exactly as before.
    auto* instance = new QtCircuit(simpleDef());
    root->addComponent(instance, QPointF(0, 0));
    root->clearSelection();

    QAction* select_all = toolAction(win, QStringLiteral("Select &All"));
    REQUIRE(select_all != nullptr);
    select_all->trigger();

    CHECK(instance->isSelected());
}
